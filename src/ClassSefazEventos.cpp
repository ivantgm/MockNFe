// Os serviços de eventos (cancelamento, carta de correção e manifestação do destinatário) e de inutilização da ClassSefaz.
#include "ClassConferencia.h"
#include "ClassException.h"
#include "ClassResposta.h"
#include "ClassSefaz.h"
#include "Util.h"

#include <cstdio>

using namespace ClassResposta;

namespace
{
const char *const CANCELAMENTO = "110111";
const char *const SUBSTITUICAO = "110112"; // cancelamento da NFC-e que foi emitida de novo, em contingência
const char *const CARTA_CORRECAO = "110110";
const char *const ORGAO_NACIONAL = "91";   // o cOrgao da manifestação
const int MAXIMO_CARTAS = 20;
const int MAXIMO_MANIFESTACOES = 2; // de cada tipo, menos a ciência, que é uma só
const int MAXIMO_INUTILIZAR = 10000;
const int FOLGA = 5 * 60; // em segundos, para o relógio de quem envia

std::string NomeEvento(const std::string &tipo)
{
    if (tipo == CANCELAMENTO)
        return "Cancelamento";
    if (tipo == SUBSTITUICAO)
        return "Cancelamento por substituicao"; // como no esquema, sem acentos
    if (tipo == ClassDistribuicao::CONFIRMACAO)
        return "Confirmacao da Operacao";
    if (tipo == ClassDistribuicao::CIENCIA)
        return "Ciencia da Operacao";
    if (tipo == ClassDistribuicao::DESCONHECIMENTO)
        return "Desconhecimento da Operacao";
    if (tipo == ClassDistribuicao::NAO_REALIZADA)
        return "Operacao nao Realizada";
    return tipo == CARTA_CORRECAO ? "Carta de Correção" : "";
}

std::string Completar(const std::string &numero, size_t tamanho)
{
    return numero.size() < tamanho ? std::string(tamanho - numero.size(), '0') + numero : numero;
}
}

ClassSefaz::EventoProcessado ClassSefaz::ProcessarEvento(const std::string &xmlEvento, Autorizador autorizador)
{
    const std::string agora = Util::DataHora();
    // O lote já passou pelo esquema: os campos obrigatórios existem, com o formato certo.
    const ClassXml xml(xmlEvento);
    const auto valor = [&xml](const std::string &campo) { return ClassXml::Valor(xml.Raiz(), "infEvento/" + campo); };
    const std::string chave = valor("chNFe");
    const std::string modelo = chave.substr(20, 2);
    const std::string tipo = valor("tpEvento");
    const std::string nome = NomeEvento(tipo);
    const int sequencia = std::stoi(valor("nSeqEvento"));
    const std::string descricao = nome.empty() ? "Evento " + tipo : nome;
    const bool nacional = autorizador == Autorizador::An;
    const std::string orgao = nacional ? ORGAO_NACIONAL : chave.substr(0, 2);

    const auto responder = [&](int codigo, const std::string &motivo, const std::string &protocolo) {
        return "<retEvento versao=\"1.00\"><infEvento>" + Tag("tpAmb", HOMOLOGACAO) + Tag("verAplic", VERSAO_APLICATIVO) +
               Tag("cOrgao", orgao) + Tag("cStat", std::to_string(codigo)) + Tag("xMotivo", Util::Motivo(motivo)) +
               Tag("chNFe", chave) + Tag("tpEvento", tipo) + (nome.empty() ? "" : Tag("xEvento", nome)) +
               Tag("nSeqEvento", std::to_string(sequencia)) + Tag("dhRegEvento", agora) +
               (protocolo.empty() ? "" : Tag("nProt", protocolo)) + "</infEvento></retEvento>";
    };
    try
    {
        SimularRejeicao();
        ConferirAmbiente(valor("tpAmb"));
        if (nome.empty())
            throw RejeicaoException(491, "Rejeição: O tpEvento informado inválido", 
                                    "o MockNFe só aceita 110110, 110111, 110112, 210200, 210210, 210220 e 210240");
        if (ClassDistribuicao::Manifestacao(tipo) != nacional)
            throw RejeicaoException(491, "Rejeição: O tpEvento informado inválido",
                                    nacional ? "o Ambiente Nacional só recebe a manifestação do destinatário"
                                             : "a manifestação do destinatário tem outro endereço, com /an");
        ConferirModelo(modelo, autorizador);
        if (tipo == CARTA_CORRECAO && modelo == "65")
            throw RejeicaoException(784, "Rejeição: NFC-e não permite o evento de Carta de Correção");
        if (tipo == SUBSTITUICAO && modelo != "65")
            throw RejeicaoException(491, "Rejeição: O tpEvento informado inválido", "o 110112 é só para a NFC-e");
        if (valor("cOrgao") != orgao)
            throw RejeicaoException(455, "Rejeição: Órgão Autor do evento diferente da UF da Chave de Acesso",
                                    nacional ? "na manifestação, é o 91" : "");
        if (valor("verEvento") != VERSAO_EVENTO)
            throw RejeicaoException(492, "Rejeição: O verEvento informado inválido");
        if (tipo == ClassDistribuicao::NAO_REALIZADA && valor("detEvento/xJust").empty())
            throw RejeicaoException(595, "Rejeição: Obrigatória a informação da justificativa do evento.");
        ConferirEsquema(ClassXml(xml.Canonico(ClassXml::Procurar(xml.Raiz(), "infEvento/detEvento"))), 493,
                        "Rejeição: Evento não atende o Schema XML específico", "e" + tipo);
        ClassConferencia::Assinatura(xml, "infEvento", valor("CNPJ"), m_simulacao.Ler().conferirCnpj);

        if (ClassXml::Atributo(ClassXml::Filho(xml.Raiz(), "infEvento"), "Id") !=
            "ID" + tipo + chave + Completar(std::to_string(sequencia), 2))
            throw RejeicaoException(572, "Rejeição: Erro Atributo ID do evento não corresponde a concatenação dos campos "
                                         "(\"ID\" + tpEvento + chNFe + nSeqEvento)");
        const int maximo = tipo == CARTA_CORRECAO                          ? MAXIMO_CARTAS
                           : nacional && tipo != ClassDistribuicao::CIENCIA ? MAXIMO_MANIFESTACOES
                                                                            : 1;
        if (sequencia < 1 || sequencia > maximo)
            throw RejeicaoException(594, "Rejeição: O número de sequencia do evento informado é maior que o permitido");

        const auto nota = m_banco.Procurar(chave);
        if (!nota)
            throw RejeicaoException(494, "Rejeição: Chave de Acesso inexistente");
        const ClassXml xmlNota(nota->xml);
        const auto daNota = [&xmlNota](const std::string &campo) {
            return ClassXml::Valor(xmlNota.Raiz(), "infNFe/" + campo);
        };
        if (nacional && valor("CNPJ") + valor("CPF") != daNota("dest/CNPJ") + daNota("dest/CPF"))
            throw RejeicaoException(575, "Rejeição: O autor do evento diverge do destinatário da NF-e",
                                    "o da nota é " + daNota("dest/CNPJ") + daNota("dest/CPF"));
        if (!nacional && valor("CNPJ") + valor("CPF") != daNota("emit/CNPJ") + daNota("emit/CPF"))
            throw RejeicaoException(574, "Rejeição: O autor do evento diverge do emissor da NF-e");
        const long long data = Util::Instante(valor("dhEvento"));
        if (data < Util::Instante(daNota("ide/dhEmi")))
            throw RejeicaoException(577, "Rejeição: A data do evento não pode ser menor que a data de emissão da NF-e");
        if (data > Util::Instante(agora) + FOLGA)
            throw RejeicaoException(578, "Rejeição: A data do evento não pode ser maior que a data do processamento");
        if (m_banco.TemEvento(chave, tipo, sequencia))
            throw RejeicaoException(573, "Rejeição: Duplicidade de Evento");
        if (nacional)
            ConferirManifestacao(tipo, *nota);
        else if (Cancelada(chave))
            throw RejeicaoException(580, "Rejeição: O evento exige uma NF-e autorizada", "a nota está cancelada");
        if (tipo == CANCELAMENTO && m_banco.UltimaManifestacao(chave) == ClassDistribuicao::CONFIRMACAO)
            throw RejeicaoException(221, "Rejeição: Confirmado o recebimento da NF-e pelo destinatário");
        if (tipo == CANCELAMENTO || tipo == SUBSTITUICAO)
        {
            if (valor("detEvento/nProt") != nota->protocolo)
                throw RejeicaoException(222, "Rejeição: Protocolo de Autorização de Uso difere do cadastrado",
                                        "o da nota é " + nota->protocolo);
            const int prazo = tipo == SUBSTITUICAO ? ClassSimulacao::PRAZO_SUBSTITUICAO
                              : modelo == "65"     ? ClassSimulacao::PRAZO_NFCE
                                                   : ClassSimulacao::PRAZO_NFE;
            if (Util::Instante(agora) - Util::Instante(nota->dataHora) > m_simulacao.Ler().prazoCancelamento.value_or(prazo))
                throw RejeicaoException(501, "Rejeição: Prazo de cancelamento superior ao previsto na Legislação",
                                        "autorizada em " + nota->dataHora);
        }
        if (tipo == SUBSTITUICAO)
        {
            const std::string substituta = valor("detEvento/chNFeRef");
            if (substituta == chave || substituta.substr(20, 2) != "65" || !m_banco.Procurar(substituta))
                throw RejeicaoException(494, "Rejeição: Chave de Acesso inexistente", "a NFC-e substituta, " + substituta);
            if (Cancelada(substituta))
                throw RejeicaoException(580, "Rejeição: O evento exige uma NF-e autorizada",
                                        "a NFC-e substituta está cancelada, " + substituta);
        }

        const std::string motivo = "Evento registrado e vinculado a NF-e";
        const std::string protocolo = NovoProtocolo(nacional ? '8' : nota->protocolo[0], orgao);
        const std::string retorno = responder(135, motivo, protocolo);
        const Evento evento{chave, tipo, sequencia, xmlEvento, retorno};
        m_banco.IncluirEvento(evento);
        m_distribuicao.Registrado(*nota, evento);
        return {chave, retorno, descricao + ": " + Resumo(135, motivo)};
    }
    catch (const RejeicaoException &e)
    {
        return {chave, responder(e.Codigo(), e.Mensagem(), ""), descricao + ": " + Resumo(e)};
    }
}

void ClassSefaz::ConferirManifestacao(const std::string &tipo, const Nota &nota)
{
    const bool ciencia = tipo == ClassDistribuicao::CIENCIA;
    const std::string ultima = m_banco.UltimaManifestacao(nota.chave);
    if (ciencia && !ultima.empty() && ultima != ClassDistribuicao::CIENCIA)
        throw RejeicaoException(655, "Rejeição: Evento de Ciência da Emissão informado após a manifestação final do destinatário");
    if (ciencia && Cancelada(nota.chave))
        throw RejeicaoException(650, "Rejeição: Evento de \"Ciência da Emissão\" para NF-e Cancelada ou Denegada");
    if (tipo == ClassDistribuicao::DESCONHECIMENTO && Cancelada(nota.chave))
        throw RejeicaoException(651, "Rejeição: Evento de \"Desconhecimento da Operação\" para NF-e Cancelada ou Denegada");
    const ClassSimulacao::Opcoes opcoes = m_simulacao.Ler();
    const std::optional<int> simulado = ciencia ? opcoes.prazoCiencia : opcoes.prazoManifestacao;
    const int prazo = simulado.value_or(ciencia ? ClassSimulacao::PRAZO_CIENCIA : ClassSimulacao::PRAZO_MANIFESTACAO);
    if (Util::Instante(Util::DataHora()) - Util::Instante(nota.dataHora) > prazo)
        throw RejeicaoException(596, "Rejeição: Evento apresentado fora do prazo: " +
                                         (simulado ? std::to_string(prazo) + " segundos" : std::to_string(prazo / 86400) + " dias"),
                                "autorizada em " + nota.dataHora);
}

Resposta ClassSefaz::RegistrarEvento(const std::string &pedido, Autorizador autorizador)
{
    std::string uf = autorizador == Autorizador::An ? ORGAO_NACIONAL : UF_PADRAO;
    std::string lote = "0";
    int codigo = 128;
    std::string motivo = "Lote de Evento Processado";
    std::string resumo = Resumo(codigo, motivo);
    std::string resultado = resumo;
    std::string retornos;
    std::string chaves;
    try
    {
        const ClassXml xml = LerPedido(pedido, "envEvento", VERSAO_EVENTO);
        const std::vector<xmlNodePtr> nos = ClassXml::Filhos(xml.Raiz(), "evento");
        const std::string idLote = ClassXml::Valor(xml.Raiz(), "idLote");
        if (!idLote.empty() && idLote.size() <= 15 && idLote.find_first_not_of("0123456789") == std::string::npos)
            lote = idLote;
        const std::string ufChave = nos.empty() ? "" : ClassXml::Valor(nos[0], "infEvento/chNFe").substr(0, 2);
        if (autorizador != Autorizador::An && UfValida(ufChave))
            uf = ufChave;
        ConferirServico(autorizador);
        for (const xmlNodePtr no : nos)
            ConferirUf(ClassXml::Valor(no, "infEvento/chNFe").substr(0, 2), autorizador);
        ConferirEsquema(xml, 215, FALHA_ESQUEMA);
        const std::vector<std::string> eventos = ClassXml::Trechos(pedido, "evento");
        if (eventos.size() != nos.size()) // só com um evento dentro de um comentário
            throw RejeicaoException(215, FALHA_ESQUEMA, "o lote tem um comentário com um evento");

        std::lock_guard<std::mutex> trava(m_mutex);
        ClassBanco::Transacao transacao(m_banco);
        std::string resultados;
        for (const std::string &evento : eventos)
        {
            const EventoProcessado processado = ProcessarEvento(ComNamespace(evento, "evento"), autorizador);
            retornos += processado.retEvento;
            resumo += "\n    " + processado.resultado + " " + processado.chave;
            resultados += (resultados.empty() ? ". " : "; ") + processado.resultado;
            if (chaves.find(processado.chave) == std::string::npos)
                chaves += (chaves.empty() ? "" : ", ") + processado.chave;
        }
        transacao.Confirmar();
        resultado += resultados;
    }
    catch (const RejeicaoException &e)
    {
        codigo = e.Codigo();
        motivo = e.Mensagem();
        resumo = resultado = Resumo(e);
    }
    return {Abrir("retEnvEvento", VERSAO_EVENTO) + Tag("idLote", lote) + Tag("tpAmb", HOMOLOGACAO) +
                Tag("verAplic", VERSAO_APLICATIVO) + Tag("cOrgao", uf) + Tag("cStat", std::to_string(codigo)) +
                Tag("xMotivo", Util::Motivo(motivo)) + retornos + "</retEnvEvento>",
            resumo, resultado, chaves};
}

Resposta ClassSefaz::Inutilizar(const std::string &pedido, Autorizador autorizador)
{
    std::string uf = UF_PADRAO;
    int codigo = 102;
    std::string motivo = "Inutilização de número homologado";
    std::string resumo = Resumo(codigo, motivo);
    std::string campos;
    std::string faixa;
    const std::string agora = Util::DataHora();
    std::string protocolo;
    try
    {
        const ClassXml xml = LerPedido(pedido, "inutNFe");
        const auto valor = [&xml](const std::string &campo) { return ClassXml::Valor(xml.Raiz(), "infInut/" + campo); };
        if (UfValida(valor("cUF")))
            uf = valor("cUF");
        ConferirServico(autorizador);
        ConferirAmbiente(valor("tpAmb"));
        ConferirUf(valor("cUF"), autorizador);
        ConferirEsquema(xml, 215, FALHA_ESQUEMA);
        for (const std::string campo : {"ano", "CNPJ", "mod", "serie", "nNFIni", "nNFFin"})
            campos += Tag(campo, valor(campo));
        faixa = ". Série " + valor("serie") + ", de " + valor("nNFIni") + " a " + valor("nNFFin");
        SimularRejeicao();

        ClassConferencia::Assinatura(xml, "infInut", valor("CNPJ"), m_simulacao.Ler().conferirCnpj);
        const std::string serie = valor("cUF") + valor("CNPJ") + valor("mod") + Completar(valor("serie"), 3);
        const std::string inicio = Completar(valor("nNFIni"), 9);
        const std::string fim = Completar(valor("nNFFin"), 9);
        if (ClassXml::Atributo(ClassXml::Filho(xml.Raiz(), "infInut"), "Id") !=
            "ID" + uf + valor("ano") + serie.substr(2) + inicio + fim)
            throw RejeicaoException(215, FALHA_ESQUEMA,
                                    "o Id do infInut não é a junção de cUF, ano, CNPJ, mod, serie, nNFIni e nNFFin");
        ConferirModelo(valor("mod"), autorizador);
        if (inicio > fim)
            throw RejeicaoException(224, "Rejeição: A faixa inicial é maior que a faixa final");
        if (std::stoi(fim) - std::stoi(inicio) >= MAXIMO_INUTILIZAR)
            throw RejeicaoException(201, "Rejeição: Número máximo de numeração a inutilizar ultrapassou o limite",
                                    "são no máximo " + std::to_string(MAXIMO_INUTILIZAR) + " por pedido");
        if (valor("ano") > Util::Ano2())
            throw RejeicaoException(453, "Rejeição: Ano de inutilização não pode ser superior ao Ano atual");
        if (valor("ano") < "06")
            throw RejeicaoException(454, "Rejeição: Ano de inutilização não pode ser inferior a 2006");

        std::lock_guard<std::mutex> trava(m_mutex);
        ClassBanco::Transacao transacao(m_banco);
        if (m_banco.TemInutilizacao(serie, inicio, fim))
            throw RejeicaoException(563, "Rejeição: Já existe pedido de Inutilização com a mesma faixa de inutilização");
        if (m_banco.TemInutilizado(serie, inicio, fim))
            throw RejeicaoException(256, "Rejeição: Uma NF-e da faixa já está inutilizada na Base de dados da SEFAZ");
        if (const auto nota = m_banco.ProcurarFaixa(serie, inicio, fim))
            throw RejeicaoException(241, "Rejeição: Um número da faixa já foi utilizado", "na nota " + nota->chave);
        protocolo = NovoProtocolo(autorizador == Autorizador::SvcAn ? '2' : '1', uf);
        m_banco.IncluirInutilizacao({serie, inicio, fim, protocolo, agora, pedido});
        transacao.Confirmar();
    }
    catch (const RejeicaoException &e)
    {
        codigo = e.Codigo();
        motivo = e.Mensagem();
        resumo = Resumo(e);
    }
    return {Abrir("retInutNFe") + "<infInut>" + Inicio(codigo, motivo) + Tag("cUF", uf) + campos + Tag("dhRecbto", agora) +
                (protocolo.empty() ? "" : Tag("nProt", protocolo)) + "</infInut></retInutNFe>",
            resumo + faixa, resumo + faixa, ""};
}
