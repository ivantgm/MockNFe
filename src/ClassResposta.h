#pragma once

#include "ClassBanco.h"
#include "ClassException.h"
#include "ClassXml.h"

#include <string>

// O que as respostas de todos os serviços da Sefaz têm em comum.
namespace ClassResposta
{
constexpr const char *VERSAO_APLICATIVO = "MOCKNFE_1.0";
constexpr const char *HOMOLOGACAO = "2";
constexpr const char *UF_PADRAO = "35"; // só quando o pedido não diz a UF
constexpr const char *AUTORIZADO = "Autorizado o uso da NF-e";
constexpr const char *FALHA_ESQUEMA = "Rejeição: Falha no schema XML";
constexpr const char *VERSAO_NFE = "4.00";
constexpr const char *VERSAO_EVENTO = "1.00";
constexpr const char *VERSAO_DISTRIBUICAO = "1.01";

bool UfValida(const std::string &uf);

std::string Tag(const std::string &nome, const std::string &valor);
// A abertura do elemento raiz, com a versão e o namespace.
std::string Abrir(const std::string &nome, const std::string &versao = VERSAO_NFE);
// O começo de quase toda resposta, até o cStat e o xMotivo.
std::string Inicio(int codigo, const std::string &motivo);

// O protocolo de uma nota: sem o número e o resumo, se ela foi rejeitada.
std::string ProtNFe(const std::string &chave, const std::string &dataHora, const std::string &protocolo,
                    const std::string &digest, int codigo, const std::string &motivo);
// O de uma nota que está no banco.
std::string ProtNFe(const Nota &nota);

// O que aparece na janela e no terminal, com o detalhe que não vai na resposta.
std::string Resumo(int codigo, const std::string &motivo, const std::string &detalhe = "");
std::string Resumo(const RejeicaoException &e);

// Confere o que vale para o XML de qualquer serviço, antes do esquema.
ClassXml LerPedido(const std::string &pedido, const std::string &raiz, const std::string &versao = VERSAO_NFE);
void ConferirAmbiente(const std::string &tpAmb);

// Fora do elemento de cima, que pode ter o namespace, o trecho precisa do seu.
std::string ComNamespace(std::string trecho, const std::string &nome);
}
