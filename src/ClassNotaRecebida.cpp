#include "ClassNotaRecebida.h"

#include "ClassAssinatura.h"
#include "ClassCertificado.h"
#include "ClassException.h"
#include "Util.h"

std::string ClassNotaRecebida::LerDocumento(const std::string &texto)
{
    std::string documento;
    for (const char c : texto)
    {
        if (c >= 'a' && c <= 'z')
            documento += static_cast<char>(c - 'a' + 'A');
        else if (std::string(" .-/").find(c) == std::string::npos)
            documento += c;
    }
    if (!Util::CnpjValido(documento) && !Util::CpfValido(documento))
        throw MockException("O CNPJ ou CPF é inválido. Confira os números.");
    return documento;
}

long long ClassNotaRecebida::LerValor(const std::string &texto)
{
    const std::string limpo = Util::Aparar(texto);
    // O último sinal, se tiver até dois números depois, é o dos centavos.
    const size_t sinal = limpo.find_last_of(",.");
    const bool centavos = sinal != std::string::npos && limpo.size() - sinal <= 3;
    std::string inteiro;
    std::string decimal;
    bool certo = !limpo.empty();
    for (size_t i = 0; i < limpo.size(); ++i)
    {
        const char c = limpo[i];
        if (c >= '0' && c <= '9')
            (centavos && i > sinal ? decimal : inteiro) += c;
        else if (c != '.' && c != ',')
            certo = false;
    }
    decimal.resize(2, '0');
    const long long valor = certo && inteiro.size() <= 7 ? std::stoll("0" + inteiro + decimal) : 0;
    if (valor < 1 || valor > CENTAVOS_MAXIMO)
        throw MockException("O valor precisa ser de 0,01 a 9.999.999,99.");
    return valor;
}

ClassNotaTeste ClassNotaRecebida::Criar(const std::string &destinatario, long long centavos)
{
    const auto criar = [](const std::string &cnpj) {
        return ClassCertificado::CriarTeste("FORNECEDOR FICTICIO LTDA:" + cnpj, "UTF8:" + cnpj);
    };
    ClassNotaTeste::Dados dados;
    dados.cnpj = destinatario.substr(0, 8) == std::string(FORNECEDOR).substr(0, 8) ? OUTRO_FORNECEDOR : FORNECEDOR;
    dados.nome = "FORNECEDOR FICTICIO LTDA";
    dados.destinatario = destinatario;
    dados.centavos = centavos;
    static const ClassCertificado::Teste certificado = criar(FORNECEDOR);
    static const ClassCertificado::Teste outro = criar(OUTRO_FORNECEDOR);
    const ClassCertificado::Teste &usado = dados.cnpj == FORNECEDOR ? certificado : outro;
    ClassNotaTeste nota = ClassNotaTeste::Montar(dados);
    nota.xml = ClassAssinatura::Assinar(nota.xml, usado.certificado, usado.chave);
    return nota;
}
