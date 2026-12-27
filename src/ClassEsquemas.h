#pragma once

#include "ClassXml.h"

#include <libxml/xmlschemas.h>

#include <filesystem>
#include <map>
#include <memory>
#include <string>

// Os esquemas oficiais das mensagens que o MockNFe recebe, lidos uma vez, sem usar a rede.
class ClassEsquemas
{
public:
    explicit ClassEsquemas(const std::filesystem::path &pasta);

    // A pasta "esquemas", ao lado do programa.
    static std::filesystem::path Pasta();

    // Lança EsquemaException com os campos errados. Sem o nome, o esquema é o do elemento raiz.
    void Conferir(const ClassXml &xml, const std::string &nome = "") const;

private:
    struct Liberar
    {
        void operator()(xmlSchemaPtr esquema) const { xmlSchemaFree(esquema); }
    };
    std::map<std::string, std::unique_ptr<xmlSchema, Liberar>> m_esquemas; // pelo nome, sem a versão
};
