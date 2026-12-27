#pragma once

#include <libxml/tree.h>

#include <memory>
#include <string>
#include <vector>

// Leitura de um documento XML com a libxml2, sem acesso à rede e sem DTD.
class ClassXml
{
public:
    static constexpr const char *NS_NFE = "http://www.portalfiscal.inf.br/nfe";
    static constexpr const char *NS_ASSINATURA = "http://www.w3.org/2000/09/xmldsig#";

    explicit ClassXml(const std::string &xml);

    xmlDocPtr Documento() const { return m_doc.get(); }
    xmlNodePtr Raiz() const;

    static std::string Nome(xmlNodePtr no);
    static std::string Namespace(xmlNodePtr no);
    // Primeiro filho com o nome, em qualquer namespace, ou nullptr.
    static xmlNodePtr Filho(xmlNodePtr pai, const std::string &nome);
    static std::vector<xmlNodePtr> Filhos(xmlNodePtr pai, const std::string &nome);
    // Desce pelos nomes, separados por "/". Devolve nullptr se algum não existir.
    static xmlNodePtr Procurar(xmlNodePtr pai, const std::string &caminho);
    // Texto do elemento, ou vazio se ele não existir.
    static std::string Valor(xmlNodePtr pai, const std::string &caminho);
    static std::string Atributo(xmlNodePtr no, const std::string &nome);

    // Se algum elemento usa prefixo, como em <nfe:NFe>.
    static bool TemPrefixo(xmlNodePtr no);
    // Se há espaço ou quebra de linha entre as tags.
    static bool TemEspacos(xmlNodePtr no);

    // Forma canônica (C14N 1.0 inclusiva, sem comentários) de um elemento.
    std::string Canonico(xmlNodePtr no) const;

    // Trechos do texto original, de "<nome" até "</nome>". Não passam pela libxml2: o XML
    // assinado precisa ficar idêntico ao recebido, byte por byte.
    static std::vector<std::string> Trechos(const std::string &xml, const std::string &nome);

    // O XML com quebras e recuos, só para mostrar. Lança exception se não for XML.
    static std::string Formatar(const std::string &xml);

private:
    struct Liberar
    {
        void operator()(xmlDocPtr doc) const { xmlFreeDoc(doc); }
    };
    std::unique_ptr<xmlDoc, Liberar> m_doc;
};
