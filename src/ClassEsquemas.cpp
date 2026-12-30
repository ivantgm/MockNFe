#include "ClassEsquemas.h"

#include "ClassException.h"
#include "Util.h"

#include <libxml/parser.h>
#include <libxml/xmlerror.h>

#include <vector>

namespace
{
const size_t MAXIMO_ERROS = 5;

// Onde está o elemento, como em "NFe[2]/infNFe/ide/cUF". O pedido vem em uma linha só, e por
// isso o número da linha não ajudaria.
std::string Caminho(xmlNodePtr no)
{
    std::string caminho;
    for (; no && no->type == XML_ELEMENT_NODE; no = no->parent)
    {
        const std::string nome = ClassXml::Nome(no);
        int posicao = 1;
        bool repetido = false;
        for (xmlNodePtr outro = no->prev; outro; outro = outro->prev)
            posicao += ClassXml::Nome(outro) == nome;
        for (xmlNodePtr outro = no->next; outro && !repetido; outro = outro->next)
            repetido = ClassXml::Nome(outro) == nome;
        const std::string numero = repetido || posicao > 1 ? "[" + std::to_string(posicao) + "]" : "";
        caminho = nome + numero + (caminho.empty() ? "" : "/" + caminho);
    }
    return caminho;
}

std::string TirarNamespaces(std::string texto)
{
    size_t inicio;
    while ((inicio = texto.find("{http")) != std::string::npos)
    {
        const size_t fim = texto.find('}', inicio);
        if (fim == std::string::npos)
            break;
        texto.erase(inicio, fim + 1 - inicio);
    }
    return Util::Aparar(texto);
}

// O tipo do erro ganhou um const na libxml2 2.12.
template <class Erro> void Guardar(void *lista, Erro erro)
{
    auto &erros = *static_cast<std::vector<std::string> *>(lista);
    if (!erro || !erro->message || erros.size() >= MAXIMO_ERROS)
        return;
    const std::string caminho = Caminho(static_cast<xmlNodePtr>(erro->node));
    erros.push_back((caminho.empty() ? "" : caminho + ": ") + TirarNamespaces(erro->message));
}

std::string Juntar(const std::vector<std::string> &erros)
{
    std::string texto;
    for (const std::string &erro : erros)
        texto += (texto.empty() ? "" : " | ") + erro;
    return texto;
}
}

std::filesystem::path ClassEsquemas::Pasta()
{
    return Util::PastaPrograma() / "esquemas";
}

ClassEsquemas::ClassEsquemas(const std::filesystem::path &pasta)
{
    xmlInitParser();
    static const xmlExternalEntityLoader padrao = xmlGetExternalEntityLoader();
    xmlSetExternalEntityLoader([](const char *url, const char *id, xmlParserCtxtPtr contexto) -> xmlParserInputPtr {
        const std::string endereco = url ? url : "";
        const bool rede = endereco.compare(0, 4, "http") == 0 || endereco.compare(0, 3, "ftp") == 0;
        return rede ? nullptr : padrao(url, id, contexto);
    });
    // Os que começam com "e" e o número são só o detEvento, que o envEvento aceita com qualquer conteúdo.
    for (const std::string nome : {"enviNFe_v4.00", "consReciNFe_v4.00", "consSitNFe_v4.00", "consStatServ_v4.00",
                                   "inutNFe_v4.00", "envEvento_v1.00", "e110110_v1.00", "e110111_v1.00",
                                   "e110112_v1.00", "e210200_v1.00", "e210210_v1.00", "e210220_v1.00", "e210240_v1.00",
                                   "distDFeInt_v1.01"})
    {
        const std::filesystem::path arquivo = pasta / (nome + ".xsd");
        if (!std::filesystem::exists(arquivo))
            throw MockException("Não achei o esquema " + Util::Texto(arquivo) +
                                ". A pasta \"esquemas\" precisa estar ao lado do programa: compile de novo para copiá-la.");
        std::vector<std::string> erros;
        const std::unique_ptr<xmlSchemaParserCtxt, void (*)(xmlSchemaParserCtxtPtr)> leitor(
            xmlSchemaNewParserCtxt(arquivo.generic_u8string().c_str()), xmlSchemaFreeParserCtxt);
        if (leitor)
            xmlSchemaSetParserStructuredErrors(leitor.get(), Guardar, &erros);
        std::unique_ptr<xmlSchema, Liberar> esquema(leitor ? xmlSchemaParse(leitor.get()) : nullptr);
        if (!esquema)
            throw MockException("Não foi possível ler o esquema " + Util::Texto(arquivo) + ". " + Juntar(erros));
        m_esquemas[nome.substr(0, nome.find('_'))] = std::move(esquema);
    }
}

void ClassEsquemas::Conferir(const ClassXml &xml, const std::string &nome) const
{
    const auto esquema = m_esquemas.find(nome.empty() ? ClassXml::Nome(xml.Raiz()) : nome);
    if (esquema == m_esquemas.end())
        throw EsquemaException("não há um esquema para " + ClassXml::Nome(xml.Raiz()));
    std::vector<std::string> erros;
    const std::unique_ptr<xmlSchemaValidCtxt, void (*)(xmlSchemaValidCtxtPtr)> contexto(
        xmlSchemaNewValidCtxt(esquema->second.get()), xmlSchemaFreeValidCtxt);
    if (!contexto)
        throw MockException("Não foi possível conferir o esquema.");
    xmlSchemaSetValidStructuredErrors(contexto.get(), Guardar, &erros);
    const int resultado = xmlSchemaValidateDoc(contexto.get(), xml.Documento());
    if (resultado < 0)
        throw MockException("Não foi possível conferir o esquema.");
    if (resultado > 0)
        throw EsquemaException(Juntar(erros));
}
