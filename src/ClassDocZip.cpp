#include "ClassDocZip.h"

#include "ClassException.h"
#include "ClassXml.h"
#include "Util.h"

#include <zlib.h>

namespace
{
const int GZIP = 15 + 16;                      // a maior janela, com o cabeçalho do gzip
const size_t TAMANHO_MAXIMO = 20 * 1024 * 1024; // de um documento aberto

std::string Compactar(const std::string &texto)
{
    z_stream fluxo{};
    if (deflateInit2(&fluxo, Z_DEFAULT_COMPRESSION, Z_DEFLATED, GZIP, 8, Z_DEFAULT_STRATEGY) != Z_OK)
        throw MockException("Não foi possível compactar o documento.");
    std::string saida(deflateBound(&fluxo, static_cast<uLong>(texto.size())), '\0');
    fluxo.next_in = reinterpret_cast<Bytef *>(const_cast<char *>(texto.data()));
    fluxo.avail_in = static_cast<uInt>(texto.size());
    fluxo.next_out = reinterpret_cast<Bytef *>(&saida[0]);
    fluxo.avail_out = static_cast<uInt>(saida.size());
    const int resultado = deflate(&fluxo, Z_FINISH);
    saida.resize(saida.size() - fluxo.avail_out);
    deflateEnd(&fluxo);
    if (resultado != Z_STREAM_END)
        throw MockException("Não foi possível compactar o documento.");
    return saida;
}

std::string Descompactar(const std::vector<unsigned char> &dados)
{
    z_stream fluxo{};
    if (dados.empty() || inflateInit2(&fluxo, GZIP) != Z_OK)
        throw MockException("Não foi possível abrir o docZip.");
    fluxo.next_in = const_cast<Bytef *>(dados.data());
    fluxo.avail_in = static_cast<uInt>(dados.size());
    std::string saida;
    int resultado = Z_OK;
    while (resultado == Z_OK && saida.size() < TAMANHO_MAXIMO)
    {
        char parte[16384];
        fluxo.next_out = reinterpret_cast<Bytef *>(parte);
        fluxo.avail_out = sizeof(parte);
        resultado = inflate(&fluxo, Z_NO_FLUSH);
        saida.append(parte, sizeof(parte) - fluxo.avail_out);
    }
    inflateEnd(&fluxo);
    if (resultado != Z_STREAM_END)
        throw MockException("Não foi possível abrir o docZip.");
    return saida;
}
}

std::string ClassDocZip::Montar(const DocumentoDfe &documento)
{
    const std::string dados = Compactar(documento.xml);
    return "<docZip NSU=\"" + documento.nsu + "\" schema=\"" + documento.esquema + "\">" +
           Util::Base64(reinterpret_cast<const unsigned char *>(dados.data()), dados.size()) + "</docZip>";
}

std::vector<DocumentoDfe> ClassDocZip::Ler(const std::string &resposta)
{
    std::vector<DocumentoDfe> documentos;
    for (const std::string &trecho : ClassXml::Trechos(resposta, "docZip"))
    {
        const ClassXml xml(trecho);
        documentos.push_back({ClassXml::Atributo(xml.Raiz(), "NSU"), ClassXml::Atributo(xml.Raiz(), "schema"),
                              Descompactar(Util::LerBase64(trecho.substr(trecho.find('>') + 1,
                                                                        trecho.rfind("</") - trecho.find('>') - 1)))});
    }
    return documentos;
}
