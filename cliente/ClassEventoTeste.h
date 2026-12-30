#pragma once

#include <string>

// Eventos e inutilizações fictícios, ainda sem assinatura. Os campos podem ser trocados antes de
// criar o XML, para o teste provocar uma rejeição.
struct ClassEventoTeste
{
    std::string chave;
    std::string tipo; // tpEvento
    int sequencia = 1;
    std::string cnpj; // ou CPF
    std::string orgao;
    std::string dataHora;
    std::string detalhe; // o conteúdo do detEvento

    static ClassEventoTeste Cancelar(const std::string &chave, const std::string &protocolo);
    // Da NFC-e que foi emitida de novo, em contingência.
    static ClassEventoTeste Substituir(const std::string &chave, const std::string &protocolo, const std::string &substituta);
    static ClassEventoTeste Corrigir(const std::string &chave, const std::string &correcao, int sequencia = 1);
    // Do destinatário, para o Ambiente Nacional. A operação não realizada leva uma justificativa.
    static ClassEventoTeste Manifestar(const std::string &chave, const std::string &tipo, const std::string &destinatario,
                                       int sequencia = 1);
    std::string Xml() const;
};

struct ClassInutilizacaoTeste
{
    int serie = 1;
    int inicio = 1;
    int fim = 1;
    std::string ano; // com dois números
    std::string uf = "35";
    std::string modelo = "55";
    std::string cnpj = "12345678000195";

    ClassInutilizacaoTeste(int serie, int inicio, int fim);
    std::string Xml() const;
};
