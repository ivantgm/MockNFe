#define CPPHTTPLIB_OPENSSL_SUPPORT
#include <httplib.h>

#include "ClassAssinatura.h"
#include "ClassCertificado.h"
#include "ClassEventoTeste.h"
#include "ClassException.h"
#include "ClassNotaTeste.h"
#include "ClassSimulacao.h"
#include "ClassSoap.h"
#include "ClassXml.h"
#include "Util.h"

#include <functional>
#include <iostream>
#include <map>
#include <vector>

namespace
{
const char *const AJUDA = R"(MockNFeCliente: envia notas fictícias, NF-e ou NFC-e, ao MockNFe.

  MockNFeCliente [opções] comando

  teste                testa todos os serviços e confere as respostas (padrão)
  status               consulta o status do serviço
  autorizar            cria, assina e envia uma nota
  lote                 envia um lote com duas notas e mostra o recibo
  recibo NUMERO        consulta um recibo
  consultar CHAVE      consulta uma nota pela chave de acesso
  cancelar CHAVE       cancela uma nota autorizada
  corrigir CHAVE TEXTO envia uma carta de correção, com 15 caracteres ou mais
  inutilizar SERIE INICIO FIM
                       inutiliza os números, deste ano, da empresa fictícia
  substituir CHAVE SUBSTITUTA
                       cancela uma NFC-e que foi emitida de novo com a outra chave

  --porta N            porta do MockNFe (padrão: 8443)
  --pasta CAMINHO      a mesma pasta do MockNFe (padrão: dados)
  --salvar CAMINHO     grava ali os XMLs enviados e recebidos
  --svc QUAL           usa a contingência: an (tpEmis 6) ou rs (tpEmis 7)
  --nfce               usa os endereços e o modelo da NFC-e
  --qrcode VERSAO      QR Code da NFC-e: 2, com o CSC padrão do MockNFe, ou 3 (padrão)
  --offline            NFC-e emitida em contingência (tpEmis 9)
)";

std::string Valor(const std::string &xml, const std::string &caminho)
{
    return ClassXml::Valor(ClassXml(xml).Raiz(), caminho);
}

// Troca o texto, que precisa existir, na primeira vez em que aparece.
std::string Trocar(std::string xml, const std::string &antigo, const std::string &novo)
{
    const size_t posicao = xml.find(antigo);
    if (posicao == std::string::npos)
        throw MockException("O teste não achou o texto \"" + antigo + "\" para trocar.");
    return xml.replace(posicao, antigo.size(), novo);
}

class Cliente
{
public:
    Cliente(int porta, const std::filesystem::path &pasta, const std::filesystem::path &salvar)
        : m_porta(porta), m_certificados(pasta / "certificados"), m_salvar(salvar)
    {
        if (!std::filesystem::exists(m_certificados.ClienteCertificado()))
            throw MockException("Não achei os certificados de teste em " + Util::Texto(pasta / "certificados") +
                                ". Abra o MockNFe primeiro, e use a mesma --pasta.");
        if (!m_salvar.empty())
            std::filesystem::create_directories(m_salvar);
    }

    // Vazio para a NF-e, "nfce" para a NFC-e, "an" ou "rs" para a contingência.
    void Usar(const std::string &endereco) { m_endereco = endereco; }

    std::string Enviar(const std::string &servico, const std::string &caminhoSvrs, const std::string &xml)
    {
        const std::string caminho = m_endereco == "an"     ? "/svc-an/" + servico + "/" + servico + ".asmx"
                                    : m_endereco == "rs"   ? "/svc-rs" + caminhoSvrs
                                    : m_endereco == "nfce" ? "/nfce" + caminhoSvrs
                                                           : caminhoSvrs;
        const std::string certificado = Util::Texto(m_certificados.ClienteCertificado());
        const std::string chave = Util::Texto(m_certificados.ClienteChave());
        const std::string servidor = Util::Texto(m_certificados.ServidorCertificado());
        httplib::SSLClient http("127.0.0.1", m_porta, certificado, chave);
        http.set_ca_cert_path(servidor);
        http.enable_server_certificate_verification(true);
        http.set_connection_timeout(5);
        http.set_read_timeout(150); // a demora simulada vai até 120 segundos
        const auto resposta = http.Post(caminho, ClassSoap::Pedido(servico, xml), "application/soap+xml; charset=utf-8");
        if (!resposta)
            throw MockException("O MockNFe não respondeu em https://127.0.0.1:" + std::to_string(m_porta) + ": " +
                                httplib::to_string(resposta.error()) + ".");
        if (resposta->status != 200)
            throw MockException("O MockNFe respondeu com o erro HTTP " + std::to_string(resposta->status) + ":\n" +
                                resposta->body);
        const std::string retorno = ClassSoap::LerResposta(resposta->body);
        const std::string codigo = Valor(retorno, "cStat").empty() ? Valor(retorno, "infInut/cStat") : Valor(retorno, "cStat");
        if (codigo < "200") // os recusados podem não passar no esquema
            Salvar(xml);
        Salvar(retorno);
        return retorno;
    }

    std::string Status()
    {
        return Status(PedidoStatus());
    }

    std::string Status(const std::string &pedido)
    {
        return Enviar("NFeStatusServico4", "/ws/NfeStatusServico/NfeStatusServico4.asmx", pedido);
    }

    static std::string PedidoStatus()
    {
        return Mensagem("consStatServ", "<tpAmb>2</tpAmb><cUF>35</cUF><xServ>STATUS</xServ>");
    }

    std::string Autorizar(const std::vector<std::string> &notas, bool sincrono)
    {
        std::string conteudo = std::string("<idLote>1</idLote><indSinc>") + (sincrono ? "1" : "0") + "</indSinc>";
        for (const std::string &nota : notas)
            conteudo += nota;
        return Enviar("NFeAutorizacao4", "/ws/NfeAutorizacao/NFeAutorizacao4.asmx", Mensagem("enviNFe", conteudo));
    }

    std::string Recibo(const std::string &recibo)
    {
        return Enviar("NFeRetAutorizacao4", "/ws/NfeRetAutorizacao/NFeRetAutorizacao4.asmx",
                      Mensagem("consReciNFe", "<tpAmb>2</tpAmb><nRec>" + recibo + "</nRec>"));
    }

    std::string Consultar(const std::string &chave)
    {
        return Enviar("NFeConsultaProtocolo4", "/ws/NfeConsulta/NfeConsulta4.asmx",
                      Mensagem("consSitNFe", "<tpAmb>2</tpAmb><xServ>CONSULTAR</xServ><chNFe>" + Util::EscaparXml(chave) +
                                                 "</chNFe>"));
    }

    static std::string PedidoEventos(const std::vector<std::string> &eventos)
    {
        std::string conteudo = "<idLote>1</idLote>";
        for (const std::string &evento : eventos)
            conteudo += evento;
        return Mensagem("envEvento", conteudo, "1.00");
    }

    std::string EnviarEventos(const std::string &pedido)
    {
        return Enviar("NFeRecepcaoEvento4", "/ws/recepcaoevento/recepcaoevento4.asmx", pedido);
    }

    // O inutNFe já é o elemento assinado e a mensagem inteira.
    std::string Inutilizar(const std::string &assinada)
    {
        return Enviar("NFeInutilizacao4", "/ws/nfeinutilizacao/nfeinutilizacao4.asmx", assinada);
    }

    std::string Assinar(const std::string &nota) const
    {
        return ClassAssinatura::Assinar(nota, Util::LerArquivo(m_certificados.ClienteCertificado()),
                                        Util::LerArquivo(m_certificados.ClienteChave()));
    }

    std::string QrCode(const std::string &assinada, int versao, int idCsc = 1,
                       const std::string &csc = ClassSimulacao::CSC_TESTE) const
    {
        return ClassAssinatura::QrCode(assinada, versao, Util::LerArquivo(m_certificados.ClienteChave()), idCsc, csc);
    }

    std::string AssinarNfce(const std::string &nota, int versao) const
    {
        const std::string assinada = Assinar(nota);
        return ClassAssinatura::IncluirQrCode(assinada, QrCode(assinada, versao));
    }

    // A nota com o protocolo, que é o arquivo que o emitente guarda.
    void SalvarProc(const std::string &nota, const std::string &retorno)
    {
        const auto protocolos = ClassXml::Trechos(retorno, "protNFe");
        if (!protocolos.empty())
            Salvar(std::string("<nfeProc versao=\"4.00\" xmlns=\"") + ClassXml::NS_NFE + "\">" + nota + protocolos[0] +
                   "</nfeProc>");
    }

private:
    static std::string Mensagem(const std::string &raiz, const std::string &conteudo, const std::string &versao = "4.00")
    {
        return "<" + raiz + " versao=\"" + versao + "\" xmlns=\"" + ClassXml::NS_NFE + "\">" + conteudo + "</" + raiz + ">";
    }

    void Salvar(const std::string &xml)
    {
        if (m_salvar.empty())
            return;
        char numero[16];
        std::snprintf(numero, sizeof(numero), "%02d-", ++m_salvos);
        Util::GravarArquivo(m_salvar / (numero + ClassXml::Nome(ClassXml(xml).Raiz()) + ".xml"), xml);
    }

    int m_porta;
    ClassCertificado m_certificados;
    std::filesystem::path m_salvar;
    std::string m_endereco;
    int m_salvos = 0;
};

void Mostrar(const std::string &retorno)
{
    if (!Valor(retorno, "infInut/cStat").empty())
    {
        std::cout << Valor(retorno, "infInut/cStat") << " " << Valor(retorno, "infInut/xMotivo")
                  << "\nProtocolo: " << Valor(retorno, "infInut/nProt") << "\n";
        return;
    }
    std::cout << Valor(retorno, "cStat") << " " << Valor(retorno, "xMotivo") << "\n";
    const std::string nota = Valor(retorno, "protNFe/infProt/cStat");
    if (!nota.empty())
        std::cout << "Nota: " << nota << " " << Valor(retorno, "protNFe/infProt/xMotivo")
                  << "\nChave: " << Valor(retorno, "protNFe/infProt/chNFe")
                  << "\nProtocolo: " << Valor(retorno, "protNFe/infProt/nProt") << "\n";
    const std::string evento = Valor(retorno, "retEvento/infEvento/cStat");
    if (!evento.empty())
        std::cout << "Evento: " << evento << " " << Valor(retorno, "retEvento/infEvento/xMotivo")
                  << "\nProtocolo: " << Valor(retorno, "retEvento/infEvento/nProt") << "\n";
}

// Os eventos do tipo que a consulta da nota devolveu.
int ContarEventos(const std::string &consulta, const std::string &tipo = "")
{
    int quantidade = 0;
    const ClassXml xml(consulta);
    for (const xmlNodePtr evento : ClassXml::Filhos(xml.Raiz(), "procEventoNFe"))
        quantidade += tipo.empty() || ClassXml::Valor(evento, "evento/infEvento/tpEvento") == tipo;
    return quantidade;
}

using Conferir = std::function<void(const std::string &nome, const std::string &valor, const std::string &esperado)>;

// Cada rejeição que dá para provocar pelo envio.
void TestarRejeicoes(Cliente &cliente, const Conferir &conferir)
{
    const auto status = [&](const std::string &nome, const std::string &pedido, const std::string &codigo) {
        conferir(nome, Valor(cliente.Status(pedido), "cStat"), codigo);
    };
    const std::string pedido = Cliente::PedidoStatus();
    status("XML mal formado", Trocar(pedido, "</xServ>", ""), "243");
    status("Prefixo de namespace",
           "<nfe:consStatServ versao=\"4.00\" xmlns:nfe=\"" + std::string(ClassXml::NS_NFE) +
               "\"><nfe:tpAmb>2</nfe:tpAmb><nfe:cUF>35</nfe:cUF><nfe:xServ>STATUS</nfe:xServ></nfe:consStatServ>",
           "404");
    status("Quebra de linha entre as tags", Trocar(pedido, "<cUF>", "\n<cUF>"), "588");
    status("Quebra de linha no fim", pedido + "\n", "588");
    status("Versão 3.10", Trocar(pedido, "4.00", "3.10"), "239");
    status("UF que não existe", Trocar(pedido, "<cUF>35", "<cUF>99"), "410");
    status("Sem namespace", Trocar(pedido, std::string(" xmlns=\"") + ClassXml::NS_NFE + "\"", ""), "587");
    status("Esquema do status", Trocar(pedido, "STATUS", "OUTRO"), "215");
    status("Mensagem de outro serviço", "<consSitNFe versao=\"4.00\" xmlns=\"" + std::string(ClassXml::NS_NFE) + "\"/>", "516");
    conferir("Esquema da consulta", Valor(cliente.Consultar("123"), "cStat"), "215");
    conferir("Esquema do recibo", Valor(cliente.Recibo("123"), "cStat"), "215");

    const auto lote = [&](const std::string &nome, const std::vector<std::string> &notas, const std::string &codigo) {
        conferir(nome, Valor(cliente.Autorizar(notas, notas.size() == 1), "cStat"), codigo);
    };
    const ClassNotaTeste nota = ClassNotaTeste::Criar();
    const std::string certa = cliente.Assinar(nota.xml);
    std::string digitoErrado = nota.chave;
    digitoErrado.back() = nota.chave.back() == '9' ? '0' : static_cast<char>(nota.chave.back() + 1);
    conferir("Consulta com o dígito da chave errado", Valor(cliente.Consultar(digitoErrado), "cStat"), "236");
    lote("Esquema de uma nota", {cliente.Assinar(Trocar(nota.xml, "<NCM>61091000", "<NCM>6109100X"))}, "225");
    lote("Nota sem assinatura", {nota.xml}, "225");
    lote("Uma nota errada recusa o lote inteiro", {certa, ClassNotaTeste::Criar().xml}, "225");
    lote("Assinatura em SHA-256", {Trocar(certa, "xmldsig#rsa-sha1", "xmldsig#rsa-sha256")}, "225");
    lote("Prefixo na assinatura", {Trocar(Trocar(certa, "<KeyInfo>", "<ds:KeyInfo xmlns:ds=\"http://www.w3.org/2000/09/xmldsig#\">"),
                                          "</KeyInfo>", "</ds:KeyInfo>")}, "404");

    // As outras são de cada nota, no protNFe.
    const auto rejeitar = [&](const std::string &nome, const std::string &assinada, const std::string &codigo) {
        conferir(nome, Valor(cliente.Autorizar({assinada}, true), "protNFe/infProt/cStat"), codigo);
    };
    rejeitar("Nota em produção", Trocar(certa, "<tpAmb>2", "<tpAmb>1"), "252");
    rejeitar("Modelo 65", Trocar(certa, "<mod>55", "<mod>65"), "450");
    rejeitar("Assinatura de outro Id", Trocar(certa, "URI=\"#NFe" + nota.chave, "URI=\"#NFe" + digitoErrado), "298");
    const std::string conteudo = Valor(certa, "Signature/KeyInfo/X509Data/X509Certificate");
    rejeitar("Certificado ilegível", Trocar(certa, conteudo, "AAAA"), "290");
    rejeitar("Nota mudada depois de assinada", Trocar(certa, "VENDA DE MERCADORIA", "VENDA DE MERCADORIAS"), "297");
    const std::string valor = Valor(certa, "Signature/SignatureValue");
    rejeitar("SignatureValue errado", Trocar(certa, valor, (valor[0] == 'A' ? "B" : "A") + valor.substr(1)), "297");

    const std::string cnpj = ClassCertificado::CNPJ;
    const auto certificado = [&](const std::string &nome, const ClassCertificado::Teste &teste, const std::string &codigo,
                                 const std::string &emitente = ClassCertificado::CNPJ) {
        rejeitar(nome, ClassAssinatura::Assinar(ClassNotaTeste::Criar(0, 0, emitente).xml, teste.certificado, teste.chave), codigo);
    };
    certificado("Certificado vencido", ClassCertificado::CriarTeste("EMPRESA:" + cnpj, "UTF8:" + cnpj, -30, -1), "291");
    certificado("Certificado que ainda não vale", ClassCertificado::CriarTeste("EMPRESA:" + cnpj, "UTF8:" + cnpj, 2, 30), "291");
    certificado("Certificado sem CNPJ", ClassCertificado::CriarTeste("PESSOA:11144477735", ""), "292");
    certificado("Certificado de outra empresa", ClassCertificado::CriarTeste("OUTRA", "UTF8:98765432000198"), "213");
    certificado("CNPJ de uma filial", ClassCertificado::CriarTeste("EMPRESA", "PRINTABLE:12345678000276"), "100");
    certificado("CNPJ em OCTET STRING", ClassCertificado::CriarTeste("EMPRESA", "OCT:" + cnpj), "100");
    certificado("CNPJ só no nome", ClassCertificado::CriarTeste("EMPRESA:" + cnpj, ""), "100");
    certificado("CNPJ com letras", ClassCertificado::CriarTeste("EMPRESA", "UTF8:12ABC34501DE35"), "100", "12ABC34501DE35");

    const std::string campoNumero = "<nNF>" + Valor(nota.xml, "infNFe/ide/nNF");
    rejeitar("Chave diferente dos campos", cliente.Assinar(Trocar(nota.xml, campoNumero, "<nNF>1")), "502");
    rejeitar("Dígito da chave errado",
             cliente.Assinar(Trocar(Trocar(nota.xml, "NFe" + nota.chave, "NFe" + digitoErrado),
                                    std::string("<cDV>") + nota.chave.back(), std::string("<cDV>") + digitoErrado.back())),
             "253");
    rejeitar("Emissão daqui a 10 minutos", cliente.Assinar(ClassNotaTeste::Criar(0, 10 * 60).xml), "703");
    rejeitar("Emissão daqui a 2 minutos", cliente.Assinar(ClassNotaTeste::Criar(0, 2 * 60).xml), "100");
    rejeitar("Emissão há 31 dias", cliente.Assinar(ClassNotaTeste::Criar(0, -31LL * 24 * 60 * 60).xml), "228");
    rejeitar("Emissão há 29 dias", cliente.Assinar(ClassNotaTeste::Criar(0, -29LL * 24 * 60 * 60).xml), "100");
    rejeitar("Nome do destinatário", cliente.Assinar(Trocar(nota.xml, "<xNome>NF-E EMITIDA EM", "<xNome>NOTA EMITIDA EM")), "598");

    // Depois de tantas rejeições, a nota certa continua valendo, e o número dela não se repete.
    rejeitar("A mesma nota, sem mudar nada", certa, "100");
    const int numero = std::stoi(Valor(nota.xml, "infNFe/ide/nNF"));
    const std::string repetida = cliente.Autorizar({cliente.Assinar(ClassNotaTeste::Criar(numero).xml)}, true);
    conferir("Mesmo número com outra chave", Valor(repetida, "protNFe/infProt/cStat"), "539");
    conferir("Chave da outra no motivo",
             Valor(repetida, "protNFe/infProt/xMotivo").find("[chNFe:" + nota.chave + "]") != std::string::npos ? "sim" : "não", "sim");

    const ClassNotaTeste primeira = ClassNotaTeste::Criar();
    const std::string assinada = cliente.Assinar(primeira.xml);
    const std::string mesmoNumero =
        cliente.Assinar(ClassNotaTeste::Criar(std::stoi(Valor(primeira.xml, "infNFe/ide/nNF"))).xml);
    // O Id é único no esquema: a mesma chave duas vezes recusa o lote.
    lote("Mesma nota duas vezes no lote", {assinada, assinada}, "225");
    const ClassXml recibo(cliente.Recibo(Valor(cliente.Autorizar({assinada, mesmoNumero}, false), "infRec/nRec")));
    std::string codigos;
    for (const xmlNodePtr protocolo : ClassXml::Filhos(recibo.Raiz(), "protNFe"))
        codigos += (codigos.empty() ? "" : " ") + ClassXml::Valor(protocolo, "infProt/cStat");
    conferir("Mesmo número no mesmo lote", codigos, "100 539");
}

// Envia uma nota nova e devolve o protocolo.
std::string Autorizada(Cliente &cliente, const ClassNotaTeste &nota)
{
    const std::string retorno = cliente.Autorizar({cliente.Assinar(nota.xml)}, true);
    if (Valor(retorno, "protNFe/infProt/cStat") != "100")
        throw MockException("O teste precisava de uma nota autorizada, e ela voltou com " +
                            Valor(retorno, "protNFe/infProt/cStat") + ".");
    return Valor(retorno, "protNFe/infProt/nProt");
}

void TestarEventos(Cliente &cliente, const Conferir &conferir)
{
    const auto enviar = [&](const std::string &nome, const std::string &assinado, const std::string &codigo) {
        const std::string retorno = cliente.EnviarEventos(Cliente::PedidoEventos({assinado}));
        conferir(nome, Valor(retorno, "retEvento/infEvento/cStat"), codigo);
    };
    const auto evento = [&](const std::string &nome, const ClassEventoTeste &teste, const std::string &codigo) {
        enviar(nome, cliente.Assinar(teste.Xml()), codigo);
    };
    const auto mudar = [](ClassEventoTeste teste, const std::function<void(ClassEventoTeste &)> &mudanca) {
        mudanca(teste);
        return teste;
    };
    const std::string cnpj = ClassCertificado::CNPJ;
    const std::string texto = "O NOME DA RUA CERTO E RUA DAS FLORES";
    const ClassNotaTeste nota = ClassNotaTeste::Criar();
    const std::string protocolo = Autorizada(cliente, nota);
    const ClassEventoTeste cancelar = ClassEventoTeste::Cancelar(nota.chave, protocolo);
    const ClassEventoTeste corrigir = ClassEventoTeste::Corrigir(nota.chave, texto);
    const std::string assinado = cliente.Assinar(cancelar.Xml());

    const auto lote = [&](const std::string &nome, const std::string &pedido, const std::string &codigo) {
        conferir(nome, Valor(cliente.EnviarEventos(pedido), "cStat"), codigo);
    };
    const std::string pedido = Cliente::PedidoEventos({assinado});
    lote("Esquema do lote de eventos", Trocar(pedido, "<idLote>1", "<idLote>A"), "215");
    lote("Evento sem assinatura", Cliente::PedidoEventos({cancelar.Xml()}), "215");
    lote("Versão 4.00 no lote de eventos", Trocar(pedido, "1.00", "4.00"), "239");
    lote("Quebra de linha no lote de eventos", pedido + "\n", "588");

    enviar("Evento em produção", Trocar(assinado, "<tpAmb>2", "<tpAmb>1"), "252");
    evento("Tipo de evento que o MockNFe não tem", mudar(cancelar, [](ClassEventoTeste &e) { e.tipo = "210200"; }), "491");
    evento("Órgão de outro estado", mudar(cancelar, [](ClassEventoTeste &e) { e.orgao = "43"; }), "455");
    enviar("Versão do evento", cliente.Assinar(Trocar(cancelar.Xml(), "<verEvento>1.00", "<verEvento>2.00")), "492");
    enviar("Justificativa curta", cliente.Assinar(Trocar(cancelar.Xml(), "VENDA CANCELADA PELO CLIENTE", "CURTA")), "493");
    evento("Correção curta", ClassEventoTeste::Corrigir(nota.chave, "CURTA"), "493");
    enviar("Assinatura de outro Id no evento", Trocar(assinado, "URI=\"#ID110111", "URI=\"#ID110110"), "298");
    enviar("Certificado ilegível no evento",
           Trocar(assinado, Valor(assinado, "Signature/KeyInfo/X509Data/X509Certificate"), "AAAA"), "290");
    enviar("Evento mudado depois de assinado", Trocar(assinado, "PELO CLIENTE", "PELA CLIENTE"), "297");
    const auto certificado = [&](const std::string &nome, const ClassCertificado::Teste &teste, const std::string &codigo) {
        enviar(nome, ClassAssinatura::Assinar(cancelar.Xml(), teste.certificado, teste.chave), codigo);
    };
    certificado("Certificado vencido no evento", ClassCertificado::CriarTeste("EMPRESA:" + cnpj, "UTF8:" + cnpj, -30, -1), "291");
    certificado("Certificado sem CNPJ no evento", ClassCertificado::CriarTeste("PESSOA:11144477735", ""), "292");
    certificado("Certificado de outra empresa no evento", ClassCertificado::CriarTeste("OUTRA", "UTF8:98765432000198"), "213");
    enviar("Id do evento diferente dos campos", cliente.Assinar(Trocar(cancelar.Xml(), "01\"><cOrgao>", "02\"><cOrgao>")), "572");
    evento("Segundo cancelamento", mudar(cancelar, [](ClassEventoTeste &e) { e.sequencia = 2; }), "594");
    evento("Carta de correção número 21", ClassEventoTeste::Corrigir(nota.chave, texto, 21), "594");
    evento("Nota que não existe", ClassEventoTeste::Cancelar(ClassNotaTeste::Criar().chave, protocolo), "494");
    evento("Autor que não é o emitente", mudar(cancelar, [](ClassEventoTeste &e) { e.cnpj = "12345678000276"; }), "574");
    evento("Evento antes da emissão", mudar(cancelar, [](ClassEventoTeste &e) { e.dataHora = Util::DataHora(-3600); }), "577");
    evento("Evento daqui a 10 minutos", mudar(cancelar, [](ClassEventoTeste &e) { e.dataHora = Util::DataHora(600); }), "578");
    evento("Protocolo de outra nota", ClassEventoTeste::Cancelar(nota.chave, "135000000000000"), "222");

    evento("Carta de correção", corrigir, "135");
    evento("Mesma carta de correção", corrigir, "573");
    const std::string varios = cliente.EnviarEventos(Cliente::PedidoEventos(
        {cliente.Assinar(ClassEventoTeste::Corrigir(nota.chave, texto, 2).Xml()), cliente.Assinar(corrigir.Xml())}));
    std::string codigos = Valor(varios, "cStat");
    const ClassXml xmlVarios(varios);
    for (const xmlNodePtr retorno : ClassXml::Filhos(xmlVarios.Raiz(), "retEvento"))
        codigos += " " + ClassXml::Valor(retorno, "infEvento/cStat");
    conferir("Dois eventos em um lote", codigos, "128 135 573");
    std::string consulta = cliente.Consultar(nota.chave);
    conferir("Consulta com carta de correção", Valor(consulta, "cStat"), "100");
    conferir("Cartas na consulta", std::to_string(ContarEventos(consulta, "110110")), "2");

    enviar("Cancelamento", assinado, "135");
    evento("Cancelar de novo", cancelar, "573");
    evento("Carta de correção em nota cancelada", ClassEventoTeste::Corrigir(nota.chave, texto, 3), "580");
    consulta = cliente.Consultar(nota.chave);
    conferir("Consulta da nota cancelada", Valor(consulta, "cStat"), "101");
    conferir("Eventos na consulta", std::to_string(ContarEventos(consulta)), "3");

    const ClassCertificado::Teste letras = ClassCertificado::CriarTeste("EMPRESA", "UTF8:12ABC34501DE35");
    const ClassNotaTeste comLetras = ClassNotaTeste::Criar(0, 0, "12ABC34501DE35");
    const std::string autorizada =
        cliente.Autorizar({ClassAssinatura::Assinar(comLetras.xml, letras.certificado, letras.chave)}, true);
    enviar("Cancelamento com letras no CNPJ",
           ClassAssinatura::Assinar(
               ClassEventoTeste::Cancelar(comLetras.chave, Valor(autorizada, "protNFe/infProt/nProt")).Xml(),
               letras.certificado, letras.chave),
           "135");
    conferir("Consulta dela", Valor(cliente.Consultar(comLetras.chave), "cStat"), "101");
}

void TestarInutilizacao(Cliente &cliente, const Conferir &conferir)
{
    const auto enviar = [&](const std::string &nome, const std::string &assinada, const std::string &codigo) {
        conferir(nome, Valor(cliente.Inutilizar(assinada), "infInut/cStat"), codigo);
    };
    const auto inutilizar = [&](const std::string &nome, const ClassInutilizacaoTeste &teste, const std::string &codigo) {
        enviar(nome, cliente.Assinar(teste.Xml()), codigo);
    };
    // Uma nota fica com o número sorteado, e a faixa começa logo depois.
    const ClassNotaTeste nota = ClassNotaTeste::Criar();
    Autorizada(cliente, nota);
    const int usado = std::stoi(Valor(nota.xml, "infNFe/ide/nNF"));
    const int inicio = usado > 999900000 ? usado - 1000 : usado + 1;
    const ClassInutilizacaoTeste faixa(1, inicio, inicio + 9);
    const std::string certa = cliente.Assinar(faixa.Xml());

    enviar("Esquema da inutilização", cliente.Assinar(Trocar(faixa.Xml(), "NUMEROS PULADOS POR ENGANO", "CURTA")), "215");
    enviar("Id da inutilização diferente dos campos", cliente.Assinar(Trocar(faixa.Xml(), "<serie>1<", "<serie>2<")), "215");
    enviar("Inutilização em produção", Trocar(certa, "<tpAmb>2", "<tpAmb>1"), "252");
    enviar("Inutilização mudada depois de assinada", Trocar(certa, "POR ENGANO", "SEM QUERER"), "297");
    enviar("Assinatura de outro Id na inutilização", Trocar(certa, "URI=\"#ID35", "URI=\"#ID43"), "298");
    const ClassCertificado::Teste outra = ClassCertificado::CriarTeste("OUTRA", "UTF8:98765432000198");
    enviar("Inutilização com certificado de outra empresa",
           ClassAssinatura::Assinar(faixa.Xml(), outra.certificado, outra.chave), "213");
    inutilizar("Faixa ao contrário", ClassInutilizacaoTeste(1, 20, 10), "224");
    inutilizar("10.001 números", ClassInutilizacaoTeste(2, 1, 10001), "201");
    const auto noAno = [](const std::string &ano) {
        ClassInutilizacaoTeste teste(2, 1, 1);
        teste.ano = ano;
        return teste;
    };
    inutilizar("Ano que vem", noAno(std::to_string(std::stoi(Util::Ano2()) + 1)), "453");
    inutilizar("Ano de 2005", noAno("05"), "454");
    inutilizar("Número já usado", ClassInutilizacaoTeste(1, usado, usado), "241");

    enviar("Inutilização", certa, "102");
    inutilizar("A mesma faixa", faixa, "563");
    inutilizar("Faixa que cruza com outra", ClassInutilizacaoTeste(1, inicio + 9, inicio + 12), "256");
    const std::string recusada = cliente.Autorizar({cliente.Assinar(ClassNotaTeste::Criar(inicio + 5).xml)}, true);
    conferir("Nota com número inutilizado", Valor(recusada, "protNFe/infProt/cStat"), "206");
}

void TestarContingencia(Cliente &cliente, const Conferir &conferir)
{
    const std::string cnpj = ClassCertificado::CNPJ;
    const auto status = [&](const std::string &nome, const std::string &svc, const std::string &uf, const std::string &codigo) {
        cliente.Usar(svc);
        conferir(nome, Valor(cliente.Status(Trocar(Cliente::PedidoStatus(), "<cUF>35", "<cUF>" + uf)), "cStat"), codigo);
    };
    status("Status da SVC-AN", "an", "35", "107");
    status("Paraná na SVC-AN", "an", "41", "410");
    status("Status da SVC-RS", "rs", "41", "107");
    status("São Paulo na SVC-RS", "rs", "35", "410");

    const auto nota = [&](const std::string &nome, const std::string &svc, const std::string &xml, const std::string &codigo) {
        cliente.Usar(svc);
        const std::string retorno = cliente.Autorizar({cliente.Assinar(xml)}, true);
        conferir(nome, Valor(retorno, "protNFe/infProt/cStat"), codigo);
        return Valor(retorno, "protNFe/infProt/nProt");
    };
    const auto criar = [&](int tpEmis, const std::string &uf = "35") { return ClassNotaTeste::Criar(0, 0, cnpj, tpEmis, uf); };
    nota("tpEmis 1 na SVC-AN", "an", criar(1).xml, "713");
    nota("tpEmis 7 na SVC-AN", "an", criar(7).xml, "713");
    nota("tpEmis 6 na SVC-RS", "rs", criar(6, "41").xml, "713");
    nota("tpEmis 6 na Sefaz normal", "", criar(6).xml, "570");
    nota("tpEmis 7 na Sefaz normal", "", criar(7, "41").xml, "570");
    const std::string xml = criar(6).xml;
    const std::string entrada = Valor(xml, "infNFe/ide/dhCont");
    const std::string justificativa = "<dhCont>" + entrada + "</dhCont><xJust>SEFAZ DO ESTADO FORA DO AR</xJust>";
    nota("Contingência sem justificativa", "an", Trocar(xml, justificativa, ""), "557");
    nota("Justificativa sem contingência", "", Trocar(criar(1).xml, "</verProc>", "</verProc>" + justificativa), "556");
    nota("Contingência daqui a 1 hora", "an", Trocar(xml, "<dhCont>" + entrada, "<dhCont>" + Util::DataHora(3600)), "558");

    const ClassNotaTeste an = criar(6);
    const std::string protocolo = nota("Nota na SVC-AN", "an", an.xml, "100");
    conferir("Começo do protocolo da SVC-AN", protocolo.substr(0, 3), "235");
    const ClassNotaTeste rs = criar(7, "41");
    conferir("Começo do protocolo da SVC-RS", nota("Nota na SVC-RS", "rs", rs.xml, "100").substr(0, 3), "141");
    conferir("Consulta na SVC-RS", Valor(cliente.Consultar(rs.chave), "cStat"), "100");
    cliente.Usar("an");
    conferir("Nota do Paraná consultada na SVC-AN", Valor(cliente.Consultar(rs.chave), "cStat"), "410");
    const std::string cancelamento = cliente.EnviarEventos(
        Cliente::PedidoEventos({cliente.Assinar(ClassEventoTeste::Cancelar(an.chave, protocolo).Xml())}));
    conferir("Cancelamento na SVC-AN", Valor(cancelamento, "retEvento/infEvento/cStat"), "135");
    ClassInutilizacaoTeste faixa(3, 1, 1);
    faixa.uf = "41";
    conferir("Inutilização do Paraná na SVC-AN", Valor(cliente.Inutilizar(cliente.Assinar(faixa.Xml())), "infInut/cStat"), "410");
    cliente.Usar("");
    conferir("Nota da SVC-RS na Sefaz normal", Valor(cliente.Consultar(rs.chave), "cStat"), "100");
    conferir("Nota da SVC-AN, cancelada, na Sefaz normal", Valor(cliente.Consultar(an.chave), "cStat"), "101");
}

void TestarNfce(Cliente &cliente, const Conferir &conferir)
{
    const auto enviar = [&](const std::string &nome, const std::string &assinada, const std::string &codigo) {
        const std::string retorno = cliente.Autorizar({assinada}, true);
        const std::string obtido = Valor(retorno, "protNFe/infProt/cStat");
        conferir(nome, obtido.empty() ? Valor(retorno, "cStat") : obtido, codigo);
        return Valor(retorno, "protNFe/infProt/nProt");
    };
    cliente.Usar("nfce");
    conferir("Status da NFC-e", Valor(cliente.Status(), "cStat"), "107");
    enviar("NF-e no endereço da NFC-e", cliente.Assinar(ClassNotaTeste::Criar().xml), "775");
    cliente.Usar("");
    enviar("NFC-e no endereço da NF-e", cliente.AssinarNfce(ClassNotaTeste::CriarNfce().xml, 3), "450");
    conferir("NF-e e NFC-e no mesmo lote",
             Valor(cliente.Autorizar({cliente.Assinar(ClassNotaTeste::Criar().xml),
                                      cliente.AssinarNfce(ClassNotaTeste::CriarNfce().xml, 3)}, false), "cStat"), "765");
    enviar("NF-e com tpEmis 9 e tpImp 1", cliente.Assinar(ClassNotaTeste::Criar(0, 0, ClassCertificado::CNPJ, 9).xml), "711");
    cliente.Usar("an");
    enviar("NFC-e na SVC-AN", cliente.AssinarNfce(ClassNotaTeste::CriarNfce().xml, 3), "783");
    cliente.Usar("rs");
    enviar("NFC-e na SVC-RS",
           cliente.AssinarNfce(Trocar(ClassNotaTeste::CriarNfce().xml, "<cUF>35", "<cUF>41"), 3), "783");
    cliente.Usar("nfce");

    const std::string cpf = "<dest><CPF>11144477735</CPF><indIEDest>9</indIEDest></dest>";
    const auto comDestinatario = [](const std::string &xml, const std::string &destinatario) {
        return Trocar(xml, "<det nItem", destinatario + "<det nItem");
    };
    for (const int versao : {2, 3})
    {
        const std::string qr = "QR Code " + std::to_string(versao) + ": ";
        enviar(qr + "on-line", cliente.AssinarNfce(ClassNotaTeste::CriarNfce().xml, versao), "100");
        const std::string offline = cliente.Assinar(ClassNotaTeste::CriarNfce(0, 0, 9).xml);
        const std::string certo = cliente.QrCode(offline, versao);
        const auto qrCode = [&](const std::string &nome, const std::string &nota, const std::string &texto,
                                const std::string &codigo) {
            enviar(qr + nome, ClassAssinatura::IncluirQrCode(nota, texto), codigo);
        };
        const std::string online = cliente.Assinar(ClassNotaTeste::CriarNfce().xml);
        const std::string qrOnline = cliente.QrCode(online, versao);
        const std::string marca = "|" + std::to_string(versao) + "|";
        enviar(qr + "nota sem QR Code", online, "394");
        qrCode("chave de outra nota", online, cliente.QrCode(cliente.Assinar(ClassNotaTeste::CriarNfce().xml), versao), "397");
        qrCode("outro tpAmb", online, Trocar(qrOnline, marca + "2", marca + "1"), "397");
        const std::string dia = Valor(offline, "infNFe/ide/dhEmi").substr(8, 2);
        qrCode("outro dia", offline, Trocar(certo, marca + "2|" + dia, marca + "2|" + (dia == "01" ? "02" : "01")), "397");
        qrCode("outro valor", offline, Trocar(certo, "|100.00|", "|100.01|"), "397");
        qrCode("sem o ambiente", online, qrOnline.substr(0, qrOnline.find(marca) + 2), "225");
        if (versao == 2)
        {
            const size_t digest = certo.find("|100.00|") + 8;
            const std::string outroDigest = certo.substr(0, digest) + std::string(56, 'a') + certo.substr(digest + 56);
            qrCode("outro digVal", offline, outroDigest, "397");
            qrCode("outro identificador do CSC", online, cliente.QrCode(online, 2, 2), "462");
            qrCode("outro CSC", online, cliente.QrCode(online, 2, 1, "OUTRO"), "464");
            qrCode("outro CSC off-line", offline, cliente.QrCode(offline, 2, 1, "OUTRO"), "464");
            const size_t hash = certo.rfind('|');
            qrCode("off-line, com o hash em minúsculas", offline, certo.substr(0, hash) + Util::Minusculas(certo.substr(hash)), "100");
        }
        else
        {
            qrCode("on-line com assinatura", online, qrOnline + "|AAAA", "225");
            qrCode("off-line sem assinatura", offline, certo.substr(0, certo.rfind('|')), "225");
            qrCode("destinatário que não está na nota", offline, Trocar(certo, "|100.00|||", "|100.00|2|11144477735|"), "399");
            const std::string comCpf = cliente.Assinar(comDestinatario(ClassNotaTeste::CriarNfce(0, 0, 9).xml, cpf));
            const std::string qrCpf = cliente.QrCode(comCpf, 3);
            qrCode("sem o destinatário da nota", comCpf, Trocar(qrCpf, "|2|11144477735|", "|||"), "397");
            qrCode("outro CPF", comCpf, Trocar(qrCpf, "|11144477735|", "|52998224725|"), "397");
            qrCode("off-line com CPF", comCpf, qrCpf, "100");
            const std::string estrangeiro = cliente.Assinar(
                comDestinatario(ClassNotaTeste::CriarNfce(0, 0, 9).xml,
                                "<dest><idEstrangeiro>AB123456</idEstrangeiro><indIEDest>9</indIEDest></dest>"));
            qrCode("off-line com estrangeiro", estrangeiro, cliente.QrCode(estrangeiro, 3), "100");
            qrCode("off-line sem destinatário", offline, certo, "100");
        }
    }
    const ClassNotaTeste antiga = ClassNotaTeste::CriarNfce();
    enviar("QR Code versão 1",
           ClassAssinatura::IncluirQrCode(cliente.Assinar(antiga.xml),
                                          "https://www.homologacao.nfce.fazenda.sp.gov.br/qrcode?chNFe=" + antiga.chave +
                                              "&nVersao=100&tpAmb=2&dhEmi=" + std::string(50, 'a') + "&vNF=100.00&vICMS=18.00&digVal=" +
                                              std::string(56, 'a') + "&cIdToken=000001&cHashQRCode=" + std::string(40, 'a')),
           "398");

    std::cout << "\n";
    const std::string xml = ClassNotaTeste::CriarNfce().xml;
    const auto regra = [&](const std::string &nome, const std::string &nota, const std::string &codigo) {
        for (const int versao : {2, 3})
            enviar(nome, cliente.AssinarNfce(nota, versao), codigo);
    };
    const auto trocar = [&](const std::string &nome, const std::string &antigo, const std::string &novo, const std::string &codigo) {
        regra(nome, Trocar(xml, antigo, novo), codigo);
    };
    regra("Emitida há 10 minutos", ClassNotaTeste::CriarNfce(0, -600).xml, "704");
    enviar("Emitida há 10 minutos, em contingência", cliente.AssinarNfce(ClassNotaTeste::CriarNfce(0, -600, 9).xml, 3), "100");
    trocar("Data de saída", "</dhEmi>", "</dhEmi><dhSaiEnt>" + Util::DataHora() + "</dhSaiEnt>", "705");
    trocar("Nota de entrada", "<tpNF>1", "<tpNF>0", "706");
    trocar("Outro estado", "<idDest>1", "<idDest>2", "707");
    trocar("DANFE da NF-e", "<tpImp>4", "<tpImp>1", "709");
    trocar("Devolução", "<finNFe>1", "<finNFe>4", "715");
    trocar("Não é consumidor final", "<indFinal>1", "<indFinal>0", "716");
    for (const std::string presenca : {"0", "2", "3", "9"})
        trocar("indPres " + presenca, "<indPres>1", "<indPres>" + presenca, "717");
    regra("Destinatário contribuinte", comDestinatario(xml, Trocar(cpf, "<indIEDest>9", "<indIEDest>2")), "789");
    regra("IE do destinatário", comDestinatario(xml, Trocar(cpf, "</indIEDest>", "</indIEDest><IE>110042490114</IE>")), "729");
    trocar("IPI", "<PIS>", "<IPI><cEnq>999</cEnq><IPINT><CST>53</CST></IPINT></IPI><PIS>", "742");
    trocar("Frete", "<modFrete>9", "<modFrete>0", "753");
    trocar("Cobrança", "<pag>", "<cobr><fat><nFat>1</nFat></fat></cobr><pag>", "760");
    trocar("Descrição do primeiro produto", "<xProd>NOTA FISCAL EMITIDA", "<xProd>CAMISETA EMITIDA", "373");
    enviar("Frete na entrega em domicílio",
           cliente.AssinarNfce(Trocar(Trocar(ClassNotaTeste::CriarNfce().xml, "<indPres>1", "<indPres>4"), "<modFrete>9", "<modFrete>0"),
                               3), "100");

    std::cout << "\n";
    // Emitente com CPF: na chave, ele tem zeros na frente.
    const auto pessoaFisica = [&](int tpEmis) {
        return cliente.Assinar(Trocar(ClassNotaTeste::CriarNfce(0, 0, tpEmis, "35", "00011144477735").xml,
                                      "<CNPJ>00011144477735</CNPJ>", "<CPF>11144477735</CPF>"));
    };
    for (const int tpEmis : {1, 9})
    {
        const std::string modo = tpEmis == 9 ? ", off-line" : ", on-line";
        for (const int versao : {2, 3})
        {
            const std::string fisica = pessoaFisica(tpEmis);
            enviar("Emitente com CPF, QR Code " + std::to_string(versao) + modo,
                   ClassAssinatura::IncluirQrCode(fisica, cliente.QrCode(fisica, versao)), versao == 2 ? "444" : "100");
        }
    }
    const std::string offline = cliente.Assinar(ClassNotaTeste::CriarNfce(0, 0, 9).xml);
    const std::string qrCerto = cliente.QrCode(offline, 3);
    const auto assinaturaQr = [&](const std::string &nome, const std::string &qrCode) {
        enviar(nome, ClassAssinatura::IncluirQrCode(offline, qrCode), "583");
    };
    const size_t assinaturaEm = qrCerto.rfind('|') + 1;
    assinaturaQr("Assinatura do QR Code que não é uma", qrCerto.substr(0, assinaturaEm) + "AAAA");
    assinaturaQr("Assinatura do QR Code de outra nota",
                 qrCerto.substr(0, assinaturaEm) +
                     [&] {
                         const std::string outro = cliente.QrCode(cliente.Assinar(ClassNotaTeste::CriarNfce(0, 0, 9).xml), 3);
                         return outro.substr(outro.rfind('|') + 1);
                     }());
    assinaturaQr("Assinatura do QR Code com outro certificado",
                 ClassAssinatura::QrCode(offline, 3, ClassCertificado::CriarTeste("OUTRA", "UTF8:12345678000195").chave, 1, ""));
    enviar("Assinatura do QR Code certa", ClassAssinatura::IncluirQrCode(offline, qrCerto), "100");

    std::cout << "\n";
    // Os pagamentos, de uma venda de R$ 100,00. O Paraná aplica o 866; São Paulo, não.
    const std::string dinheiro = "<detPag><tPag>01</tPag><vPag>100.00</vPag></detPag>";
    const auto detPag = [](const std::string &forma, const std::string &valor) {
        return "<detPag><tPag>" + forma + "</tPag><vPag>" + valor + "</vPag></detPag>";
    };
    const auto pagar = [&](const std::string &nome, bool nfce, const std::string &uf, const std::string &pagamentos,
                           const std::string &codigo, const std::string &vNFTot = "") {
        const std::string nova = nfce ? ClassNotaTeste::CriarNfce(0, 0, 1, uf).xml
                                      : ClassNotaTeste::Criar(0, 0, ClassCertificado::CNPJ, 1, uf).xml;
        std::string paga = Trocar(nova, dinheiro, pagamentos);
        if (!vNFTot.empty())
            paga = Trocar(paga, "</total>", "<vNFTot>" + vNFTot + "</vNFTot></total>");
        cliente.Usar(nfce ? "nfce" : "");
        enviar(std::string(nfce ? "NFC-e: " : "NF-e: ") + nome, nfce ? cliente.AssinarNfce(paga, 3) : cliente.Assinar(paga), codigo);
    };
    const std::string duas = detPag("01", "33.33") + detPag("17", "66.67");
    pagar("pagamento exato, em duas formas", true, "41", duas, "100");
    pagar("falta um centavo", true, "41", detPag("01", "33.33") + detPag("17", "66.66"), "865");
    pagar("falta um centavo", false, "41", detPag("01", "99.99"), "100");
    pagar("sem pagamento (90)", true, "41", detPag("90", "0.00"), "100");
    pagar("pagamento posterior (91)", true, "41", detPag("91", "0.00"), "100");
    for (const bool nfce : {true, false})
    {
        pagar("troco certo", nfce, "41", detPag("01", "150.10") + "<vTroco>50.10</vTroco>", "100");
        pagar("falta o troco", nfce, "41", detPag("01", "150.00"), "866");
        pagar("falta o troco, em São Paulo", nfce, "35", detPag("01", "150.00"), "100");
        pagar("troco errado", nfce, "41", detPag("01", "150.00") + "<vTroco>49.99</vTroco>", "869");
        pagar("troco errado, em São Paulo", nfce, "35", detPag("01", "150.00") + "<vTroco>49.99</vTroco>", "869");
        pagar("troco sem pagar a mais", nfce, "41", detPag("01", "100.00") + "<vTroco>1.00</vTroco>", "869");
        pagar("pagamento igual ao vNFTot", nfce, "41", detPag("01", "110.00"), "100", "110.00");
        pagar("troco pelo vNF, com vNFTot", nfce, "41", detPag("01", "110.00") + "<vTroco>10.00</vTroco>", "869", "110.00");
    }
    pagar("pagamento igual ao vNF, com vNFTot maior", true, "41", detPag("01", "100.00"), "865", "110.00");

    std::cout << "\n";
    cliente.Usar("");
    const auto simplificada = [&] {
        return cliente.Assinar(Trocar(ClassNotaTeste::Criar(0, 0, ClassCertificado::CNPJ, 9).xml, "<tpImp>1", "<tpImp>6"));
    };
    enviar("NF-e off-line com tpImp 6, sem QR Code", simplificada(), "100");
    for (const int versao : {2, 3})
    {
        const std::string qr = ", QR Code " + std::to_string(versao);
        const std::string nfe = simplificada();
        const std::string certo = cliente.QrCode(nfe, versao);
        enviar("NF-e off-line" + qr + " com outro valor",
               ClassAssinatura::IncluirQrCode(nfe, Trocar(certo, "|100.00|", "|100.01|")), "397");
        enviar("NF-e off-line" + qr + (versao == 2 ? " com outro CSC" : " com outra assinatura"),
               ClassAssinatura::IncluirQrCode(nfe, versao == 2 ? cliente.QrCode(nfe, 2, 1, "OUTRO")
                                                               : certo.substr(0, certo.rfind('|') + 1) + "AAAA"),
               versao == 2 ? "464" : "583");
        enviar("NF-e off-line" + qr, ClassAssinatura::IncluirQrCode(nfe, certo), "100");
    }
    cliente.Usar("nfce");

    std::cout << "\n";
    const ClassNotaTeste nota = ClassNotaTeste::CriarNfce();
    const std::string assinada = cliente.AssinarNfce(nota.xml, 3);
    const std::string protocolo = enviar("NFC-e", assinada, "100");
    cliente.SalvarProc(assinada, cliente.Consultar(nota.chave));
    conferir("Consulta da NFC-e", Valor(cliente.Consultar(nota.chave), "cStat"), "100");
    enviar("A mesma NFC-e", assinada, "204");
    const int numero = std::stoi(Valor(nota.xml, "infNFe/ide/nNF"));
    enviar("Mesmo número, com a mesma forma de emissão", cliente.AssinarNfce(ClassNotaTeste::CriarNfce(numero).xml, 3), "539");
    const ClassNotaTeste substituta = ClassNotaTeste::CriarNfce(numero, 0, 9);
    const std::string protocoloSubstituta =
        enviar("Mesmo número, em contingência", cliente.AssinarNfce(substituta.xml, 2), "100");

    const auto evento = [&](const std::string &nome, const ClassEventoTeste &teste, const std::string &codigo) {
        const std::string retorno = cliente.EnviarEventos(Cliente::PedidoEventos({cliente.Assinar(teste.Xml())}));
        conferir(nome, Valor(retorno, "retEvento/infEvento/cStat"), codigo);
    };
    const ClassEventoTeste substituir = ClassEventoTeste::Substituir(nota.chave, protocolo, substituta.chave);
    evento("Carta de correção em NFC-e", ClassEventoTeste::Corrigir(nota.chave, "O NOME DA RUA CERTO E OUTRO"), "784");
    evento("Substituta que não existe",
           ClassEventoTeste::Substituir(nota.chave, protocolo, ClassNotaTeste::CriarNfce().chave), "494");
    evento("Substituição com o protocolo de outra nota",
           ClassEventoTeste::Substituir(nota.chave, protocoloSubstituta, substituta.chave), "222");
    ClassEventoTeste semChave = substituir;
    semChave.detalhe = Trocar(semChave.detalhe, "<chNFeRef>" + substituta.chave + "</chNFeRef>", "");
    evento("Substituição sem a chave da substituta", semChave, "493");
    cliente.Usar("");
    const ClassNotaTeste nfe = ClassNotaTeste::Criar();
    const std::string protocoloNfe = Autorizada(cliente, nfe);
    evento("Substituição de uma NF-e", ClassEventoTeste::Substituir(nfe.chave, protocoloNfe, substituta.chave), "491");
    evento("Cancelar NFC-e no endereço da NF-e", ClassEventoTeste::Cancelar(nota.chave, protocolo), "450");
    conferir("Consultar NFC-e no endereço da NF-e", Valor(cliente.Consultar(nota.chave), "cStat"), "450");
    cliente.Usar("an");
    conferir("Consultar NFC-e na SVC-AN", Valor(cliente.Consultar(nota.chave), "cStat"), "783");
    cliente.Usar("nfce");
    conferir("Consultar NF-e no endereço da NFC-e", Valor(cliente.Consultar(nfe.chave), "cStat"), "775");
    evento("Cancelar NF-e no endereço da NFC-e", ClassEventoTeste::Cancelar(nfe.chave, protocoloNfe), "775");

    evento("Cancelamento por substituição", substituir, "135");
    evento("A mesma substituição", substituir, "573");
    evento("Cancelar a NFC-e já substituída", ClassEventoTeste::Cancelar(nota.chave, protocolo), "580");
    const std::string consulta = cliente.Consultar(nota.chave);
    conferir("Consulta da NFC-e substituída", Valor(consulta, "cStat"), "101");
    conferir("Evento na consulta", std::to_string(ContarEventos(consulta, "110112")), "1");
    evento("Cancelamento da NFC-e", ClassEventoTeste::Cancelar(substituta.chave, protocoloSubstituta), "135");
    const ClassNotaTeste outra = ClassNotaTeste::CriarNfce();
    const std::string protocoloOutra = enviar("Outra NFC-e", cliente.AssinarNfce(outra.xml, 2), "100");
    evento("Substituta cancelada", ClassEventoTeste::Substituir(outra.chave, protocoloOutra, substituta.chave), "580");

    std::cout << "\n";
    const auto inutilizar = [&](const std::string &nome, const ClassInutilizacaoTeste &teste, const std::string &codigo) {
        conferir(nome, Valor(cliente.Inutilizar(cliente.Assinar(teste.Xml())), "infInut/cStat"), codigo);
    };
    const int usado = std::stoi(Valor(outra.xml, "infNFe/ide/nNF"));
    ClassInutilizacaoTeste faixa(1, usado, usado);
    inutilizar("NF-e na inutilização da NFC-e", faixa, "775");
    faixa.modelo = "65";
    inutilizar("Número já usado em NFC-e", faixa, "241");
    faixa.inicio = faixa.fim = usado == 999999999 ? usado - 1 : usado + 1;
    inutilizar("Inutilização da NFC-e", faixa, "102");
    inutilizar("A mesma faixa da NFC-e", faixa, "563");
    enviar("NFC-e com número inutilizado", cliente.AssinarNfce(ClassNotaTeste::CriarNfce(faixa.inicio).xml, 3), "206");
    cliente.Usar("");
    inutilizar("NFC-e na inutilização da NF-e", faixa, "450");
    faixa.modelo = "55";
    inutilizar("O mesmo número, na NF-e", faixa, "102");
}

int Testar(Cliente &cliente)
{
    int falhas = 0;
    const Conferir conferir = [&falhas](const std::string &nome, const std::string &valor, const std::string &esperado) {
        const bool certo = valor == esperado;
        falhas += certo ? 0 : 1;
        std::cout << (certo ? "  certo   " : "  ERRADO  ") << nome << ": " << valor
                  << (certo ? "" : " (esperado: " + esperado + ")") << std::endl;
    };

    conferir("Status do serviço", Valor(cliente.Status(), "cStat"), "107");
    conferir("Status pedindo produção",
             Valor(cliente.Status(Trocar(Cliente::PedidoStatus(), "<tpAmb>2", "<tpAmb>1")), "cStat"), "252");

    const ClassNotaTeste nota = ClassNotaTeste::Criar();
    const std::string assinada = cliente.Assinar(nota.xml);
    conferir("Consulta antes de enviar", Valor(cliente.Consultar(nota.chave), "cStat"), "217");
    const std::string retorno = cliente.Autorizar({assinada}, true);
    conferir("Lote com uma nota", Valor(retorno, "cStat"), "104");
    conferir("Autorização", Valor(retorno, "protNFe/infProt/cStat"), "100");
    conferir("digVal igual ao da assinatura", Valor(retorno, "protNFe/infProt/digVal"),
             Valor(assinada, "Signature/SignedInfo/Reference/DigestValue"));
    cliente.SalvarProc(assinada, retorno);

    const std::string consulta = cliente.Consultar(nota.chave);
    conferir("Consulta depois de enviar", Valor(consulta, "cStat"), "100");
    conferir("Mesmo protocolo na consulta", Valor(consulta, "protNFe/infProt/nProt"), Valor(retorno, "protNFe/infProt/nProt"));
    conferir("Mesma nota de novo", Valor(cliente.Autorizar({assinada}, true), "protNFe/infProt/cStat"), "204");
    conferir("Uma nota sem resposta síncrona", Valor(cliente.Autorizar({assinada}, false), "cStat"), "452");

    const ClassNotaTeste outra = ClassNotaTeste::Criar();
    const ClassNotaTeste terceira = ClassNotaTeste::Criar();
    const std::string lote = cliente.Autorizar({cliente.Assinar(outra.xml), cliente.Assinar(terceira.xml)}, false);
    conferir("Lote com duas notas", Valor(lote, "cStat"), "103");
    const std::string recibo = cliente.Recibo(Valor(lote, "infRec/nRec"));
    conferir("Consulta do recibo", Valor(recibo, "cStat"), "104");
    const ClassXml xmlRecibo(recibo);
    const auto protocolos = ClassXml::Filhos(xmlRecibo.Raiz(), "protNFe");
    conferir("Notas no recibo", std::to_string(protocolos.size()), "2");
    for (const xmlNodePtr protocolo : protocolos)
        conferir("Autorização no recibo", ClassXml::Valor(protocolo, "infProt/cStat"), "100");
    conferir("Recibo que não existe", Valor(cliente.Recibo("351999999999999"), "cStat"), "106");

    std::cout << "\n";
    TestarRejeicoes(cliente, conferir);
    std::cout << "\n";
    TestarEventos(cliente, conferir);
    std::cout << "\n";
    TestarInutilizacao(cliente, conferir);
    std::cout << "\n";
    TestarContingencia(cliente, conferir);
    std::cout << "\n";
    TestarNfce(cliente, conferir);

    std::cout << (falhas == 0 ? "\nTudo certo.\n" : "\nTestes com erro: " + std::to_string(falhas) + "\n");
    return falhas == 0 ? 0 : 1;
}

int Executar(const std::vector<std::string> &argumentos)
{
    int porta = 8443;
    std::filesystem::path pasta = "dados";
    std::filesystem::path salvar;
    std::string svc;
    bool nfce = false;
    bool offline = false;
    int versaoQrCode = 0;
    std::vector<std::string> comandos;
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
            std::cout << AJUDA;
            return 0;
        }
        if (opcao == "--porta")
            porta = Util::Inteiro(valor(), 1, 65535, "--porta");
        else if (opcao == "--pasta")
            pasta = Util::Caminho(valor());
        else if (opcao == "--salvar")
            salvar = Util::Caminho(valor());
        else if (opcao == "--svc")
        {
            svc = valor();
            if (svc != "an" && svc != "rs")
                throw MockException("Valor inválido em --svc: " + svc + ". Use --ajuda.");
        }
        else if (opcao == "--nfce")
            nfce = true;
        else if (opcao == "--offline")
            offline = true;
        else if (opcao == "--qrcode")
            versaoQrCode = Util::Inteiro(valor(), 2, 3, opcao);
        else if (opcao.compare(0, 2, "--") == 0)
            throw MockException("Opção desconhecida: " + opcao + ". Use --ajuda.");
        else
            comandos.push_back(opcao);
    }

    const std::string comando = comandos.empty() ? "teste" : comandos[0];
    static const std::map<std::string, size_t> valores = {{"consultar", 1}, {"recibo", 1}, {"cancelar", 1},
                                                          {"corrigir", 2},  {"inutilizar", 3}, {"substituir", 2}};
    const auto esperados = valores.find(comando);
    if (!comandos.empty() && comandos.size() - 1 != (esperados == valores.end() ? 0 : esperados->second))
        throw MockException("Quantidade errada de valores em " + comando + ". Use --ajuda.");
    if ((comando == "consultar" || comando == "cancelar" || comando == "corrigir" || comando == "substituir") &&
        (!Util::FormatoChave(comandos[1]) || (comando == "substituir" && !Util::FormatoChave(comandos[2]))))
        throw MockException("A chave de acesso precisa ter 44 caracteres, sem espaços.");
    nfce = nfce || comando == "substituir"; // só existe na NFC-e
    if (nfce && !svc.empty())
        throw MockException("A NFC-e não usa a SVC: escolha --nfce ou --svc.");
    if (!nfce && (offline || versaoQrCode != 0))
        throw MockException("--offline e --qrcode são só da NFC-e: use também --nfce.");
    Cliente cliente(porta, pasta, salvar);
    if (comando == "teste")
        return Testar(cliente);
    cliente.Usar(nfce ? "nfce" : svc);
    const std::string cnpj = ClassCertificado::CNPJ;
    // A nota do modelo escolhido, já assinada.
    const auto assinar = [&](const std::string &xml) {
        return nfce ? cliente.AssinarNfce(xml, versaoQrCode == 0 ? 3 : versaoQrCode) : cliente.Assinar(xml);
    };
    const int tpEmis = svc == "an" ? 6 : svc == "rs" ? 7 : 1;
    const std::string uf = svc == "rs" ? "41" : "35";
    const auto criar = [&] {
        return nfce ? ClassNotaTeste::CriarNfce(0, 0, offline ? 9 : 1) : ClassNotaTeste::Criar(0, 0, cnpj, tpEmis, uf);
    };
    if (comando == "status")
        Mostrar(cliente.Status(Trocar(Cliente::PedidoStatus(), "<cUF>35", "<cUF>" + uf)));
    else if (comando == "autorizar")
    {
        const ClassNotaTeste nova = criar();
        const std::string nota = assinar(nova.xml);
        // Antes de enviar: sem resposta, é com a chave que se consulta se a nota foi autorizada.
        std::cout << "Enviando a nota " << nova.chave << std::endl;
        const std::string retorno = cliente.Autorizar({nota}, true);
        cliente.SalvarProc(nota, retorno);
        Mostrar(retorno);
    }
    else if (comando == "lote")
    {
        const std::string retorno = cliente.Autorizar({assinar(criar().xml), assinar(criar().xml)}, false);
        Mostrar(retorno);
        std::cout << "Recibo: " << Valor(retorno, "infRec/nRec") << "\n";
    }
    else if (comando == "recibo")
        Mostrar(cliente.Recibo(comandos[1]));
    else if (comando == "consultar")
        Mostrar(cliente.Consultar(comandos[1]));
    else if (comando == "cancelar" || comando == "corrigir" || comando == "substituir")
    {
        // O protocolo da nota e quantas cartas de correção ela já tem.
        const std::string consulta = cliente.Consultar(comandos[1]);
        const std::string protocolo = Valor(consulta, "protNFe/infProt/nProt");
        if (protocolo.empty())
        {
            Mostrar(consulta);
            return 1;
        }
        const ClassEventoTeste evento =
            comando == "cancelar"
                ? ClassEventoTeste::Cancelar(comandos[1], protocolo)
            : comando == "substituir"
                ? ClassEventoTeste::Substituir(comandos[1], protocolo, comandos[2])
                : ClassEventoTeste::Corrigir(comandos[1], comandos[2], ContarEventos(consulta, "110110") + 1);
        Mostrar(cliente.EnviarEventos(Cliente::PedidoEventos({cliente.Assinar(evento.Xml())})));
    }
    else if (comando == "inutilizar")
    {
        ClassInutilizacaoTeste faixa(Util::Inteiro(comandos[1], 0, 999, "SERIE"),
                                     Util::Inteiro(comandos[2], 1, 999999999, "INICIO"),
                                     Util::Inteiro(comandos[3], 1, 999999999, "FIM"));
        faixa.uf = uf;
        faixa.modelo = nfce ? "65" : "55";
        Mostrar(cliente.Inutilizar(cliente.Assinar(faixa.Xml())));
    }
    else
        throw MockException("Comando inválido. Use --ajuda.");
    return 0;
}
}

int main(int argc, char **argv)
{
    Util::PrepararTerminal();
    try
    {
        return Executar(std::vector<std::string>(argv + 1, argv + argc));
    }
    catch (const std::exception &e)
    {
        std::cerr << "Erro: " << e.what() << std::endl;
        return 1;
    }
}
