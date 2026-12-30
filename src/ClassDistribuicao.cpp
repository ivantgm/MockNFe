#include "ClassDistribuicao.h"

#include "ClassResposta.h"

using namespace ClassResposta;

namespace
{
const char *const ANTERIORES = "distribuicao_anteriores"; // na tabela sequencia, se as notas antigas já entraram

std::string Numero(xmlNodePtr pai, const std::string &caminho)
{
    return ClassXml::Valor(pai, caminho + "/CNPJ") + ClassXml::Valor(pai, caminho + "/CPF");
}

std::string TagDocumento(const std::string &documento)
{
    return Tag(documento.size() == 11 ? "CPF" : "CNPJ", documento);
}

std::string ProcNFe(const Nota &nota)
{
    // A nota vai como foi recebida, senão a assinatura deixaria de valer.
    return Abrir("nfeProc") + nota.xml + ProtNFe(nota) + "</nfeProc>";
}

std::string ProcEvento(const Evento &evento)
{
    return Abrir("procEventoNFe", VERSAO_EVENTO) + evento.xml + evento.retorno + "</procEventoNFe>";
}

std::string ResNFe(const Nota &nota, const ClassXml &xml)
{
    const auto valor = [&xml](const std::string &campo) { return ClassXml::Valor(xml.Raiz(), "infNFe/" + campo); };
    const std::string ie = valor("emit/IE");
    const std::string autorizada = "1"; // o cancelamento vem em outro documento
    return Abrir("resNFe", VERSAO_DISTRIBUICAO) + Tag("chNFe", nota.chave) + TagDocumento(valor("emit/CNPJ") + valor("emit/CPF")) +
           Tag("xNome", valor("emit/xNome")) + Tag("IE", ie.empty() ? "ISENTO" : ie) + Tag("dhEmi", valor("ide/dhEmi")) +
           Tag("tpNF", valor("ide/tpNF")) + Tag("vNF", valor("total/ICMSTot/vNF")) + Tag("digVal", nota.digest) +
           Tag("dhRecbto", nota.dataHora) + Tag("nProt", nota.protocolo) + Tag("cSitNFe", autorizada) + "</resNFe>";
}

std::string ResEvento(const Evento &evento)
{
    const ClassXml xml(evento.xml);
    const ClassXml retorno(evento.retorno);
    const auto enviado = [&xml](const std::string &campo) { return ClassXml::Valor(xml.Raiz(), "infEvento/" + campo); };
    const auto registrado = [&retorno](const std::string &campo) {
        return ClassXml::Valor(retorno.Raiz(), "infEvento/" + campo);
    };
    return Abrir("resEvento", VERSAO_DISTRIBUICAO) + Tag("cOrgao", enviado("cOrgao")) +
           TagDocumento(enviado("CNPJ") + enviado("CPF")) + Tag("chNFe", evento.chave) + Tag("dhEvento", enviado("dhEvento")) +
           Tag("tpEvento", evento.tipo) + Tag("nSeqEvento", std::to_string(evento.sequencia)) +
           Tag("xEvento", registrado("xEvento")) + Tag("dhRecbto", registrado("dhRegEvento")) + Tag("nProt", registrado("nProt")) +
           "</resEvento>";
}
}

bool ClassDistribuicao::Manifestacao(const std::string &tpEvento)
{
    return tpEvento == CONFIRMACAO || tpEvento == CIENCIA || tpEvento == DESCONHECIMENTO || tpEvento == NAO_REALIZADA;
}

ClassDistribuicao::Interessados ClassDistribuicao::Ler(const ClassXml &nota)
{
    const xmlNodePtr inf = ClassXml::Filho(nota.Raiz(), "infNFe");
    Interessados interessados;
    interessados.emitente = Numero(inf, "emit");
    interessados.destinatario = Numero(inf, "dest");
    interessados.completo.insert(Numero(inf, "transp/transporta"));
    for (const xmlNodePtr autorizado : ClassXml::Filhos(inf, "autXML"))
        interessados.completo.insert(ClassXml::Valor(autorizado, "CNPJ") + ClassXml::Valor(autorizado, "CPF"));
    interessados.completo.erase("");
    interessados.completo.erase(interessados.emitente);
    if (interessados.destinatario == interessados.emitente || interessados.completo.count(interessados.destinatario) != 0)
        interessados.destinatario.clear();
    return interessados;
}

ClassDistribuicao::ClassDistribuicao(ClassBanco &banco) : m_banco(banco)
{
    ClassBanco::Transacao transacao(m_banco);
    if (m_banco.Proximo(ANTERIORES) != 1)
        return;
    for (const std::string &chave : m_banco.Chaves())
    {
        const Nota nota = *m_banco.Procurar(chave);
        Autorizada(nota);
        for (const Evento &evento : m_banco.LerEventos(chave))
            Registrado(nota, evento);
    }
    transacao.Confirmar();
}

void ClassDistribuicao::Incluir(const std::string &interessado, const std::string &esquema, const std::string &chave,
                                const std::string &xml)
{
    if (!interessado.empty())
        m_banco.IncluirDocumento(interessado, {0, esquema, chave, xml});
}

void ClassDistribuicao::Autorizada(const Nota &nota)
{
    if (nota.chave.substr(20, 2) != "55")
        return;
    const ClassXml xml(nota.xml);
    const Interessados interessados = Ler(xml);
    Incluir(interessados.destinatario, RES_NFE, nota.chave, ResNFe(nota, xml));
    for (const std::string &interessado : interessados.completo)
        Incluir(interessado, PROC_NFE, nota.chave, ProcNFe(nota));
}

void ClassDistribuicao::Registrado(const Nota &nota, const Evento &evento)
{
    if (nota.chave.substr(20, 2) != "55")
        return;
    const Interessados interessados = Ler(ClassXml(nota.xml));
    const bool liberada = m_banco.ProcurarDocumento(interessados.destinatario, nota.chave, PROC_NFE).has_value();
    if (Manifestacao(evento.tipo))
    {
        Incluir(interessados.emitente, PROC_EVENTO, nota.chave, ProcEvento(evento));
        if (evento.tipo != DESCONHECIMENTO && !liberada)
            Incluir(interessados.destinatario, PROC_NFE, nota.chave, ProcNFe(nota));
        return;
    }
    const bool cancelamento = evento.tipo == "110111";
    if (liberada)
        Incluir(interessados.destinatario, PROC_EVENTO, nota.chave, ProcEvento(evento));
    else if (cancelamento)
        Incluir(interessados.destinatario, RES_EVENTO, nota.chave, ResEvento(evento));
    if (cancelamento)
        for (const std::string &interessado : interessados.completo)
            Incluir(interessado, PROC_EVENTO, nota.chave, ProcEvento(evento));
}
