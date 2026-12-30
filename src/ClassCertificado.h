#pragma once

#include <filesystem>
#include <string>

// Certificados fictícios de teste, criados na primeira execução.
class ClassCertificado
{
public:
    static constexpr const char *CNPJ = "12345678000195";
    static constexpr const char *SENHA_PFX = "1234";

    explicit ClassCertificado(const std::filesystem::path &pasta);

    // Para o MockNFeCliente assinar notas que precisam ser rejeitadas. Só fica na memória, em PEM.
    struct Teste
    {
        std::string certificado;
        std::string chave;
    };
    // nomeAlternativo é o CNPJ do campo da ICP-Brasil, como "UTF8:12345678000195", outro campo, como
    // "2.16.76.1.3.1;UTF8:...", ou vazio. O período é
    // em dias a partir de hoje.
    static Teste CriarTeste(const std::string &nome, const std::string &nomeAlternativo, int inicio = -1, int fim = 365);

    // Cria os que ainda não existem. Devolve true se criou algum.
    bool Criar() const;

    std::filesystem::path ServidorCertificado() const { return m_pasta / "servidor.crt"; }
    std::filesystem::path ServidorChave() const { return m_pasta / "servidor.key"; }
    std::filesystem::path ClienteCertificado() const { return m_pasta / "cliente.crt"; }
    std::filesystem::path ClienteChave() const { return m_pasta / "cliente.key"; }
    std::filesystem::path ClientePfx() const { return m_pasta / "cliente.pfx"; }

private:
    std::filesystem::path m_pasta;
};
