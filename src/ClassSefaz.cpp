#include "ClassSefaz.h"

#include "ClassConferencia.h"
#include "ClassException.h"
#include "ClassResposta.h"
#include "ClassXml.h"
#include "Util.h"

#include <cstdio>
#include <set>

using namespace ClassResposta;

namespace
{
const char *const FALHA_LOTE = "Rejeição: Falha no Schema XML do lote de NFe";

std::string ProtNFe(const std::string &chave, const std::string &dataHora, const std::string &protocolo,
                    const std::string &digest, int codigo, const std::string &motivo)
{
    std::string xml = "<protNFe versao=\"4.00\"><infProt>" + Tag("tpAmb", HOMOLOGACAO) +
                      Tag("verAplic", VERSAO_APLICATIVO) + Tag("chNFe", chave) + Tag("dhRecbto", dataHora);
    if (!protocolo.empty())
        xml += Tag("nProt", protocolo);
    if (!digest.empty())
        xml += Tag("digVal", digest);
    return xml + Tag("cStat", std::to_string(codigo)) + Tag("xMotivo", Util::Motivo(motivo)) + "</infProt></protNFe>";
}

bool DaSvc(ClassSefaz::Autorizador autorizador)
{
    return autorizador == ClassSefaz::Autorizador::SvcAn || autorizador == ClassSefaz::Autorizador::SvcRs;
}

// Os estados que usam a SVC-RS. Os outros usam a SVC-AN.
bool UfDaSvcRs(const std::string &uf)
{
    static const std::set<std::string> ufs = {"13", "21", "26", "29", "41", "50", "51", "52"};
    return ufs.count(uf) != 0;
}

// A forma de emissão que o autorizador aceita, e a data e a justificativa da contingência.
void ConferirContingencia(const ClassXml &nota, ClassSefaz::Autorizador autorizador)
{
    const auto ide = [&nota](const std::string &campo) { return ClassXml::Valor(nota.Raiz(), "infNFe/ide/" + campo); };
    const std::string tpEmis = ide("tpEmis");
    if (!DaSvc(autorizador) && (tpEmis == "6" || tpEmis == "7"))
        throw RejeicaoException(570, "Rejeição: Tipo de Emissão 3, 6 ou 7 só é válido nas contingências SCAN/SVC");
    if (DaSvc(autorizador) && tpEmis != (autorizador == ClassSefaz::Autorizador::SvcAn ? "6" : "7"))
        throw RejeicaoException(713, "Rejeição: Tipo de Emissão diferente de 6 ou 7 para contingência da SVC acessada");
    // Só o DANFE Simplificado Tipo 2 permite a NF-e off-line.
    if (autorizador == ClassSefaz::Autorizador::Normal && tpEmis == "9" && ide("tpImp") != "6")
        throw RejeicaoException(711, "Rejeição: NF-e com contingência off-line", "só é aceita com tpImp 6");
    // O esquema exige os dois juntos.
    const std::string entrada = ide("dhCont");
    if (tpEmis == "1" && !entrada.empty())
        throw RejeicaoException(556, "Rejeição: Justificativa de entrada em contingência não deve ser informada para tipo de "
                                     "emissão normal");
    if (tpEmis != "1" && entrada.empty())
        throw RejeicaoException(557, "Rejeição: A Justificativa de entrada em contingência deve ser informada.");
    if (!entrada.empty() && Util::Instante(entrada) > Util::Instante(Util::DataHora()) + 5 * 60)
        throw RejeicaoException(558, "Rejeição: Data de entrada em contingência posterior a data de recebimento.");
}
}

ClassSimulacao::Situacao ClassSefaz::SituacaoDe(Autorizador autorizador) const
{
    // A situação é a da Sefaz do estado: a contingência existe para quando ela para.
    const ClassSimulacao::Opcoes opcoes = m_simulacao.Ler();
    const auto outra = autorizador == Autorizador::Nfce ? ClassSimulacao::Modelos::Nfe : ClassSimulacao::Modelos::Nfce;
    return DaSvc(autorizador) || opcoes.modelos == outra ? ClassSimulacao::Situacao::Normal : opcoes.situacao;
}

void ClassSefaz::ConferirServico(Autorizador autorizador) const
{
    if (DaSvc(autorizador))
    {
        if (m_simulacao.Ler().svcDesativada)
            throw RejeicaoException(114, std::string(autorizador == Autorizador::SvcAn ? "SVC-AN" : "SVC-RS") +
                                             " desabilitada pela SEFAZ de Origem", "simulação");
        return;
    }
    const ClassSimulacao::Situacao situacao = SituacaoDe(autorizador);
    if (situacao == ClassSimulacao::Situacao::ParalisadoMomentaneamente)
        throw RejeicaoException(108, "Serviço Paralisado Momentaneamente (curto prazo)", "simulação");
    if (situacao == ClassSimulacao::Situacao::ParalisadoSemPrevisao)
        throw RejeicaoException(109, "Serviço Paralisado sem Previsão", "simulação");
}

void ClassSefaz::ConferirUf(const std::string &uf, Autorizador autorizador) const
{
    if (uf.empty()) // quem acusa é o esquema
        return;
    const bool atende = !DaSvc(autorizador) || UfDaSvcRs(uf) == (autorizador == Autorizador::SvcRs);
    if (!UfValida(uf) || !atende)
        throw RejeicaoException(410, "Rejeição: UF informada no campo cUF não é atendida pelo Web Service",
                                atende ? "" : "esta SVC não é a do estado " + uf);
}

void ClassSefaz::ConferirModelo(const std::string &modelo, Autorizador autorizador) const
{
    if (modelo == (autorizador == Autorizador::Nfce ? "65" : "55"))
        return;
    if (autorizador == Autorizador::Nfce)
        throw RejeicaoException(775, "Rejeição: Modelo da NFC-e diferente de 65", "a NF-e tem outro endereço, sem o /nfce");
    if (modelo == "65" && DaSvc(autorizador))
        throw RejeicaoException(783, "Rejeição: NFC-e não é autorizada pela SVC");
    throw RejeicaoException(450, "Rejeição: Modelo da NF-e diferente de 55", "a NFC-e tem outro endereço, com /nfce");
}

bool ClassSefaz::Cancelada(const std::string &chave)
{
    return m_banco.TemEvento(chave, "110111") || m_banco.TemEvento(chave, "110112");
}

void ClassSefaz::SimularRejeicao()
{
    const auto simulada = m_simulacao.RejeitarEnvio();
    if (!simulada)
        return;
    const std::string prefixo = "Rejeição: ";
    const std::string &motivo = simulada->motivo;
    throw RejeicaoException(simulada->codigo, motivo.compare(0, prefixo.size(), prefixo) == 0 ? motivo : prefixo + motivo,
                            "simulação");
}

std::string ClassSefaz::NovoProtocolo(char autorizador, const std::string &uf)
{
    // Autorizador, UF, ano e dez números em sequência.
    char numero[16];
    std::snprintf(numero, sizeof(numero), "%010lld", m_banco.Proximo("protocolo"));
    return autorizador + uf + Util::Ano2() + numero;
}

void ClassSefaz::ConferirEsquema(const ClassXml &xml, int codigo, const std::string &motivo, const std::string &esquema) const
{
    try
    {
        m_esquemas.Conferir(xml, esquema);
    }
    catch (const EsquemaException &e)
    {
        throw RejeicaoException(codigo, motivo, e.Mensagem());
    }
}

Resposta ClassSefaz::Status(const std::string &pedido, Autorizador autorizador)
{
    std::string uf = UF_PADRAO;
    int codigo = 107;
    std::string motivo = "Serviço em Operação";
    std::string resumo = Resumo(codigo, motivo);
    try
    {
        const ClassXml xml = LerPedido(pedido, "consStatServ");
        const std::string cUF = ClassXml::Valor(xml.Raiz(), "cUF");
        if (UfValida(cUF))
            uf = cUF;
        ConferirServico(autorizador);
        ConferirAmbiente(ClassXml::Valor(xml.Raiz(), "tpAmb"));
        ConferirUf(cUF, autorizador);
        ConferirEsquema(xml, 215, FALHA_ESQUEMA);
    }
    catch (const RejeicaoException &e)
    {
        codigo = e.Codigo();
        motivo = e.Mensagem();
        resumo = Resumo(e);
    }
    std::string xml = Abrir("retConsStatServ") + Inicio(codigo, motivo) + Tag("cUF", uf) + Tag("dhRecbto", Util::DataHora());
    if (codigo == 107)
        xml += Tag("tMed", "1");
    return {xml + "</retConsStatServ>", resumo, resumo, ""};
}

ClassSefaz::NotaProcessada ClassSefaz::ProcessarNota(const std::string &xmlNota, Autorizador autorizador)
{
    const std::string agora = Util::DataHora();
    // O lote já passou pelo esquema: os campos obrigatórios existem, e a chave tem o formato certo.
    const ClassXml xml(xmlNota);
    const std::string chave = ClassXml::Atributo(ClassXml::Filho(xml.Raiz(), "infNFe"), "Id").substr(3);
    const std::string digest = ClassXml::Valor(xml.Raiz(), "Signature/SignedInfo/Reference/DigestValue");
    const std::string autorizado = "Autorizado o uso da NF-e";
    try
    {
        SimularRejeicao();
        ConferirAmbiente(ClassXml::Valor(xml.Raiz(), "infNFe/ide/tpAmb"));
        ConferirModelo(ClassXml::Valor(xml.Raiz(), "infNFe/ide/mod"), autorizador);
        ClassConferencia::Assinatura(xml, "infNFe", ClassXml::Valor(xml.Raiz(), "infNFe/emit/CNPJ"), m_simulacao.Ler().conferirCnpj);
        ClassConferencia::Chave(xml);
        ConferirContingencia(xml, autorizador);
        ClassConferencia::Emissao(xml);
        ClassConferencia::Destinatario(xml);
        if (autorizador == Autorizador::Nfce)
            ClassConferencia::Nfce(xml);
        ClassConferencia::Pagamento(xml);
        // Na NF-e off-line, o QR Code é opcional.
        const bool nfeComQrCode = ClassXml::Valor(xml.Raiz(), "infNFe/ide/tpEmis") == "9" &&
                                  ClassXml::Filho(xml.Raiz(), "infNFeSupl") != nullptr;
        if (autorizador == Autorizador::Nfce || nfeComQrCode)
        {
            const ClassSimulacao::Opcoes opcoes = m_simulacao.Ler();
            ClassConferencia::QrCode(xml, opcoes.idCsc, opcoes.csc);
        }
        if (const auto existente = m_banco.Procurar(chave))
            throw RejeicaoException(204, "Rejeição: Duplicidade de NF-e [nProt:" + existente->protocolo +
                                             "][dhAut:" + existente->dataHora + "]");
        if (const auto existente = m_banco.ProcurarNumero(chave))
            throw RejeicaoException(539, "Rejeição: Duplicidade de NF-e com diferença na Chave de Acesso [chNFe:" +
                                             existente->chave + "][nProt:" + existente->protocolo + "]");

        if (m_banco.TemInutilizado(chave.substr(0, 2) + chave.substr(6, 19), chave.substr(25, 9), chave.substr(25, 9)))
            throw RejeicaoException(206, "Rejeição: NF-e já está inutilizada na Base de dados da SEFAZ");

        // No protocolo, 1 é a Secretaria da Fazenda de um estado, e 2, a Receita Federal, que mantém a SVC-AN.
        const std::string protocolo = NovoProtocolo(autorizador == Autorizador::SvcAn ? '2' : '1', chave.substr(0, 2));
        m_banco.Incluir({chave, protocolo, agora, digest, xmlNota});
        return {chave, ProtNFe(chave, agora, protocolo, digest, 100, autorizado), Resumo(100, autorizado)};
    }
    catch (const RejeicaoException &e)
    {
        return {chave, ProtNFe(chave, agora, "", digest, e.Codigo(), e.Mensagem()), Resumo(e)};
    }
}

Resposta ClassSefaz::Autorizar(const std::string &pedido, Autorizador autorizador)
{
    std::string uf = UF_PADRAO;
    const auto responder = [&uf](int codigo, const std::string &motivo, const std::string &final) {
        return Abrir("retEnviNFe") + Inicio(codigo, motivo) + Tag("cUF", uf) + Tag("dhRecbto", Util::DataHora()) + final +
               "</retEnviNFe>";
    };
    try
    {
        const ClassXml xml = LerPedido(pedido, "enviNFe");
        const std::vector<xmlNodePtr> nos = ClassXml::Filhos(xml.Raiz(), "NFe");
        const std::string sincrono = ClassXml::Valor(xml.Raiz(), "indSinc");
        const std::vector<std::string> notas = ClassXml::Trechos(pedido, "NFe");
        const std::string cUF = nos.empty() ? "" : ClassXml::Valor(nos[0], "infNFe/ide/cUF");
        if (UfValida(cUF))
            uf = cUF;
        ConferirServico(autorizador);
        for (const xmlNodePtr no : nos)
            ConferirUf(ClassXml::Valor(no, "infNFe/ide/cUF"), autorizador);
        if (nos.size() == 1 && sincrono == "0")
            throw RejeicaoException(452, "Rejeição: Solicitada resposta assíncrona para Lote com somente 1 (uma) NF-e");
        ConferirEsquema(xml, 225, FALHA_LOTE);
        if (nos.size() > 1 && sincrono == "1")
            throw RejeicaoException(225, FALHA_LOTE, "indSinc 1 com mais de uma nota");
        if (notas.size() != nos.size()) // só com uma nota dentro de um comentário
            throw RejeicaoException(225, FALHA_LOTE, "o lote tem um comentário com uma NFe");
        const std::string modelo = ClassXml::Valor(nos[0], "infNFe/ide/mod");
        for (const xmlNodePtr no : nos)
            if (ClassXml::Valor(no, "infNFe/ide/mod") != modelo)
                throw RejeicaoException(765, "Rejeição: Lote só poderá conter NF-e ou NFC-e");

        std::lock_guard<std::mutex> trava(m_mutex);
        ClassBanco::Transacao transacao(m_banco);
        std::vector<ItemLote> itens;
        std::string resumos;
        std::string resultados;
        std::string chaves;
        for (const std::string &nota : notas)
        {
            const NotaProcessada processada = ProcessarNota(ComNamespace(nota, "NFe"), autorizador);
            itens.push_back({processada.chave, processada.protNFe});
            resumos += "\n    " + processada.resultado + " " + processada.chave;
            resultados += (resultados.empty() ? "" : "; ") + processada.resultado;
            chaves += (chaves.empty() ? "" : ", ") + processada.chave;
        }
        if (sincrono == "1")
        {
            transacao.Confirmar();
            return {responder(104, "Lote processado", itens[0].protNFe), Resumo(104, "Lote processado") + resumos,
                    Resumo(104, "Lote processado") + ". Nota: " + resultados, chaves};
        }

        // UF, autorizador (1) e doze números em sequência.
        char numero[16];
        std::snprintf(numero, sizeof(numero), "%012lld", m_banco.Proximo("recibo"));
        const std::string recibo = uf + "1" + numero;
        m_banco.IncluirLote(recibo, itens);
        transacao.Confirmar();
        return {responder(103, "Lote recebido com sucesso",
                          "<infRec>" + Tag("nRec", recibo) + Tag("tMed", "1") + "</infRec>"),
                Resumo(103, "Lote recebido com sucesso") + " " + recibo + resumos,
                Resumo(103, "Lote recebido com sucesso") + ". Recibo " + recibo + ", " + std::to_string(itens.size()) +
                    " notas: " + resultados,
                chaves};
    }
    catch (const RejeicaoException &e)
    {
        return {responder(e.Codigo(), e.Mensagem(), ""), Resumo(e), Resumo(e), ""};
    }
}

Resposta ClassSefaz::ConsultarRecibo(const std::string &pedido, Autorizador autorizador)
{
    std::string uf = UF_PADRAO;
    const std::string semRecibo(15, '0');
    std::string recibo = semRecibo;
    std::string protocolos;
    int codigo = 104;
    std::string motivo = "Lote processado";
    std::string resumo = Resumo(codigo, motivo);
    try
    {
        const ClassXml xml = LerPedido(pedido, "consReciNFe");
        const std::string nRec = ClassXml::Valor(xml.Raiz(), "nRec");
        if (nRec.size() == 15 && nRec.find_first_not_of("0123456789") == std::string::npos)
            recibo = nRec;
        if (UfValida(recibo.substr(0, 2)))
        {
            uf = recibo.substr(0, 2);
            ConferirUf(uf, autorizador);
        }
        ConferirServico(autorizador);
        ConferirAmbiente(ClassXml::Valor(xml.Raiz(), "tpAmb"));
        ConferirEsquema(xml, 215, FALHA_ESQUEMA);

        std::lock_guard<std::mutex> trava(m_mutex);
        const std::vector<ItemLote> itens = m_banco.LerLote(recibo);
        if (itens.empty())
            throw RejeicaoException(106, "Lote não localizado");
        int &consultas = m_consultas[recibo];
        if (consultas < m_simulacao.Ler().consultasRecibo)
        {
            ++consultas;
            throw RejeicaoException(105, "Lote em processamento", "simulação");
        }
        for (const ItemLote &item : itens)
            protocolos += item.protNFe;
    }
    catch (const RejeicaoException &e)
    {
        codigo = e.Codigo();
        motivo = e.Mensagem();
        resumo = Resumo(e);
    }
    return {Abrir("retConsReciNFe") + Tag("tpAmb", HOMOLOGACAO) + Tag("verAplic", VERSAO_APLICATIVO) + Tag("nRec", recibo) +
                Tag("cStat", std::to_string(codigo)) + Tag("xMotivo", Util::Motivo(motivo)) + Tag("cUF", uf) +
                Tag("dhRecbto", Util::DataHora()) + protocolos + "</retConsReciNFe>",
            resumo + (recibo == semRecibo ? "" : " " + recibo), resumo + (recibo == semRecibo ? "" : ". Recibo " + recibo), ""};
}

Resposta ClassSefaz::ConsultarNota(const std::string &pedido, Autorizador autorizador)
{
    std::string uf = UF_PADRAO;
    std::string chave(44, '0');
    std::string protocolo;
    std::string eventos;
    int codigo = 100;
    std::string motivo = "Autorizado o uso da NF-e";
    std::string resumo = Resumo(codigo, motivo);
    try
    {
        const ClassXml xml = LerPedido(pedido, "consSitNFe");
        const std::string chNFe = ClassXml::Valor(xml.Raiz(), "chNFe");
        if (Util::FormatoChave(chNFe))
        {
            chave = chNFe;
            if (UfValida(chave.substr(0, 2)))
            {
                uf = chave.substr(0, 2);
                ConferirUf(uf, autorizador);
            }
        }
        ConferirServico(autorizador);
        ConferirAmbiente(ClassXml::Valor(xml.Raiz(), "tpAmb"));
        ConferirEsquema(xml, 215, FALHA_ESQUEMA);
        if (chave[43] != Util::DigitoChave(chave.substr(0, 43)))
            throw RejeicaoException(236, "Rejeição: Chave de Acesso com dígito verificador inválido");
        ConferirModelo(chave.substr(20, 2), autorizador);

        std::lock_guard<std::mutex> trava(m_mutex);
        const auto nota = m_banco.Procurar(chave);
        if (!nota)
            throw RejeicaoException(217, "Rejeição: NF-e não consta na base de dados da SEFAZ");
        protocolo = ProtNFe(chave, nota->dataHora, nota->protocolo, nota->digest, codigo, motivo);
        for (const Evento &evento : m_banco.LerEventos(chave))
        {
            eventos += "<procEventoNFe versao=\"1.00\">" + evento.xml + evento.retorno + "</procEventoNFe>";
        }
        if (Cancelada(chave))
        {
            codigo = 101;
            motivo = "Cancelamento de NF-e homologado";
        }
        resumo = Resumo(codigo, motivo);
    }
    catch (const RejeicaoException &e)
    {
        codigo = e.Codigo();
        motivo = e.Mensagem();
        resumo = Resumo(e);
    }
    return {Abrir("retConsSitNFe") + Inicio(codigo, motivo) + Tag("cUF", uf) + Tag("dhRecbto", Util::DataHora()) +
                Tag("chNFe", chave) + protocolo + eventos + "</retConsSitNFe>",
            resumo + " " + chave, resumo, chave == std::string(44, '0') ? "" : chave};
}
