#pragma once

#include "ClassXml.h"

#include <string>

struct x509_st; // o X509 da OpenSSL

// De quem é o certificado que o cliente usou na conexão.
struct DonoCertificado
{
    bool existe = false;
    std::string cnpj;
    std::string cpf; // só do e-CPF: no e-CNPJ, o CPF do responsável não conta
};

// Conferências de uma nota, ou outro XML assinado, que já passou pelo esquema. Cada uma lança RejeicaoException com o
// código da Sefaz. A nota é o texto original dela, porque a assinatura vale byte por byte.
namespace ClassConferencia
{
// 298, 290, 291 e 297 e, se conferirCnpj, 292 e 213.
// O elemento é o que foi assinado, como infNFe, e o emitente, o CNPJ de quem assinou, ou vazio.
void Assinatura(const ClassXml &documento, const std::string &elemento, const std::string &emitente, bool conferirCnpj);
// O certificado pode ser nulo.
DonoCertificado Dono(x509_st *certificado);
// 502 e 253.
void Chave(const ClassXml &nota);
// 703 e 228.
void Emissao(const ClassXml &nota);
// 598.
void Destinatario(const ClassXml &nota);
// As regras próprias da NFC-e: 704 a 707, 709, 715 a 717, 729, 742, 753, 760, 789 e 373.
void Nfce(const ClassXml &nota);
// 865, só na NFC-e, 866 e 869.
void Pagamento(const ClassXml &nota);
// 394, 397, 398 e 399 e, na versão 2, 444, 462 e 464, ou, na 3, 583. O endereço do site não é conferido. A assinatura da
// nota já precisa ter sido conferida: a do QR Code usa o mesmo certificado.
void QrCode(const ClassXml &nota, int idCsc, const std::string &csc);
}
