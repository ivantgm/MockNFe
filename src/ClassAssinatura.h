#pragma once

#include <string>

namespace ClassAssinatura
{
// Assina uma NFe, um evento ou uma inutNFe no padrão da NF-e: RSA com SHA-1, C14N, sobre o
// primeiro elemento. O xml precisa ter o seu namespace e não ter espaços entre os elementos. O certificado e a chave são os textos deles, em PEM.
std::string Assinar(const std::string &original, const std::string &pemCertificado, const std::string &pemChave);

// Se o DigestValue é o do primeiro elemento, como em uma nota que foi baixada.
bool DigestConfere(const std::string &assinada);

// O QR Code da NFC-e já assinada, nas versões 2, que usa o CSC, e 3, que usa a chave do certificado.
std::string QrCode(const std::string &assinada, int versao, const std::string &pemChave, int idCsc, const std::string &csc);
// Põe o QR Code na nota. Ele fica fora do infNFe, e a assinatura continua valendo.
std::string IncluirQrCode(const std::string &assinada, const std::string &qrCode);
}
