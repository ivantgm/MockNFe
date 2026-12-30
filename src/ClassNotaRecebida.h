#pragma once

#include "ClassNotaTeste.h"

// Notas de um fornecedor fictício para uma empresa, para testar o recebimento. Ele tem CNPJ e certificado próprios, que
// só ficam na memória.
namespace ClassNotaRecebida
{
constexpr const char *FORNECEDOR = "98765432000198";
constexpr const char *OUTRO_FORNECEDOR = "22233344000183"; // quando a empresa é o próprio FORNECEDOR
constexpr int QUANTIDADE_MAXIMA = 100;
constexpr long long CENTAVOS_MAXIMO = 999999999; // R$ 9.999.999,99

// Tira os sinais, como em 12.345.678/0001-95. Lança MockException se não for um CNPJ nem um CPF.
std::string LerDocumento(const std::string &texto);
// Um valor como "1.234,56", "1234.56" ou "1234", em centavos. Lança MockException se não for.
long long LerValor(const std::string &texto);

// Nova, já assinada, com o número e o código sorteados.
ClassNotaTeste Criar(const std::string &destinatario, long long centavos);
}
