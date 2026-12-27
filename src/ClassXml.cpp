#include "ClassXml.h"

#include "ClassException.h"

#include <libxml/c14n.h>
#include <libxml/parser.h>
#include <libxml/xmlsave.h>

#include <climits>

namespace
{
const xmlChar *X(const std::string &texto)
{
    return reinterpret_cast<const xmlChar *>(texto.c_str());
}

std::string Texto(const xmlChar *texto)
{
    return texto ? reinterpret_cast<const char *>(texto) : "";
}

std::string Tomar(xmlChar *texto)
{
    std::string saida = Texto(texto);
    if (texto)
        xmlFree(texto);
    return saida;
}

int SoDoElemento(void *elemento, xmlNodePtr no, xmlNodePtr pai)
{
    // Os namespaces chegam como nós que não têm pai: para eles, vale o elemento em que estão.
    xmlNodePtr atual = no && no->type != XML_NAMESPACE_DECL ? no : pai;
    for (; atual; atual = atual->parent)
    {
        if (atual == elemento)
            return 1;
    }
    return 0;
}
}

ClassXml::ClassXml(const std::string &xml)
{
    if (xml.size() > static_cast<size_t>(INT_MAX))
        throw MockException("XML grande demais.");
    m_doc.reset(xmlReadMemory(xml.data(), static_cast<int>(xml.size()), nullptr, nullptr,
                              XML_PARSE_NONET | XML_PARSE_NOERROR | XML_PARSE_NOWARNING));
    if (!m_doc || !Raiz())
        throw MockException("XML mal formado.");
    if (m_doc->intSubset)
        throw MockException("XML com DTD não é aceito.");
}

xmlNodePtr ClassXml::Raiz() const
{
    return xmlDocGetRootElement(m_doc.get());
}

std::string ClassXml::Nome(xmlNodePtr no)
{
    return no ? Texto(no->name) : "";
}

std::string ClassXml::Namespace(xmlNodePtr no)
{
    return no && no->ns ? Texto(no->ns->href) : "";
}

xmlNodePtr ClassXml::Filho(xmlNodePtr pai, const std::string &nome)
{
    for (xmlNodePtr no = pai ? pai->children : nullptr; no; no = no->next)
    {
        if (no->type == XML_ELEMENT_NODE && Nome(no) == nome)
            return no;
    }
    return nullptr;
}

std::vector<xmlNodePtr> ClassXml::Filhos(xmlNodePtr pai, const std::string &nome)
{
    std::vector<xmlNodePtr> filhos;
    for (xmlNodePtr no = pai ? pai->children : nullptr; no; no = no->next)
    {
        if (no->type == XML_ELEMENT_NODE && Nome(no) == nome)
            filhos.push_back(no);
    }
    return filhos;
}

xmlNodePtr ClassXml::Procurar(xmlNodePtr pai, const std::string &caminho)
{
    size_t inicio = 0;
    while (pai && inicio <= caminho.size())
    {
        const size_t fim = caminho.find('/', inicio);
        pai = Filho(pai, caminho.substr(inicio, fim == std::string::npos ? fim : fim - inicio));
        if (fim == std::string::npos)
            break;
        inicio = fim + 1;
    }
    return pai;
}

std::string ClassXml::Valor(xmlNodePtr pai, const std::string &caminho)
{
    xmlNodePtr no = Procurar(pai, caminho);
    return no ? Tomar(xmlNodeGetContent(no)) : "";
}

std::string ClassXml::Atributo(xmlNodePtr no, const std::string &nome)
{
    return no ? Tomar(xmlGetNoNsProp(no, X(nome))) : "";
}

bool ClassXml::TemPrefixo(xmlNodePtr no)
{
    // Um prefixo que não foi declarado continua no nome.
    if ((no->ns && no->ns->prefix) || Nome(no).find(':') != std::string::npos)
        return true;
    for (xmlNodePtr filho = no->children; filho; filho = filho->next)
    {
        if (filho->type == XML_ELEMENT_NODE && TemPrefixo(filho))
            return true;
    }
    return false;
}

bool ClassXml::TemEspacos(xmlNodePtr no)
{
    for (xmlNodePtr filho = no->children; filho; filho = filho->next)
    {
        // O texto que é o único filho é o valor do campo.
        if (filho->type == XML_TEXT_NODE && (filho->prev || filho->next) && xmlIsBlankNode(filho))
            return true;
        if (filho->type == XML_ELEMENT_NODE && TemEspacos(filho))
            return true;
    }
    return false;
}

std::string ClassXml::Canonico(xmlNodePtr no) const
{
    std::unique_ptr<xmlOutputBuffer, int (*)(xmlOutputBufferPtr)> saida(xmlAllocOutputBuffer(nullptr),
                                                                        xmlOutputBufferClose);
    if (!saida || xmlC14NExecute(m_doc.get(), SoDoElemento, no, XML_C14N_1_0, nullptr, 0, saida.get()) < 0)
        throw MockException("Não foi possível gerar a forma canônica do XML.");
    xmlOutputBufferFlush(saida.get());
    return std::string(reinterpret_cast<const char *>(xmlOutputBufferGetContent(saida.get())),
                       xmlOutputBufferGetSize(saida.get()));
}

std::vector<std::string> ClassXml::Trechos(const std::string &xml, const std::string &nome)
{
    std::vector<std::string> trechos;
    const std::string abre = "<" + nome;
    const std::string fecha = "</" + nome;
    size_t posicao = 0;
    while ((posicao = xml.find(abre, posicao)) != std::string::npos)
    {
        const size_t depois = posicao + abre.size();
        if (depois >= xml.size() || std::string(" \t\r\n>").find(xml[depois]) == std::string::npos)
        {
            posicao = depois; // outro elemento, com o nome mais comprido
            continue;
        }
        const size_t fim = xml.find(fecha, depois);
        const size_t sinal = fim == std::string::npos ? fim : xml.find('>', fim);
        if (sinal == std::string::npos)
            break;
        trechos.push_back(xml.substr(posicao, sinal + 1 - posicao));
        posicao = sinal + 1;
    }
    return trechos;
}

std::string ClassXml::Formatar(const std::string &xml)
{
    const ClassXml original(xml); // confere, e recusa o DTD
    // Os espaços entre os elementos saem, senão a libxml2 mantém as quebras que já existem.
    const std::unique_ptr<xmlDoc, Liberar> doc(
        xmlReadMemory(xml.data(), static_cast<int>(xml.size()), nullptr, nullptr,
                      XML_PARSE_NONET | XML_PARSE_NOERROR | XML_PARSE_NOWARNING | XML_PARSE_NOBLANKS));
    const std::unique_ptr<xmlBuffer, void (*)(xmlBufferPtr)> saida(xmlBufferCreate(), xmlBufferFree);
    if (!doc || !saida)
        throw MockException("Não foi possível formatar o XML.");
    const bool declaracao = xml.find("<?xml ") != std::string::npos && xml.find("<?xml ") < xml.find('>');
    xmlSaveCtxtPtr gravar = xmlSaveToBuffer(saida.get(), "UTF-8", XML_SAVE_FORMAT | (declaracao ? 0 : XML_SAVE_NO_DECL));
    if (!gravar)
        throw MockException("Não foi possível formatar o XML.");
    xmlSaveDoc(gravar, doc.get());
    xmlSaveClose(gravar);
    return std::string(reinterpret_cast<const char *>(xmlBufferContent(saida.get())),
                       static_cast<size_t>(xmlBufferLength(saida.get())));
}
