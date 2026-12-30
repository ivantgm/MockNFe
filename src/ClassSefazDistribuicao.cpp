// A distribuição de DF-e do Ambiente Nacional, com o download da nota, da ClassSefaz.
#include "ClassDocZip.h"
#include "ClassException.h"
#include "ClassResposta.h"
#include "ClassSefaz.h"
#include "Util.h"

#include <cstdio>

using namespace ClassResposta;

namespace
{
const int DOCUMENTOS_POR_PEDIDO = 50;
const char *const NSU_ZERO = "000000000000000";

std::string Nsu(long long numero)
{
    char texto[24];
    std::snprintf(texto, sizeof(texto), "%015lld", numero);
    return texto;
}

// O pedido com zeros no lugar das letras do CNPJ alfanumérico, que o esquema da distribuição (1.01) ainda não aceita.
std::string SemLetras(std::string pedido, const std::string &tag, const std::string &valor)
{
    const size_t inicio = pedido.find("<" + tag + ">" + valor + "<");
    for (size_t i = 0; inicio != std::string::npos && i < valor.size(); ++i)
        if (valor[i] >= 'A' && valor[i] <= 'Z')
            pedido[inicio + tag.size() + 2 + i] = '0';
    return pedido;
}

// As partes da chave que a distribuição confere, depois do dígito.
void ConferirChave(const std::string &chave)
{
    const auto rejeitar = [](bool errado, int codigo, const std::string &motivo) {
        if (errado)
            throw RejeicaoException(codigo, "Rejeição: Chave de Acesso inválida (" + motivo + ")");
    };
    if (chave[43] != Util::DigitoChave(chave.substr(0, 43)))
        throw RejeicaoException(236, "Rejeição: Chave de Acesso com dígito verificador inválido");
    rejeitar(!UfValida(chave.substr(0, 2)), 614, "Código UF inválido");
    const std::string ano = chave.substr(2, 2);
    rejeitar(ano < "06" || ano > Util::Ano2(), 615, "Ano menor que 06 ou Ano maior que Ano corrente");
    const std::string mes = chave.substr(4, 2);
    rejeitar(mes < "01" || mes > "12", 616, "Mês menor que 1 ou Mês maior que 12");
    // O emitente com CPF vem com três zeros na frente.
    const std::string emitente = chave.substr(6, 14);
    rejeitar(!Util::CnpjValido(emitente) && !(emitente.substr(0, 3) == "000" && Util::CpfValido(emitente.substr(3))), 617,
             "CNPJ zerado ou dígito inválido");
    const std::string modelo = chave.substr(20, 2);
    rejeitar(modelo != "55" && modelo != "65", 618, "modelo diferente de 55 e 65");
    rejeitar(chave.substr(25, 9) == "000000000", 619, "número NF = 0");
}
}

void ClassSefaz::ConferirInteressado(const std::string &cnpj, const std::string &cpf, const DonoCertificado &certificado) const
{
    if (!cnpj.empty() && !Util::CnpjValido(cnpj))
        throw RejeicaoException(489, "Rejeição: CNPJ informado inválido (DV ou zeros)");
    if (!cpf.empty() && !Util::CpfValido(cpf))
        throw RejeicaoException(490, "Rejeição: CPF informado inválido (DV ou zeros)");
    if (!m_simulacao.Ler().conferirCnpj || !certificado.existe) // sem certificado, só com --sem-certificado
        return;
    const std::string dono = certificado.cnpj.empty() ? certificado.cpf : certificado.cnpj;
    const std::string detalhe = "o da conexão é " + (dono.empty() ? "de um certificado sem CNPJ nem CPF" : dono);
    if (!cnpj.empty() && certificado.cnpj.substr(0, 8) != cnpj.substr(0, 8))
        throw RejeicaoException(593, "Rejeição: CNPJ-Base consultado difere do CNPJ-Base do Certificado Digital", detalhe);
    if (!cpf.empty() && certificado.cpf != cpf)
        throw RejeicaoException(472, "Rejeição: CPF consultado difere do CPF do Certificado Digital", detalhe);
}

Documento ClassSefaz::Baixar(const std::string &chave, const std::string &interessado)
{
    ConferirChave(chave);
    const auto nota = m_banco.Procurar(chave);
    if (!nota)
        throw RejeicaoException(217, "Rejeição: NF-e não consta na base de dados da SEFAZ");
    const ClassDistribuicao::Interessados interessados = ClassDistribuicao::Ler(ClassXml(nota->xml));
    if (interessado == interessados.emitente)
        throw RejeicaoException(641, "Rejeição: NF-e indisponível para o emitente");
    // Quem tem interesse já recebeu a nota ou o resumo dela, com um NSU.
    auto documento = m_banco.ProcurarDocumento(interessado, chave, ClassDistribuicao::PROC_NFE);
    if (!documento)
        documento = m_banco.ProcurarDocumento(interessado, chave, ClassDistribuicao::RES_NFE);
    if (!documento)
        throw RejeicaoException(640, "Rejeição: CNPJ/CPF do interessado não possui permissão para consultar esta NF-e",
                                chave.substr(20, 2) == "65" ? "a NFC-e não entra na distribuição" : "");
    if (Cancelada(chave))
        throw RejeicaoException(653, "Rejeição: NF-e Cancelada, arquivo indisponível para download");
    const long long idade = Util::Instante(Util::DataHora()) - Util::Instante(nota->dataHora);
    if (idade > m_simulacao.Ler().prazoDownload.value_or(ClassSimulacao::PRAZO_DOWNLOAD))
        throw RejeicaoException(632, "Rejeição: Solicitação fora de prazo, a NF-e não está mais disponível para download",
                                "autorizada em " + nota->dataHora);
    return *documento;
}

void ClassSefaz::LiberarConsumo()
{
    std::lock_guard<std::mutex> trava(m_mutex);
    m_consumo.Liberar();
}

Resposta ClassSefaz::Distribuir(const std::string &pedido, const DonoCertificado &certificado)
{
    std::string ultNsu = NSU_ZERO;
    std::string maxNsu = NSU_ZERO;
    std::string chave;
    std::vector<Documento> documentos;
    int codigo = 138;
    std::string motivo = "Documento(s) localizado(s)";
    std::string resumo;
    try
    {
        const ClassXml xml = LerPedido(pedido, "distDFeInt", VERSAO_DISTRIBUICAO);
        const auto valor = [&xml](const std::string &campo) { return ClassXml::Valor(xml.Raiz(), campo); };
        const std::string cnpj = valor("CNPJ");
        const std::string cpf = valor("CPF");
        const std::string chNFe = valor("consChNFe/chNFe");
        ConferirServico(Autorizador::An);
        ConferirAmbiente(valor("tpAmb"));
        std::string paraEsquema = pedido;
        if (Util::FormatoCnpj(cnpj))
            paraEsquema = SemLetras(paraEsquema, "CNPJ", cnpj);
        if (Util::FormatoChave(chNFe))
            paraEsquema = SemLetras(paraEsquema, "chNFe", chNFe);
        ConferirEsquema(ClassXml(paraEsquema), 215, FALHA_ESQUEMA);
        const bool sequencia = ClassXml::Filho(xml.Raiz(), "distNSU") != nullptr;
        const bool porNsu = ClassXml::Filho(xml.Raiz(), "consNSU") != nullptr;
        if (!chNFe.empty())
            chave = chNFe;
        else
            ultNsu = sequencia ? valor("distNSU/ultNSU") : valor("consNSU/NSU");
        ConferirInteressado(cnpj, cpf, certificado);

        std::lock_guard<std::mutex> trava(m_mutex);
        const std::string interessado = cnpj + cpf;
        const ClassSimulacao::Opcoes opcoes = m_simulacao.Ler();
        if (opcoes.consumoIndevido)
            m_consumo.Conferir(interessado, sequencia ? ultNsu : "", opcoes.tempoBloqueio);
        if (sequencia || porNsu)
        {
            const long long maior = m_banco.MaiorNsu(interessado);
            const long long pedida = std::stoll(ultNsu);
            maxNsu = Nsu(maior);
            if (pedida > maior)
                throw RejeicaoException(589, "Rejeição: Número do NSU informado superior ao maior NSU da base de dados da SEFAZ",
                                        "o maior é " + maxNsu);
            documentos = sequencia ? m_banco.LerDocumentos(interessado, pedida + 1, DOCUMENTOS_POR_PEDIDO)
                                   : m_banco.LerDocumentos(interessado, pedida, 1);
            if (porNsu && !documentos.empty() && documentos[0].nsu != pedida) // só o NSU zero
                documentos.clear();
            if (documentos.empty())
            {
                codigo = 137;
                motivo = "Nenhum documento localizado";
            }
            else
                ultNsu = Nsu(documentos.back().nsu);
            if (opcoes.consumoIndevido && sequencia)
                m_consumo.Respondido(interessado, ultNsu, ultNsu == maxNsu);
        }
        else
            documentos.push_back(Baixar(chave, interessado));
        resumo = Resumo(codigo, motivo) + ". " + (cnpj.empty() ? "CPF " : "CNPJ ") + interessado;
        if (documentos.size() > 1)
            resumo += ", " + std::to_string(documentos.size()) + " documentos, do NSU " + std::to_string(documentos.front().nsu) +
                      " ao " + std::to_string(documentos.back().nsu);
        else if (documentos.size() == 1)
            resumo += ", NSU " + std::to_string(documentos[0].nsu) + ", " + documentos[0].esquema;
        if (sequencia || porNsu)
            resumo += ", de " + std::to_string(std::stoll(maxNsu));
    }
    catch (const RejeicaoException &e)
    {
        codigo = e.Codigo();
        motivo = e.Mensagem();
        resumo = Resumo(e);
    }
    std::string lote;
    for (const Documento &documento : documentos)
        lote += ClassDocZip::Montar({Nsu(documento.nsu), documento.esquema, documento.xml});
    return {Abrir("retDistDFeInt", VERSAO_DISTRIBUICAO) + Inicio(codigo, motivo) + Tag("dhResp", Util::DataHora()) +
                Tag("ultNSU", ultNsu) + Tag("maxNSU", maxNsu) +
                (lote.empty() ? "" : "<loteDistDFeInt>" + lote + "</loteDistDFeInt>") + "</retDistDFeInt>",
            resumo, resumo, documentos.size() == 1 ? documentos[0].chave : chave};
}
