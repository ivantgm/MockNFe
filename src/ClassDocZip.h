#pragma once

#include <string>
#include <vector>

// Um documento da distribuição, como vai no docZip.
struct DocumentoDfe
{
    std::string nsu;     // com 15 números
    std::string esquema; // como resNFe_v1.01.xsd
    std::string xml;
};

// O docZip da distribuição: o XML compactado com gzip, em Base64.
namespace ClassDocZip
{
std::string Montar(const DocumentoDfe &documento);
// Os documentos de uma resposta, com ou sem o envelope SOAP, já abertos.
std::vector<DocumentoDfe> Ler(const std::string &resposta);
}
