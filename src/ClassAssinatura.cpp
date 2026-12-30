#include "ClassAssinatura.h"

#include "ClassException.h"
#include "ClassXml.h"
#include "Util.h"

#include <openssl/bio.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/x509.h>

#include <cstdio>
#include <memory>
#include <vector>

namespace
{
void Exigir(bool certo)
{
    if (!certo)
        throw MockException("Não foi possível assinar a nota com o certificado de teste.");
}

std::vector<unsigned char> Sha1(const std::string &texto)
{
    unsigned char hash[EVP_MAX_MD_SIZE];
    unsigned int tamanho = 0;
    Exigir(EVP_Digest(texto.data(), texto.size(), hash, &tamanho, EVP_sha1(), nullptr) == 1);
    return std::vector<unsigned char>(hash, hash + tamanho);
}

std::string Resumo(const std::string &texto)
{
    const std::vector<unsigned char> hash = Sha1(texto);
    return Util::Base64(hash.data(), hash.size());
}

template <class Bytes> std::string Hexadecimal(const Bytes &bytes, const char *formato)
{
    std::string texto;
    for (const auto byte : bytes)
    {
        char par[4];
        std::snprintf(par, sizeof(par), formato, static_cast<unsigned>(static_cast<unsigned char>(byte)));
        texto += par;
    }
    return texto;
}

using ChaveRsa = std::unique_ptr<EVP_PKEY, void (*)(EVP_PKEY *)>;

ChaveRsa LerChave(const std::string &pemChave)
{
    const std::unique_ptr<BIO, int (*)(BIO *)> bio(BIO_new_mem_buf(pemChave.data(), static_cast<int>(pemChave.size())), BIO_free);
    Exigir(bio != nullptr);
    ChaveRsa chave(PEM_read_bio_PrivateKey(bio.get(), nullptr, nullptr, nullptr), EVP_PKEY_free);
    Exigir(chave != nullptr);
    return chave;
}

std::string AssinarRsa(const std::string &texto, EVP_PKEY *chave)
{
    std::unique_ptr<EVP_MD_CTX, void (*)(EVP_MD_CTX *)> contexto(EVP_MD_CTX_new(), EVP_MD_CTX_free);
    size_t tamanho = 0;
    Exigir(contexto && EVP_DigestSignInit(contexto.get(), nullptr, EVP_sha1(), nullptr, chave) == 1 &&
           EVP_DigestSignUpdate(contexto.get(), texto.data(), texto.size()) == 1 &&
           EVP_DigestSignFinal(contexto.get(), nullptr, &tamanho) == 1);
    std::vector<unsigned char> assinatura(tamanho);
    Exigir(EVP_DigestSignFinal(contexto.get(), assinatura.data(), &tamanho) == 1);
    return Util::Base64(assinatura.data(), tamanho);
}
}

std::string ClassAssinatura::Assinar(const std::string &original, const std::string &pemCertificado, const std::string &pemChave)
{
    using Bio = std::unique_ptr<BIO, int (*)(BIO *)>;
    const Bio bioCertificado(BIO_new_mem_buf(pemCertificado.data(), static_cast<int>(pemCertificado.size())), BIO_free);
    Exigir(bioCertificado != nullptr);
    const ChaveRsa rsa = LerChave(pemChave);
    const std::unique_ptr<X509, void (*)(X509 *)> x509(PEM_read_bio_X509(bioCertificado.get(), nullptr, nullptr, nullptr),
                                                      X509_free);
    Exigir(x509 != nullptr);
    unsigned char *der = nullptr;
    const int tamanhoDer = i2d_X509(x509.get(), &der);
    Exigir(tamanhoDer > 0);
    const std::string certificado64 = Util::Base64(der, static_cast<size_t>(tamanhoDer));
    OPENSSL_free(der);

    const ClassXml xml(original);
    const xmlNodePtr inf = xml.Raiz()->children; // infNFe, infEvento ou infInut
    const std::string id = ClassXml::Atributo(inf, "Id");
    const std::string ns = ClassXml::NS_ASSINATURA;
    const std::string info =
        "<SignedInfo><CanonicalizationMethod Algorithm=\"http://www.w3.org/TR/2001/REC-xml-c14n-20010315\"/>"
        "<SignatureMethod Algorithm=\"" + ns + "rsa-sha1\"/><Reference URI=\"#" + id + "\"><Transforms>"
        "<Transform Algorithm=\"" + ns + "enveloped-signature\"/>"
        "<Transform Algorithm=\"http://www.w3.org/TR/2001/REC-xml-c14n-20010315\"/></Transforms>"
        "<DigestMethod Algorithm=\"" + ns + "sha1\"/><DigestValue>" + Resumo(xml.Canonico(inf)) +
        "</DigestValue></Reference></SignedInfo>";
    // Na forma canônica, o SignedInfo leva o namespace que ele herda do Signature.
    const ClassXml documento("<Signature xmlns=\"" + ns + "\">" + info + "</Signature>");
    const std::string valor = AssinarRsa(documento.Canonico(ClassXml::Filho(documento.Raiz(), "SignedInfo")), rsa.get());

    const std::string assinatura = "<Signature xmlns=\"" + ns + "\">" + info + "<SignatureValue>" + valor +
                                   "</SignatureValue><KeyInfo><X509Data><X509Certificate>" + certificado64 +
                                   "</X509Certificate></X509Data></KeyInfo></Signature>";
    std::string assinada = original;
    assinada.insert(assinada.rfind("</"), assinatura);
    return assinada;
}

bool ClassAssinatura::DigestConfere(const std::string &assinada)
{
    const ClassXml xml(assinada);
    return ClassXml::Valor(xml.Raiz(), "Signature/SignedInfo/Reference/DigestValue") == Resumo(xml.Canonico(xml.Raiz()->children));
}

std::string ClassAssinatura::QrCode(const std::string &assinada, int versao, const std::string &pemChave, int idCsc,
                                    const std::string &csc)
{
    const ClassXml xml(assinada);
    const auto valor = [&xml](const std::string &campo) { return ClassXml::Valor(xml.Raiz(), campo); };
    std::string texto = ClassXml::Atributo(ClassXml::Filho(xml.Raiz(), "infNFe"), "Id").substr(3) + "|" +
                        std::to_string(versao) + "|" + valor("infNFe/ide/tpAmb");
    const bool contingencia = valor("infNFe/ide/tpEmis") == "9";
    if (contingencia)
        texto += "|" + valor("infNFe/ide/dhEmi").substr(8, 2) + "|" + valor("infNFe/total/ICMSTot/vNF");
    if (versao == 2)
    {
        if (contingencia)
            texto += "|" + Hexadecimal(valor("Signature/SignedInfo/Reference/DigestValue"), "%02x");
        texto += "|" + std::to_string(idCsc);
        texto += "|" + Hexadecimal(Sha1(texto + csc), "%02X");
    }
    else if (contingencia)
    {
        const std::string cnpj = valor("infNFe/dest/CNPJ");
        const std::string cpf = valor("infNFe/dest/CPF");
        const bool estrangeiro = !valor("infNFe/dest/idEstrangeiro").empty();
        texto += std::string("|") + (!cnpj.empty() ? "1" : !cpf.empty() ? "2" : estrangeiro ? "3" : "") + "|" + cnpj + cpf;
        texto += "|" + AssinarRsa(texto, LerChave(pemChave).get());
    }
    return "https://www.homologacao.nfce.fazenda.sp.gov.br/qrcode?p=" + texto;
}

std::string ClassAssinatura::IncluirQrCode(const std::string &assinada, const std::string &qrCode)
{
    std::string nota = assinada;
    nota.insert(nota.rfind("<Signature "), "<infNFeSupl><qrCode>" + Util::EscaparXml(qrCode) +
                                               "</qrCode><urlChave>https://www.homologacao.nfce.fazenda.sp.gov.br/consulta"
                                               "</urlChave></infNFeSupl>");
    return nota;
}
