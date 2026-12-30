#include "ClassConferencia.h"

#include "ClassException.h"
#include "Util.h"

#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/x509v3.h>

#include <ctime>
#include <memory>
#include <vector>

namespace
{
const char *const C14N = "http://www.w3.org/TR/2001/REC-xml-c14n-20010315";
const char *const OID_CNPJ = "2.16.76.1.3.3"; // campo da ICP-Brasil com o CNPJ da empresa
const char *const OID_CPF = "2.16.76.1.3.1";  // e com os dados da pessoa, no e-CPF
const char *const NOME_HOMOLOGACAO = "NF-E EMITIDA EM AMBIENTE DE HOMOLOGACAO - SEM VALOR FISCAL";

using Bytes = std::vector<unsigned char>;
using Certificado = std::unique_ptr<X509, void (*)(X509 *)>;
using ChavePublica = std::unique_ptr<EVP_PKEY, void (*)(EVP_PKEY *)>;

std::string Zeros(const std::string &numero, size_t tamanho)
{
    return numero.size() < tamanho ? std::string(tamanho - numero.size(), '0') + numero : numero;
}

Bytes Sha1(const std::string &texto)
{
    Bytes hash(EVP_MAX_MD_SIZE);
    unsigned int tamanho = 0;
    if (EVP_Digest(texto.data(), texto.size(), hash.data(), &tamanho, EVP_sha1(), nullptr) != 1)
        throw MockException("Não foi possível calcular o resumo SHA-1.");
    hash.resize(tamanho);
    return hash;
}

// Os erros da OpenSSL ficam em uma fila da thread, que também atende as conexões.
struct LimparErros
{
    ~LimparErros() { ERR_clear_error(); }
};

// O certificado do Signature, ou nulo, se não der para ler.
Certificado LerCertificado(xmlNodePtr assinatura)
{
    const Bytes der = Util::LerBase64(ClassXml::Valor(assinatura, "KeyInfo/X509Data/X509Certificate"));
    const unsigned char *inicio = der.data();
    return Certificado(der.empty() ? nullptr : d2i_X509(nullptr, &inicio, static_cast<long>(der.size())), X509_free);
}

// Um valor do esquema, com dois decimais ou nenhum, em centavos.
long long Centavos(const std::string &valor)
{
    const size_t ponto = valor.find('.');
    return std::stoll(valor.substr(0, ponto)) * 100 + (ponto == std::string::npos ? 0 : std::stoll(valor.substr(ponto + 1)));
}

std::string Hexadecimal(const Bytes &bytes)
{
    const char *const algarismos = "0123456789abcdef";
    std::string texto;
    for (const unsigned char byte : bytes)
    {
        texto += algarismos[byte / 16];
        texto += algarismos[byte % 16];
    }
    return texto;
}

bool AssinaturaCerta(const std::string &texto, const Bytes &assinatura, EVP_PKEY *chave)
{
    const std::unique_ptr<EVP_MD_CTX, void (*)(EVP_MD_CTX *)> contexto(EVP_MD_CTX_new(), EVP_MD_CTX_free);
    if (!contexto || EVP_DigestVerifyInit(contexto.get(), nullptr, EVP_sha1(), nullptr, chave) != 1 ||
        EVP_DigestVerifyUpdate(contexto.get(), texto.data(), texto.size()) != 1)
        throw MockException("Não foi possível conferir a assinatura.");
    return EVP_DigestVerifyFinal(contexto.get(), assinatura.data(), assinatura.size()) == 1;
}

std::string TextoAsn1(const ASN1_STRING *valor)
{
    unsigned char *utf8 = nullptr;
    const int tamanho = ASN1_STRING_to_UTF8(&utf8, valor);
    if (tamanho >= 0)
    {
        const std::string texto(reinterpret_cast<const char *>(utf8), static_cast<size_t>(tamanho));
        OPENSSL_free(utf8);
        return texto;
    }
    // OCTET STRING, que a ICP-Brasil também permite, não é um tipo de texto.
    return std::string(reinterpret_cast<const char *>(ASN1_STRING_get0_data(valor)),
                       static_cast<size_t>(ASN1_STRING_length(valor)));
}

// O CNPJ e o CPF dos campos da ICP-Brasil ou, sem eles, o que vem depois dos dois-pontos no nome.
DonoCertificado LerDono(X509 *certificado)
{
    DonoCertificado leitura;
    leitura.existe = true;
    const std::unique_ptr<GENERAL_NAMES, void (*)(GENERAL_NAMES *)> nomes(
        static_cast<GENERAL_NAMES *>(X509_get_ext_d2i(certificado, NID_subject_alt_name, nullptr, nullptr)),
        GENERAL_NAMES_free);
    for (int i = 0; nomes && i < sk_GENERAL_NAME_num(nomes.get()); ++i)
    {
        const GENERAL_NAME *nome = sk_GENERAL_NAME_value(nomes.get(), i);
        if (nome->type != GEN_OTHERNAME)
            continue;
        char oid[64];
        OBJ_obj2txt(oid, sizeof(oid), nome->d.otherName->type_id, 1);
        const ASN1_TYPE *valor = nome->d.otherName->value;
        const bool texto = valor && valor->type != V_ASN1_NULL && valor->type != V_ASN1_BOOLEAN &&
                           valor->type != V_ASN1_OBJECT && valor->type != V_ASN1_SEQUENCE && valor->type != V_ASN1_SET;
        if (!texto)
            continue;
        const std::string conteudo = TextoAsn1(valor->value.asn1_string);
        if (std::string(oid) == OID_CNPJ && leitura.cnpj.empty() && Util::FormatoCnpj(Util::Aparar(conteudo)))
            leitura.cnpj = Util::Aparar(conteudo);
        // Primeiro vem a data de nascimento, com oito números.
        if (std::string(oid) == OID_CPF && conteudo.size() >= 19 && Util::CpfValido(conteudo.substr(8, 11)))
            leitura.cpf = conteudo.substr(8, 11);
    }

    const X509_NAME *dono = X509_get_subject_name(certificado);
    for (int i = -1; (i = X509_NAME_get_index_by_NID(const_cast<X509_NAME *>(dono), NID_commonName, i)) >= 0;)
    {
        const std::string nome = TextoAsn1(X509_NAME_ENTRY_get_data(X509_NAME_get_entry(dono, i)));
        const size_t sinal = nome.rfind(':');
        const std::string numero = sinal == std::string::npos ? "" : Util::Aparar(nome.substr(sinal + 1));
        if (leitura.cnpj.empty() && Util::FormatoCnpj(numero))
            leitura.cnpj = numero;
        if (leitura.cpf.empty() && Util::CpfValido(numero))
            leitura.cpf = numero;
    }
    if (!leitura.cnpj.empty())
        leitura.cpf.clear();
    return leitura;
}

std::string Valor(const ClassXml &nota, const std::string &caminho)
{
    return ClassXml::Valor(nota.Raiz(), caminho);
}
}

void ClassConferencia::Assinatura(const ClassXml &documento, const std::string &elemento, const std::string &emitente,
                                  bool conferirCnpj)
{
    const xmlNodePtr inf = ClassXml::Filho(documento.Raiz(), elemento);
    const xmlNodePtr assinatura = ClassXml::Filho(documento.Raiz(), "Signature");
    const xmlNodePtr info = ClassXml::Filho(assinatura, "SignedInfo");
    const xmlNodePtr referencia = ClassXml::Filho(info, "Reference");
    const std::string ns = ClassXml::NS_ASSINATURA;

    const auto exigir = [](const std::string &nome, const std::string &valor, const std::string &esperado) {
        if (valor != esperado)
            throw RejeicaoException(298, "Rejeição: Assinatura difere do padrão do Sistema",
                                    nome + ": " + (valor.empty() ? "vazio" : valor) + ", e devia ser " + esperado);
    };
    const auto algoritmo = [](xmlNodePtr pai, const std::string &nome) {
        return ClassXml::Atributo(ClassXml::Filho(pai, nome), "Algorithm");
    };
    exigir("Reference", ClassXml::Atributo(referencia, "URI"), "#" + ClassXml::Atributo(inf, "Id"));
    exigir("CanonicalizationMethod", algoritmo(info, "CanonicalizationMethod"), C14N);
    exigir("SignatureMethod", algoritmo(info, "SignatureMethod"), ns + "rsa-sha1");
    exigir("DigestMethod", algoritmo(referencia, "DigestMethod"), ns + "sha1");
    const auto transforms = ClassXml::Filhos(ClassXml::Filho(referencia, "Transforms"), "Transform");
    exigir("Quantidade de Transform", std::to_string(transforms.size()), "2");
    exigir("Primeiro Transform", ClassXml::Atributo(transforms[0], "Algorithm"), ns + "enveloped-signature");
    exigir("Segundo Transform", ClassXml::Atributo(transforms[1], "Algorithm"), C14N);

    const LimparErros limpar;
    const Certificado certificado = LerCertificado(assinatura);
    const ChavePublica chave(certificado ? X509_get_pubkey(certificado.get()) : nullptr, EVP_PKEY_free);
    if (!chave || EVP_PKEY_base_id(chave.get()) != EVP_PKEY_RSA)
        throw RejeicaoException(290, "Rejeição: Certificado Assinatura inválido");
    if (X509_cmp_current_time(X509_get0_notBefore(certificado.get())) >= 0)
        throw RejeicaoException(291, "Rejeição: Certificado Assinatura Data Validade", "ainda não vale");
    if (X509_cmp_current_time(X509_get0_notAfter(certificado.get())) <= 0)
        throw RejeicaoException(291, "Rejeição: Certificado Assinatura Data Validade", "vencido");

    if (Util::LerBase64(ClassXml::Valor(referencia, "DigestValue")) != Sha1(documento.Canonico(inf)))
        throw RejeicaoException(297, "Rejeição: Assinatura difere do calculado",
                                "DigestValue: o XML mudou depois de assinado");
    if (!AssinaturaCerta(documento.Canonico(info), Util::LerBase64(ClassXml::Valor(assinatura, "SignatureValue")), chave.get()))
        throw RejeicaoException(297, "Rejeição: Assinatura difere do calculado", "SignatureValue");

    if (!conferirCnpj || emitente.empty()) // o emitente com CPF não usa um e-CNPJ
        return;
    const std::string cnpj = LerDono(certificado.get()).cnpj;
    if (cnpj.empty())
        throw RejeicaoException(292, "Rejeição: Certificado Assinatura sem CNPJ");
    if (cnpj.substr(0, 8) != emitente.substr(0, 8))
        throw RejeicaoException(213, "Rejeição: CNPJ-Base do Emitente difere do CNPJ-Base do Certificado Digital",
                                "emitente " + emitente + ", certificado " + cnpj);
}

DonoCertificado ClassConferencia::Dono(x509_st *certificado)
{
    const LimparErros limpar;
    return certificado ? LerDono(certificado) : DonoCertificado();
}

void ClassConferencia::Chave(const ClassXml &nota)
{
    const std::string chave = ClassXml::Atributo(ClassXml::Filho(nota.Raiz(), "infNFe"), "Id").substr(3);
    const auto ide = [&nota](const std::string &campo) { return Valor(nota, "infNFe/ide/" + campo); };
    const std::string cnpj = Valor(nota, "infNFe/emit/CNPJ");
    const std::string emissao = ide("dhEmi");
    const std::string esperada = ide("cUF") + emissao.substr(2, 2) + emissao.substr(5, 2) +
                                 Zeros(cnpj.empty() ? Valor(nota, "infNFe/emit/CPF") : cnpj, 14) + ide("mod") +
                                 Zeros(ide("serie"), 3) + Zeros(ide("nNF"), 9) + ide("tpEmis") + ide("cNF");
    if (chave.substr(0, 43) != esperada)
        throw RejeicaoException(502,
                                "Rejeição: Erro na Chave de Acesso - Campo Id não corresponde à concatenação dos campos "
                                "correspondentes",
                                "pelos campos, seria " + esperada + Util::DigitoChave(esperada));
    const std::string digito(1, Util::DigitoChave(esperada));
    if (chave.substr(43) != digito || ide("cDV") != digito)
        throw RejeicaoException(253, "Rejeição: Digito Verificador da chave de acesso composta inválida",
                                "o dígito certo é " + digito);
}

void ClassConferencia::Emissao(const ClassXml &nota)
{
    const long long emissao = Util::Instante(Valor(nota, "infNFe/ide/dhEmi"));
    const long long agora = static_cast<long long>(std::time(nullptr));
    if (emissao > agora + 5 * 60)
        throw RejeicaoException(703, "Rejeição: Data-Hora de Emissão posterior ao horário de recebimento");
    if (emissao < agora - 30LL * 24 * 60 * 60)
        throw RejeicaoException(228, "Rejeição: Data de Emissão muito atrasada");
}

void ClassConferencia::Destinatario(const ClassXml &nota)
{
    const xmlNodePtr nome = ClassXml::Procurar(nota.Raiz(), "infNFe/dest/xNome");
    if (nome && Valor(nota, "infNFe/dest/xNome") != NOME_HOMOLOGACAO)
        throw RejeicaoException(598, std::string("Rejeição: NF-e emitida em ambiente de homologação com Razão Social do "
                                                 "destinatário diferente de ") +
                                         NOME_HOMOLOGACAO);
}

void ClassConferencia::Nfce(const ClassXml &nota)
{
    const auto valor = [&nota](const std::string &campo) { return Valor(nota, "infNFe/" + campo); };
    const auto existe = [&nota](const std::string &campo) {
        return ClassXml::Procurar(nota.Raiz(), "infNFe/" + campo) != nullptr;
    };
    const auto rejeitar = [](bool errado, int codigo, const std::string &motivo) {
        if (errado)
            throw RejeicaoException(codigo, "Rejeição: " + motivo);
    };
    const long long atraso = static_cast<long long>(std::time(nullptr)) - Util::Instante(valor("ide/dhEmi"));
    rejeitar(valor("ide/tpEmis") == "1" && atraso > 5 * 60, 704, "NFC-e com Data-Hora de emissão atrasada");
    rejeitar(existe("ide/dhSaiEnt"), 705, "NFC-e com data de entrada/saída");
    rejeitar(valor("ide/tpNF") == "0", 706, "NFC-e para operação de entrada");
    rejeitar(valor("ide/idDest") != "1", 707, "NFC-e para operação interestadual ou com o exterior");
    const std::string impressao = valor("ide/tpImp");
    rejeitar(impressao != "4" && impressao != "5", 709, "NFC-e com formato de DANFE inválido");
    rejeitar(valor("ide/finNFe") != "1", 715, "NFC-e com finalidade inválida");
    rejeitar(valor("ide/indFinal") != "1", 716, "NFC-e em operação não destinada a consumidor final");
    const std::string presenca = valor("ide/indPres");
    rejeitar(presenca != "1" && presenca != "4" && presenca != "5", 717, "NFC-e em operação não presencial");
    rejeitar(existe("dest/indIEDest") && valor("dest/indIEDest") != "9", 789, "NFC-e para destinatário contribuinte de ICMS");
    rejeitar(existe("dest/IE"), 729, "NFC-e com informação da IE do destinatário");
    const std::vector<xmlNodePtr> itens = ClassXml::Filhos(ClassXml::Filho(nota.Raiz(), "infNFe"), "det");
    for (const xmlNodePtr item : itens)
        rejeitar(ClassXml::Procurar(item, "imposto/IPI") != nullptr, 742, "NFC-e com grupo do IPI");
    rejeitar(valor("transp/modFrete") != "9" && presenca != "4", 753, "NFC-e com Frete");
    rejeitar(existe("cobr"), 760, "NFC-e com dados de cobrança (Fatura, Duplicata)");
    const std::string produto = "NOTA FISCAL EMITIDA EM AMBIENTE DE HOMOLOGACAO - SEM VALOR FISCAL";
    rejeitar(ClassXml::Valor(itens.at(0), "prod/xProd") != produto, 373, "Descricao do primeiro item diferente de " + produto);
}

void ClassConferencia::Pagamento(const ClassXml &nota)
{
    const xmlNodePtr grupo = ClassXml::Procurar(nota.Raiz(), "infNFe/pag");
    long long pago = 0;
    bool semPagamento = false;
    for (const xmlNodePtr item : ClassXml::Filhos(grupo, "detPag"))
    {
        pago += Centavos(ClassXml::Valor(item, "vPag"));
        const std::string forma = ClassXml::Valor(item, "tPag");
        semPagamento = semPagamento || forma == "90" || forma == "91"; // 91 é o pagamento posterior
    }
    // O vNFTot soma os impostos por fora: IBS, CBS e IS.
    const std::string completo = Valor(nota, "infNFe/total/vNFTot");
    const std::string valor = completo.empty() ? Valor(nota, "infNFe/total/ICMSTot/vNF") : completo;
    const long long total = Centavos(valor);
    const std::string troco = ClassXml::Valor(grupo, "vTroco");

    // As finalidades 3 e 4, em que o 865 também não vale, a NFC-e já não aceita.
    if (Valor(nota, "infNFe/ide/mod") == "65" && !semPagamento && pago < total)
        throw RejeicaoException(865, "Rejeição: Total dos pagamentos menor que o total da nota", "o total é " + valor);
    const std::string paulista = "35"; // São Paulo não aplica o 866
    if (troco.empty() && pago > total && Valor(nota, "infNFe/ide/cUF") != paulista)
        throw RejeicaoException(866, "Rejeição: Ausência de troco quando o valor dos pagamentos informados for maior que o "
                                     "total da nota", "o total é " + valor);
    if (!troco.empty() && Centavos(troco) != pago - total)
        throw RejeicaoException(869, "Rejeição: Valor do troco incorreto", "o total é " + valor);
}

void ClassConferencia::QrCode(const ClassXml &nota, int idCsc, const std::string &csc)
{
    const std::string qrCode = Valor(nota, "infNFeSupl/qrCode");
    if (qrCode.empty())
        throw RejeicaoException(394, "Rejeição: Nota Fiscal sem a informação do QR-Code");
    // O esquema já conferiu quantos parâmetros há e o formato de cada um. Ele ainda aceita a versão 1, sem o ?p=.
    const size_t inicio = qrCode.rfind("?p=");
    const std::string texto = inicio == std::string::npos ? "" : qrCode.substr(inicio + 3);
    std::vector<std::string> partes(1);
    for (const char letra : texto)
    {
        if (letra == '|')
            partes.emplace_back();
        else
            partes.back() += letra;
    }
    if (partes.size() < 3 || (partes[1] != "2" && partes[1] != "3"))
        throw RejeicaoException(398, "Rejeição: Parâmetro nVersao do QR-Code difere do previsto", "são aceitas a 2 e a 3");
    if (partes[1] == "2" && !Valor(nota, "infNFe/emit/CPF").empty())
        throw RejeicaoException(444, "Rejeição: NFC-e com qrCode na versão 2 para Pessoa Física");

    const auto comparar = [](const std::string &campo, bool igual, const std::string &esperado) {
        if (!igual)
            throw RejeicaoException(397, "Rejeição: Parâmetro do QR-Code divergente da Nota Fiscal (" + campo + ")",
                                    "o da nota é " + (esperado.empty() ? "vazio" : esperado));
    };
    const std::string chave = ClassXml::Atributo(ClassXml::Filho(nota.Raiz(), "infNFe"), "Id").substr(3);
    const std::string ambiente = Valor(nota, "infNFe/ide/tpAmb");
    comparar("chAcesso", partes[0] == chave, chave);
    comparar("tpAmb", partes[2] == ambiente, ambiente);
    // A chave tem a forma de emissão: sendo a mesma, o esquema garante os parâmetros da contingência.
    if (Valor(nota, "infNFe/ide/tpEmis") == "9")
    {
        const std::string dia = Valor(nota, "infNFe/ide/dhEmi").substr(8, 2);
        const std::string total = Valor(nota, "infNFe/total/ICMSTot/vNF");
        comparar("dhEmi", partes[3] == dia, dia);
        comparar("vNF", Centavos(partes[4]) == Centavos(total), total);
        if (partes[1] == "2")
        {
            const std::string digest = Valor(nota, "Signature/SignedInfo/Reference/DigestValue");
            const std::string esperado = Hexadecimal(Bytes(digest.begin(), digest.end()));
            comparar("digVal", Util::Minusculas(partes[5]) == esperado, esperado);
        }
        else
        {
            const std::string cnpj = Valor(nota, "infNFe/dest/CNPJ");
            const std::string cpf = Valor(nota, "infNFe/dest/CPF");
            const bool estrangeiro = !Valor(nota, "infNFe/dest/idEstrangeiro").empty();
            const std::string tipo = !cnpj.empty() ? "1" : !cpf.empty() ? "2" : estrangeiro ? "3" : "";
            if (tipo.empty() && !(partes[5] + partes[6]).empty())
                throw RejeicaoException(399, "Rejeição: Parâmetro de Identificação do destinatário no QR-Code para Nota Fiscal "
                                             "sem identificação do destinatário");
            comparar("tp_idDest", partes[5] == tipo, tipo);
            comparar("cDest", partes[6] == cnpj + cpf, cnpj + cpf);

            const LimparErros limpar;
            const Certificado certificado = LerCertificado(ClassXml::Filho(nota.Raiz(), "Signature"));
            const ChavePublica publica(certificado ? X509_get_pubkey(certificado.get()) : nullptr, EVP_PKEY_free);
            if (!publica || !AssinaturaCerta(texto.substr(0, texto.rfind('|')), Util::LerBase64(partes[7]), publica.get()))
                throw RejeicaoException(583, "Rejeição: Valor da assinatura do qrCode difere do valor calculado");
        }
    }
    if (partes[1] != "2")
        return;
    const std::string &hash = partes.back();
    if (partes[partes.size() - 2] != std::to_string(idCsc))
        throw RejeicaoException(462, "Rejeição: Código Identificador do CSC no QR-Code não cadastrado na SEFAZ",
                                "no MockNFe, é " + std::to_string(idCsc));
    if (Util::Minusculas(hash) != Hexadecimal(Sha1(texto.substr(0, texto.rfind('|')) + csc)))
        throw RejeicaoException(464, "Rejeição: Código de Hash no QR-Code difere do calculado",
                                "confira se o CSC é o mesmo do MockNFe");
}
