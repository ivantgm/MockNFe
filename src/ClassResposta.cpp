#include "ClassResposta.h"

#include "Util.h"

#include <set>

bool ClassResposta::UfValida(const std::string &uf)
{
    static const std::set<std::string> ufs = {"11", "12", "13", "14", "15", "16", "17", "21", "22",
                                              "23", "24", "25", "26", "27", "28", "29", "31", "32",
                                              "33", "35", "41", "42", "43", "50", "51", "52", "53"};
    return ufs.count(uf) != 0;
}

std::string ClassResposta::Tag(const std::string &nome, const std::string &valor)
{
    return "<" + nome + ">" + Util::EscaparXml(valor) + "</" + nome + ">";
}

std::string ClassResposta::Abrir(const std::string &nome, const std::string &versao)
{
    return "<" + nome + " versao=\"" + versao + "\" xmlns=\"" + ClassXml::NS_NFE + "\">";
}

std::string ClassResposta::Inicio(int codigo, const std::string &motivo)
{
    return Tag("tpAmb", HOMOLOGACAO) + Tag("verAplic", VERSAO_APLICATIVO) +
           Tag("cStat", std::to_string(codigo)) + Tag("xMotivo", Util::Motivo(motivo));
}

std::string ClassResposta::ProtNFe(const std::string &chave, const std::string &dataHora, const std::string &protocolo,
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

std::string ClassResposta::ProtNFe(const Nota &nota)
{
    return ProtNFe(nota.chave, nota.dataHora, nota.protocolo, nota.digest, 100, AUTORIZADO);
}

std::string ClassResposta::Resumo(int codigo, const std::string &motivo, const std::string &detalhe)
{
    return std::to_string(codigo) + " " + motivo + (detalhe.empty() ? "" : " (" + detalhe + ")");
}

std::string ClassResposta::Resumo(const RejeicaoException &e)
{
    return Resumo(e.Codigo(), e.Mensagem(), e.Detalhe());
}

ClassXml ClassResposta::LerPedido(const std::string &pedido, const std::string &raiz, const std::string &versao)
{
    try
    {
        ClassXml xml(pedido);
        if (ClassXml::TemPrefixo(xml.Raiz()))
            throw RejeicaoException(404, "Rejeição: Uso de prefixo de namespace não permitido");
        // Fora do elemento raiz, os espaços não ficam na árvore do XML.
        if (Util::Aparar(pedido) != pedido || ClassXml::TemEspacos(xml.Raiz()))
            throw RejeicaoException(588, "Rejeição: Não é permitida a presença de caracteres de edição no início/fim da "
                                         "mensagem ou entre as tags da mensagem");
        if (ClassXml::Nome(xml.Raiz()) != raiz)
            throw RejeicaoException(516, "Rejeição: Falha no schema XML - inexiste a tag raiz esperada para a mensagem");
        if (ClassXml::Namespace(xml.Raiz()) != ClassXml::NS_NFE)
            throw RejeicaoException(587, "Rejeição: Usar somente o namespace padrão da NF-e");
        if (ClassXml::Atributo(xml.Raiz(), "versao") != versao)
            throw RejeicaoException(239, "Rejeição: Cabeçalho - Versão do arquivo XML não suportada");
        return xml;
    }
    catch (const RejeicaoException &)
    {
        throw;
    }
    catch (const MockException &)
    {
        throw RejeicaoException(243, "Rejeição: XML Mal Formado");
    }
}

void ClassResposta::ConferirAmbiente(const std::string &tpAmb)
{
    if (!tpAmb.empty() && tpAmb != HOMOLOGACAO) // vazio, quem acusa é o esquema
        throw RejeicaoException(252, "Rejeição: Ambiente informado diverge do Ambiente de recebimento");
}

std::string ClassResposta::ComNamespace(std::string trecho, const std::string &nome)
{
    if (trecho.substr(0, trecho.find('>')).find("xmlns=") == std::string::npos)
        trecho.insert(nome.size() + 1, std::string(" xmlns=\"") + ClassXml::NS_NFE + "\"");
    return trecho;
}
