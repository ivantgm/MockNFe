#include "AppMockNFe.h"
#include "ClassCertificado.h"
#include "ClassException.h"
#include "Util.h"

#include <iostream>
#include <mutex>
#include <vector>

#ifdef __WXMSW__
#include <wx/msw/wrapwin.h>

#include <cstdlib>
#endif

namespace
{
const char *const AJUDA = R"(MockNFe: simula os serviços da Sefaz para testar a emissão de NF-e e NFC-e.

  MockNFe [opções]

  --porta N            porta HTTPS (padrão: 8443)
  --endereco IP        endereço em que atende (padrão: 127.0.0.1, só este computador)
  --pasta CAMINHO      onde ficam o banco e os certificados (padrão: dados)
  --sem-certificado    não exige o certificado do cliente
  --sem-janela         mostra os pedidos no terminal, sem abrir a janela
  --ajuda              mostra este texto

Simulações, que na janela ficam no grupo Simular:

  --situacao QUAL      normal, 108 (paralisado momentaneamente), 109 (paralisado sem
                       previsão), nao-responder ou autorizar-sem-responder
  --situacao-em QUAL   onde a situação vale: nfe, nfce, an (o Ambiente Nacional) ou
                       todos (padrão)
  --demora SEGUNDOS    espera antes de processar, de 0 a 120
  --rejeitar-proxima CODIGO
  --rejeitar-todas CODIGO
                       rejeita o próximo envio, ou todos, com o código: notas, eventos e
                       inutilizações
  --motivo TEXTO       motivo dessa rejeição
  --recibo-105 N       as N primeiras consultas de um recibo respondem 105
  --sem-conferir-cnpj  aceita o certificado de outra empresa (não usa o 213 nem o 292)
  --svc-desativada     os endereços da contingência, SVC-AN e SVC-RS, respondem 114
  --prazo-cancelamento SEGUNDOS
                       para testar o 501 sem esperar o prazo, que é de 24 horas na
                       NF-e, 30 minutos na NFC-e e 168 horas na substituição
  --prazo-ciencia SEGUNDOS
  --prazo-manifestacao SEGUNDOS
                       o mesmo para o 596, que é de 10 dias na ciência e 90 dias nas outras
                       manifestações do destinatário
  --prazo-download SEGUNDOS
                       o mesmo para o 632, que é de 90 dias
  --consumo-indevido   a distribuição de DF-e bloqueia quem consulta demais, com o 656
  --tempo-bloqueio SEGUNDOS
                       quanto dura esse bloqueio (padrão: 3600)

A situação não vale para a SVC: a contingência continua no ar.

O CSC do QR Code versão 2 da NFC-e, que também está na janela:

  --csc-id N           identificador (padrão: 1)
  --csc CODIGO         código (padrão: MOCKNFE-CSC-DE-TESTE-000001)
)";

// Do terminal: escreve o resumo de cada pedido, até o Ctrl+C.
int ExecutarNoTerminal(const ConfigServidor &config, const std::filesystem::path &pasta,
                       const ClassSimulacao::Opcoes &simular)
{
    const ClassEsquemas esquemas(ClassEsquemas::Pasta());
    ClassSimulacao simulacao;
    simulacao.Mudar([&simular](ClassSimulacao::Opcoes &opcoes) { opcoes = simular; });
    ClassSefaz sefaz(pasta / "mocknfe.db", esquemas, simulacao);
    std::mutex trava;
    ClassServidor servidor(config, sefaz, simulacao, [&trava](const Pedido &pedido) {
        std::lock_guard<std::mutex> guarda(trava);
        std::cout << pedido.hora << "  " << pedido.resumo << std::endl;
    });
    servidor.Iniciar();
    {
        std::lock_guard<std::mutex> guarda(trava);
        std::cout << "MockNFe no ar, em homologação e sem valor fiscal. Ctrl+C para parar.\n";
        if (!simular.Resumo().empty())
            std::cout << "SIMULAÇÃO LIGADA: " << simular.Resumo() << "\n";
        std::cout << "\n";
        for (const std::string &caminho : servidor.Caminhos())
            std::cout << "  " << servidor.Endereco() << caminho << "\n";
        std::cout << std::endl;
    }
    servidor.Esperar();
    return 0;
}

ClassSimulacao::Situacao LerSituacao(const std::string &nome)
{
    using Situacao = ClassSimulacao::Situacao;
    if (nome == "normal")
        return Situacao::Normal;
    if (nome == "108")
        return Situacao::ParalisadoMomentaneamente;
    if (nome == "109")
        return Situacao::ParalisadoSemPrevisao;
    if (nome == "nao-responder")
        return Situacao::NaoResponder;
    if (nome == "autorizar-sem-responder")
        return Situacao::AutorizarSemResponder;
    throw MockException("Valor inválido em --situacao: " + nome + ". Use --ajuda.");
}

ClassSimulacao::Onde LerOnde(const std::string &nome)
{
    if (nome == "nfe")
        return ClassSimulacao::Onde::Nfe;
    if (nome == "nfce")
        return ClassSimulacao::Onde::Nfce;
    if (nome == "an")
        return ClassSimulacao::Onde::An;
    if (nome == "todos" || nome == "ambas") // o nome de antes do Ambiente Nacional
        return ClassSimulacao::Onde::Todos;
    throw MockException("Valor inválido em --situacao-em: " + nome + ". Use --ajuda.");
}

int Executar(int argc, char **argv)
{
    const std::vector<std::string> argumentos(argv + 1, argv + argc);
    ConfigServidor config;
    std::filesystem::path pasta = "dados";
    ClassSimulacao::Opcoes simular;
    bool janela = true;
    for (size_t i = 0; i < argumentos.size(); ++i)
    {
        const std::string &opcao = argumentos[i];
        const auto valor = [&]() -> const std::string & {
            if (i + 1 >= argumentos.size())
                throw MockException("Falta o valor de " + opcao + ".");
            return argumentos[++i];
        };
        if (opcao == "--ajuda")
        {
            if (Util::PrepararTerminal())
                std::cout << AJUDA << std::flush;
            else
                wxSafeShowMessage("MockNFe", wxString::FromUTF8(AJUDA));
            return 0;
        }
        if (opcao == "--porta")
            config.porta = Util::Inteiro(valor(), 1, 65535, "--porta");
        else if (opcao == "--endereco")
            config.endereco = valor();
        else if (opcao == "--pasta")
            pasta = Util::Caminho(valor());
        else if (opcao == "--sem-certificado")
            config.exigirCertificado = false;
        else if (opcao == "--sem-janela")
            janela = false;
        else if (opcao == "--situacao")
            simular.situacao = LerSituacao(valor());
        else if (opcao == "--situacao-em")
            simular.onde = LerOnde(valor());
        else if (opcao == "--demora")
            simular.demora = Util::Inteiro(valor(), 0, ClassSimulacao::DEMORA_MAXIMA, opcao);
        else if (opcao == "--rejeitar-proxima" || opcao == "--rejeitar-todas")
        {
            simular.rejeitar =
                opcao == "--rejeitar-todas" ? ClassSimulacao::Rejeitar::Todas : ClassSimulacao::Rejeitar::Proxima;
            simular.codigo = Util::Inteiro(valor(), ClassSimulacao::CODIGO_MINIMO, ClassSimulacao::CODIGO_MAXIMO, opcao);
        }
        else if (opcao == "--motivo")
            simular.motivo = valor();
        else if (opcao == "--recibo-105")
            simular.consultasRecibo = Util::Inteiro(valor(), 0, ClassSimulacao::CONSULTAS_MAXIMO, opcao);
        else if (opcao == "--sem-conferir-cnpj")
            simular.conferirCnpj = false;
        else if (opcao == "--svc-desativada")
            simular.svcDesativada = true;
        else if (opcao == "--prazo-cancelamento")
            simular.prazoCancelamento = Util::Inteiro(valor(), 0, ClassSimulacao::PRAZO_SUBSTITUICAO, opcao);
        else if (opcao == "--prazo-ciencia")
            simular.prazoCiencia = Util::Inteiro(valor(), 0, ClassSimulacao::PRAZO_CIENCIA, opcao);
        else if (opcao == "--prazo-manifestacao")
            simular.prazoManifestacao = Util::Inteiro(valor(), 0, ClassSimulacao::PRAZO_MANIFESTACAO, opcao);
        else if (opcao == "--prazo-download")
            simular.prazoDownload = Util::Inteiro(valor(), 0, ClassSimulacao::PRAZO_DOWNLOAD, opcao);
        else if (opcao == "--consumo-indevido")
            simular.consumoIndevido = true;
        else if (opcao == "--tempo-bloqueio")
            simular.tempoBloqueio = Util::Inteiro(valor(), 1, ClassSimulacao::BLOQUEIO_MAXIMO, opcao);
        else if (opcao == "--csc-id")
            simular.idCsc = Util::Inteiro(valor(), 1, ClassSimulacao::ID_CSC_MAXIMO, opcao);
        else if (opcao == "--csc")
            simular.csc = valor();
        else
            throw MockException("Opção desconhecida: " + opcao + ". Use --ajuda.");
    }
    if (!janela)
        Util::PrepararTerminal();

    std::filesystem::create_directories(pasta);
    const ClassCertificado certificados(pasta / "certificados");
    if (certificados.Criar() && !janela)
        std::cout << "Certificados de teste criados em " << Util::Texto(std::filesystem::absolute(pasta / "certificados"))
                  << "\nPara o ERP: cliente.pfx, senha " << ClassCertificado::SENHA_PFX << "\n\n";
    config.certificado = certificados.ServidorCertificado();
    config.chave = certificados.ServidorChave();

    return janela ? AppMockNFe::Executar(config, pasta, simular, argc, argv) : ExecutarNoTerminal(config, pasta, simular);
}
}

int main(int argc, char **argv)
{
    try
    {
        return Executar(argc, argv);
    }
    catch (const std::exception &e)
    {
        if (Util::PrepararTerminal())
            std::cerr << "Erro: " << e.what() << std::endl;
        else
            wxSafeShowMessage("MockNFe", wxString::FromUTF8(e.what()));
        return 1;
    }
}

#ifdef __WXMSW__
// Programa de janela: o Windows não abre um terminal para ele e começa por aqui.
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int)
{
    return main(__argc, __argv);
}
#endif
