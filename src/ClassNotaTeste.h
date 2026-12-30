#pragma once

#include <string>
#include <vector>

// Uma venda fictícia, com ICMS, PIS, COFINS, IBS e CBS. Ainda sem assinatura.
struct ClassNotaTeste
{
    std::string chave;
    std::string xml;

    struct Dados
    {
        int numero = 0;        // com zero, é sorteado. O código sempre é, e por isso a chave nunca se repete
        long long emissao = 0; // em segundos a partir de agora
        std::string cnpj = "12345678000195";
        std::string nome = "EMPRESA FICTICIA LTDA";
        int tpEmis = 1; // diferente de 1, leva a justificativa da contingência
        std::string uf = "35";
        long long centavos = 10000;
        std::string destinatario = "11144477735"; // CNPJ ou CPF, só na NF-e
        std::string transportador;                // CNPJ ou CPF, ou vazio
        std::vector<std::string> autorizados;     // do autXML
        bool nfce = false;                        // modelo 65, sem destinatário e ainda sem o QR Code, que depende da assinatura
    };
    static ClassNotaTeste Montar(const Dados &dados);

    static ClassNotaTeste Criar(int numero = 0, long long emissao = 0, const std::string &cnpj = "12345678000195",
                                int tpEmis = 1, const std::string &uf = "35");
    static ClassNotaTeste CriarNfce(int numero = 0, long long emissao = 0, int tpEmis = 1, const std::string &uf = "35",
                                    const std::string &cnpj = "12345678000195");

    // O pedido de autorização, com as notas já assinadas.
    static std::string Envio(const std::vector<std::string> &notas, bool sincrono);
};
