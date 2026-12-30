#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace Util
{
// Data e hora atuais no formato da NF-e, sempre no horário de Brasília (-03:00).
std::string DataHora(long long segundosDepois = 0);
// Segundos desde 1970 de uma data que o esquema já conferiu: AAAA-MM-DDThh:mm:ss-03:00.
long long Instante(const std::string &data);
// Ano atual com dois números, também no horário de Brasília.
std::string Ano2();

std::string LerArquivo(const std::filesystem::path &arquivo);
void GravarArquivo(const std::filesystem::path &arquivo, const std::string &conteudo);

// Caminho de um texto em UTF-8, e o contrário.
std::filesystem::path Caminho(const std::string &utf8);
std::string Texto(const std::filesystem::path &caminho);

// A pasta do executável.
std::filesystem::path PastaPrograma();

std::string Base64(const unsigned char *dados, size_t tamanho);
// Aceita espaços e quebras de linha. Devolve vazio se o texto não for Base64.
std::vector<unsigned char> LerBase64(const std::string &texto);
std::string EscaparXml(const std::string &texto);
std::string Minusculas(std::string texto);
std::string Aparar(const std::string &texto);

// Um xMotivo que passa no esquema: até 255 caracteres, sem os que ele não aceita.
std::string Motivo(const std::string &texto);

// 12 números ou letras maiúsculas e 2 números, sem sinais.
bool FormatoCnpj(const std::string &cnpj);
// Com os dígitos verificadores certos e sem ser só zeros.
bool CnpjValido(const std::string &cnpj);
bool CpfValido(const std::string &cpf);
// 6 números, 12 números ou letras maiúsculas (CNPJ alfanumérico) e 26 números.
bool FormatoChave(const std::string &chave);
// Dígito verificador dos 43 primeiros caracteres da chave de acesso.
char DigitoChave(const std::string &chave43);

// Número inteiro de um argumento, dentro dos limites.
int Inteiro(const std::string &texto, int minimo, int maximo, const std::string &nome);

// Acerta o terminal do Windows para mostrar os acentos. O programa de janela não tem um: usa o
// de quem o abriu. Devolve false se não houver onde escrever.
bool PrepararTerminal();
}
