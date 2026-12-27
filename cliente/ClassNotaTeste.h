#pragma once

#include <string>

// Uma venda fictícia de R$ 100,00, com ICMS, PIS, COFINS, IBS e CBS. Ainda sem assinatura.
struct ClassNotaTeste
{
    std::string chave;
    std::string xml;

    // Com zero, o número é sorteado. O código sempre é, e por isso a chave nunca se repete. A emissão é em segundos a
    // partir de agora. Com tpEmis diferente de 1, leva a justificativa da contingência.
    static ClassNotaTeste Criar(int numero = 0, long long emissao = 0, const std::string &cnpj = "12345678000195",
                                int tpEmis = 1, const std::string &uf = "35");
    // Modelo 65, sem destinatário e ainda sem o QR Code, que depende da assinatura.
    static ClassNotaTeste CriarNfce(int numero = 0, long long emissao = 0, int tpEmis = 1, const std::string &uf = "35",
                                    const std::string &cnpj = "12345678000195");
};
