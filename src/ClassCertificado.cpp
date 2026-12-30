#include "ClassCertificado.h"

#include "ClassException.h"
#include "Util.h"

#include <openssl/bio.h>
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/pkcs12.h>
#include <openssl/rand.h>
#include <openssl/rsa.h>
#include <openssl/x509v3.h>

#include <memory>

namespace fs = std::filesystem;

namespace
{
template <typename T, void (*F)(T *)> struct Liberar
{
    void operator()(T *p) const { F(p); }
};
void LiberarBio(BIO *bio)
{
    BIO_free_all(bio);
}
using Chave = std::unique_ptr<EVP_PKEY, Liberar<EVP_PKEY, EVP_PKEY_free>>;
using ContextoChave = std::unique_ptr<EVP_PKEY_CTX, Liberar<EVP_PKEY_CTX, EVP_PKEY_CTX_free>>;
using Certificado = std::unique_ptr<X509, Liberar<X509, X509_free>>;
using Extensao = std::unique_ptr<X509_EXTENSION, Liberar<X509_EXTENSION, X509_EXTENSION_free>>;
using Pkcs12 = std::unique_ptr<PKCS12, Liberar<PKCS12, PKCS12_free>>;
using Bio = std::unique_ptr<BIO, Liberar<BIO, LiberarBio>>;

void Exigir(bool certo)
{
    if (certo)
        return;
    char texto[256];
    ERR_error_string_n(ERR_get_error(), texto, sizeof(texto));
    throw MockException(std::string("Não foi possível criar o certificado de teste: ") + texto);
}

Chave CriarChave()
{
    ContextoChave contexto(EVP_PKEY_CTX_new_id(EVP_PKEY_RSA, nullptr));
    EVP_PKEY *chave = nullptr;
    Exigir(contexto && EVP_PKEY_keygen_init(contexto.get()) > 0 &&
           EVP_PKEY_CTX_set_rsa_keygen_bits(contexto.get(), 2048) > 0 && EVP_PKEY_keygen(contexto.get(), &chave) > 0);
    return Chave(chave);
}

// Certificado assinado por ele mesmo, que não pode assinar outros (CA:FALSE).
Certificado CriarCertificado(EVP_PKEY *chave, const std::string &nome, const std::string &uso, const std::string &nomes,
                             int inicio = -1, int fim = 365 * 5)
{
    Certificado certificado(X509_new());
    Exigir(certificado != nullptr);
    X509 *x = certificado.get();
    unsigned char serie[8];
    Exigir(RAND_bytes(serie, sizeof(serie)) == 1);
    serie[0] = static_cast<unsigned char>((serie[0] & 0x7F) | 0x01);
    std::unique_ptr<BIGNUM, Liberar<BIGNUM, BN_free>> numero(BN_bin2bn(serie, sizeof(serie), nullptr));
    Exigir(numero && BN_to_ASN1_INTEGER(numero.get(), X509_get_serialNumber(x)));
    Exigir(X509_set_version(x, 2) && X509_time_adj_ex(X509_getm_notBefore(x), inicio, 0, nullptr) &&
           X509_time_adj_ex(X509_getm_notAfter(x), fim, 0, nullptr) && X509_set_pubkey(x, chave));

    const std::unique_ptr<X509_NAME, Liberar<X509_NAME, X509_NAME_free>> dono(X509_NAME_new());
    Exigir(dono != nullptr);
    X509_NAME *sujeito = dono.get();
    const auto campo = [sujeito](const char *tipo, const std::string &valor) {
        Exigir(X509_NAME_add_entry_by_txt(sujeito, tipo, MBSTRING_UTF8, reinterpret_cast<const unsigned char *>(valor.c_str()),
                                          -1, -1, 0) == 1);
    };
    campo("C", "BR");
    campo("O", "MockNFe - somente testes");
    campo("CN", nome);
    Exigir(X509_set_subject_name(x, sujeito) == 1 && X509_set_issuer_name(x, sujeito) == 1);

    X509V3_CTX contexto;
    X509V3_set_ctx_nodb(&contexto);
    X509V3_set_ctx(&contexto, x, x, nullptr, nullptr, 0);
    const auto extensao = [x, &contexto](int nid, const std::string &valor) {
        Extensao ext(X509V3_EXT_conf_nid(nullptr, &contexto, nid, valor.c_str()));
        Exigir(ext && X509_add_ext(x, ext.get(), -1) == 1);
    };
    extensao(NID_basic_constraints, "critical,CA:FALSE");
    extensao(NID_key_usage, "critical,digitalSignature,nonRepudiation,keyEncipherment");
    extensao(NID_ext_key_usage, uso);
    extensao(NID_subject_alt_name, nomes);
    Exigir(X509_sign(x, chave, EVP_sha256()) > 0);
    return certificado;
}

std::string Conteudo(BIO *bio)
{
    char *dados = nullptr;
    const long tamanho = BIO_get_mem_data(bio, &dados);
    return std::string(dados, static_cast<size_t>(tamanho));
}

ClassCertificado::Teste ParaPem(X509 *certificado, EVP_PKEY *chave)
{
    Bio bioChave(BIO_new(BIO_s_mem()));
    Exigir(bioChave && PEM_write_bio_PrivateKey(bioChave.get(), chave, nullptr, nullptr, 0, nullptr, nullptr) == 1);
    Bio bioCertificado(BIO_new(BIO_s_mem()));
    Exigir(bioCertificado && PEM_write_bio_X509(bioCertificado.get(), certificado) == 1);
    return {Conteudo(bioCertificado.get()), Conteudo(bioChave.get())};
}

void GravarPar(const fs::path &arquivoCertificado, const fs::path &arquivoChave, X509 *certificado, EVP_PKEY *chave)
{
    const ClassCertificado::Teste pem = ParaPem(certificado, chave);
    Util::GravarArquivo(arquivoChave, pem.chave);
    Util::GravarArquivo(arquivoCertificado, pem.certificado);
}
}

ClassCertificado::ClassCertificado(const fs::path &pasta) : m_pasta(pasta) {}

ClassCertificado::Teste ClassCertificado::CriarTeste(const std::string &nome, const std::string &nomeAlternativo, int inicio,
                                                     int fim)
{
    const Chave chave = CriarChave();
    const bool comCampo = nomeAlternativo.find(';') != std::string::npos;
    const std::string nomes = nomeAlternativo.empty() ? "DNS:teste.invalid"
                                                      : "otherName:" + (comCampo ? "" : std::string("2.16.76.1.3.3;")) + nomeAlternativo;
    return ParaPem(CriarCertificado(chave.get(), nome, "clientAuth", nomes, inicio, fim).get(), chave.get());
}

bool ClassCertificado::Criar() const
{
    fs::create_directories(m_pasta);
    bool criou = false;
    if (!fs::exists(ServidorCertificado()) || !fs::exists(ServidorChave()))
    {
        const Chave chave = CriarChave();
        const Certificado certificado =
            CriarCertificado(chave.get(), "localhost", "serverAuth", "DNS:localhost,IP:127.0.0.1,IP:::1");
        GravarPar(ServidorCertificado(), ServidorChave(), certificado.get(), chave.get());
        criou = true;
    }
    if (!fs::exists(ClienteCertificado()) || !fs::exists(ClienteChave()) || !fs::exists(ClientePfx()))
    {
        const Chave chave = CriarChave();
        // O e-CNPJ traz o CNPJ no nome, depois dos dois-pontos, e neste campo da ICP-Brasil.
        const Certificado certificado =
            CriarCertificado(chave.get(), std::string("EMPRESA FICTICIA LTDA:") + CNPJ, "clientAuth",
                             std::string("otherName:2.16.76.1.3.3;UTF8:") + CNPJ);
        GravarPar(ClienteCertificado(), ClienteChave(), certificado.get(), chave.get());

        Pkcs12 pfx(PKCS12_create(SENHA_PFX, "Empresa ficticia", chave.get(), certificado.get(), nullptr, 0, 0, 0, 0, 0));
        Bio bio(BIO_new(BIO_s_mem()));
        Exigir(pfx && bio && i2d_PKCS12_bio(bio.get(), pfx.get()) == 1);
        Util::GravarArquivo(ClientePfx(), Conteudo(bio.get()));
        criou = true;
    }
    return criou;
}
