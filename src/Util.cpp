#include "Util.h"

#include "ClassException.h"

#include <openssl/evp.h>

#include <cstdio>
#include <ctime>
#include <fstream>
#include <iostream>
#include <sstream>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <windows.h>
#endif

namespace fs = std::filesystem;

namespace
{
std::string Formatar(const char *formato, long long segundosDepois = 0)
{
    // Brasília não tem mais horário de verão: a diferença é sempre de três horas.
    const std::time_t agora = std::time(nullptr) - 3 * 60 * 60 + static_cast<std::time_t>(segundosDepois);
    std::tm tm{};
#ifdef _WIN32
    gmtime_s(&tm, &agora);
#else
    gmtime_r(&agora, &tm);
#endif
    char texto[40];
    const size_t tamanho = std::strftime(texto, sizeof(texto), formato, &tm);
    return std::string(texto, tamanho);
}
}

std::string Util::DataHora(long long segundosDepois)
{
    return Formatar("%Y-%m-%dT%H:%M:%S", segundosDepois) + "-03:00";
}

long long Util::Instante(const std::string &data)
{
    const auto numero = [&data](size_t posicao, size_t tamanho) { return std::stoll(data.substr(posicao, tamanho)); };
    long long ano = numero(0, 4);
    const long long mes = numero(5, 2);
    ano -= mes <= 2;
    const long long seculos = ano / 400;
    const long long anoNoCiclo = ano - seculos * 400;
    const long long diaNoAno = (153 * (mes + (mes > 2 ? -3 : 9)) + 2) / 5 + numero(8, 2) - 1;
    const long long dias = seculos * 146097 + anoNoCiclo * 365 + anoNoCiclo / 4 - anoNoCiclo / 100 + diaNoAno - 719468;
    const long long fuso = (numero(20, 2) * 60 + numero(23, 2)) * 60 * (data[19] == '-' ? -1 : 1);
    return dias * 86400 + numero(11, 2) * 3600 + numero(14, 2) * 60 + numero(17, 2) - fuso;
}

std::string Util::Ano2()
{
    return Formatar("%y");
}

std::string Util::LerArquivo(const fs::path &arquivo)
{
    std::ifstream entrada(arquivo, std::ios::binary);
    if (!entrada)
        throw MockException("Não foi possível abrir o arquivo " + Texto(arquivo) + ".");
    std::ostringstream texto;
    texto << entrada.rdbuf();
    return texto.str();
}

void Util::GravarArquivo(const fs::path &arquivo, const std::string &conteudo)
{
    std::ofstream saida(arquivo, std::ios::binary | std::ios::trunc);
    saida.write(conteudo.data(), static_cast<std::streamsize>(conteudo.size()));
    saida.close();
    if (!saida)
        throw MockException("Não foi possível gravar o arquivo " + Texto(arquivo) + ".");
}

fs::path Util::Caminho(const std::string &utf8)
{
    return fs::u8path(utf8);
}

std::string Util::Texto(const fs::path &caminho)
{
    return caminho.u8string();
}

std::string Util::Base64(const unsigned char *dados, size_t tamanho)
{
    std::string texto(4 * ((tamanho + 2) / 3) + 1, '\0');
    const int escritos = EVP_EncodeBlock(reinterpret_cast<unsigned char *>(&texto[0]), dados, static_cast<int>(tamanho));
    texto.resize(static_cast<size_t>(escritos));
    return texto;
}

std::vector<unsigned char> Util::LerBase64(const std::string &texto)
{
    std::string limpo;
    for (const char c : texto)
    {
        if (c != ' ' && c != '\t' && c != '\r' && c != '\n')
            limpo += c;
    }
    if (limpo.empty() || limpo.size() % 4 != 0)
        return {};
    std::vector<unsigned char> dados(limpo.size() / 4 * 3);
    const int lidos = EVP_DecodeBlock(dados.data(), reinterpret_cast<const unsigned char *>(limpo.data()),
                                      static_cast<int>(limpo.size()));
    if (lidos < 0)
        return {};
    // A OpenSSL conta os sinais de igual do fim como dados.
    const size_t sinais = limpo[limpo.size() - 2] == '=' ? 2 : limpo.back() == '=' ? 1 : 0;
    dados.resize(static_cast<size_t>(lidos) - sinais);
    return dados;
}

fs::path Util::PastaPrograma()
{
#ifdef _WIN32
    std::wstring arquivo(32768, L'\0');
    arquivo.resize(GetModuleFileNameW(nullptr, &arquivo[0], static_cast<DWORD>(arquivo.size())));
    return fs::path(arquivo).parent_path();
#else
    return fs::read_symlink("/proc/self/exe").parent_path();
#endif
}

std::string Util::Motivo(const std::string &texto)
{
    std::string saida;
    size_t caracteres = 0;
    for (size_t i = 0; i < texto.size() && caracteres < 255; ++caracteres)
    {
        // Em UTF-8, de 0xA0 a 0xFF são dois bytes, que começam com C2 ou C3.
        const unsigned char c = static_cast<unsigned char>(texto[i]);
        const size_t tamanho = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        const bool aceito = (c >= 0x20 && c < 0x7F) || ((c == 0xC2 || c == 0xC3) && i + 1 < texto.size());
        saida += aceito ? texto.substr(i, tamanho) : c < 0x20 ? " " : "?";
        i += tamanho;
    }
    return Aparar(saida);
}

bool Util::FormatoCnpj(const std::string &cnpj)
{
    if (cnpj.size() != 14)
        return false;
    for (size_t i = 0; i < cnpj.size(); ++i)
    {
        const char c = cnpj[i];
        if (!(c >= '0' && c <= '9') && !(i < 12 && c >= 'A' && c <= 'Z'))
            return false;
    }
    return true;
}

namespace
{
// Os dois dígitos do CNPJ ou do CPF, pelo módulo 11. A letra vale o código ASCII menos 48.
bool DigitosCertos(const std::string &numero, int pesoMaximo)
{
    for (size_t digito = numero.size() - 2; digito < numero.size(); ++digito)
    {
        int soma = 0;
        int peso = 2;
        for (size_t i = digito; i-- > 0;)
        {
            soma += (numero[i] - '0') * peso;
            peso = peso == pesoMaximo ? 2 : peso + 1;
        }
        const int resto = soma % 11;
        if (numero[digito] - '0' != (resto < 2 ? 0 : 11 - resto))
            return false;
    }
    return numero.find_first_not_of('0') != std::string::npos;
}
}

bool Util::CnpjValido(const std::string &cnpj)
{
    return FormatoCnpj(cnpj) && DigitosCertos(cnpj, 9);
}

bool Util::CpfValido(const std::string &cpf)
{
    return cpf.size() == 11 && cpf.find_first_not_of("0123456789") == std::string::npos && DigitosCertos(cpf, 11);
}

std::string Util::EscaparXml(const std::string &texto)
{
    std::string saida;
    for (const char c : texto)
    {
        switch (c)
        {
        case '&': saida += "&amp;"; break;
        case '<': saida += "&lt;"; break;
        case '>': saida += "&gt;"; break;
        case '"': saida += "&quot;"; break;
        default: saida += c;
        }
    }
    return saida;
}

std::string Util::Minusculas(std::string texto)
{
    for (char &c : texto)
    {
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    }
    return texto;
}

std::string Util::Aparar(const std::string &texto)
{
    const size_t inicio = texto.find_first_not_of(" \t\r\n");
    if (inicio == std::string::npos)
        return "";
    return texto.substr(inicio, texto.find_last_not_of(" \t\r\n") - inicio + 1);
}

bool Util::FormatoChave(const std::string &chave)
{
    if (chave.size() != 44)
        return false;
    for (size_t i = 0; i < chave.size(); ++i)
    {
        const char c = chave[i];
        const bool numero = c >= '0' && c <= '9';
        const bool letra = c >= 'A' && c <= 'Z' && i >= 6 && i < 18;
        if (!numero && !letra)
            return false;
    }
    return true;
}

char Util::DigitoChave(const std::string &chave43)
{
    // Módulo 11 com pesos de 2 a 9, da direita para a esquerda. A letra do CNPJ
    // alfanumérico vale o código ASCII menos 48, e nos números isso dá o próprio número.
    int soma = 0;
    int peso = 2;
    for (size_t i = chave43.size(); i-- > 0;)
    {
        soma += (chave43[i] - '0') * peso;
        peso = peso == 9 ? 2 : peso + 1;
    }
    const int resto = soma % 11;
    return static_cast<char>('0' + (resto < 2 ? 0 : 11 - resto));
}

int Util::Inteiro(const std::string &texto, int minimo, int maximo, const std::string &nome)
{
    try
    {
        size_t lidos = 0;
        const int valor = std::stoi(texto, &lidos);
        if (lidos == texto.size() && valor >= minimo && valor <= maximo)
            return valor;
    }
    catch (const std::logic_error &)
    {
    }
    throw MockException("Valor inválido em " + nome + ": use um número de " + std::to_string(minimo) + " a " +
                        std::to_string(maximo) + ".");
}

bool Util::PrepararTerminal()
{
#ifdef _WIN32
    // Com a saída em um arquivo ou em outro programa, ela já está pronta.
    if (_fileno(stdout) < 0)
    {
        if (!AttachConsole(ATTACH_PARENT_PROCESS) || !std::freopen("CONOUT$", "w", stdout) ||
            !std::freopen("CONOUT$", "w", stderr))
            return false;
        std::cout.clear();
        std::cerr.clear();
    }
    SetConsoleOutputCP(CP_UTF8);
#endif
    return true;
}
