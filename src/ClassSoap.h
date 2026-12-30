#pragma once

#include <string>

// Envelope SOAP dos serviços da NF-e.
namespace ClassSoap
{
// A distribuição de DF-e tem um elemento a mais em volta da mensagem, no pedido e na resposta.
constexpr const char *DISTRIBUICAO = "NFeDistribuicaoDFe";

// XML que está dentro do nfeDadosMsg, exatamente como veio, até com os espaços em volta. Se o
// erro de XML estiver só nele, e não no envelope, ele volta assim mesmo, para o serviço rejeitar.
std::string LerPedido(const std::string &envelope, const std::string &servico);
std::string Pedido(const std::string &servico, const std::string &xml);
// XML que está dentro do nfeResultMsg ou, na distribuição, do nfeDistDFeInteresseResult.
std::string LerResposta(const std::string &envelope);
std::string Resposta(const std::string &servico, const std::string &xml);
std::string Erro(const std::string &motivo);
}
