#pragma once

#include <functional>
#include <mutex>
#include <optional>
#include <string>

// O que a pessoa pediu para o MockNFe simular. Vale na hora, com o servidor atendendo.
class ClassSimulacao
{
public:
    enum class Situacao // da Sefaz do estado, sem as SVC, na ordem em que aparecem na janela
    {
        Normal,
        ParalisadoMomentaneamente, // 108
        ParalisadoSemPrevisao,     // 109
        NaoResponder,              // fecha a conexão sem processar
        AutorizarSemResponder      // grava o envio e fecha a conexão; as consultas e o status respondem
    };
    enum class Rejeitar
    {
        Nao,
        Proxima, // volta sozinho para Nao
        Todas
    };
    enum class Modelos // em quais a situação vale, na ordem em que aparecem na janela
    {
        Ambos,
        Nfe,
        Nfce
    };
    static constexpr int DEMORA_MAXIMA = 120;
    static constexpr int CONSULTAS_MAXIMO = 99;
    static constexpr int PRAZO_NFE = 24 * 60 * 60; // do cancelamento, em segundos
    static constexpr int PRAZO_NFCE = 30 * 60;
    static constexpr int PRAZO_SUBSTITUICAO = 168 * 60 * 60;
    static constexpr int ID_CSC_MAXIMO = 999999;
    static constexpr const char *CSC_TESTE = "MOCKNFE-CSC-DE-TESTE-000001";
    static constexpr int CODIGO_MINIMO = 201;
    static constexpr int CODIGO_MAXIMO = 9999;

    struct Opcoes
    {
        Situacao situacao = Situacao::Normal;
        Modelos modelos = Modelos::Ambos;
        int demora = 0; // em segundos, antes de processar
        Rejeitar rejeitar = Rejeitar::Nao;
        int codigo = 999;
        std::string motivo = "Erro não catalogado";
        int consultasRecibo = 0; // quantas respondem 105 antes do resultado do lote
        bool conferirCnpj = true;
        bool svcDesativada = false;           // 114
        std::optional<int> prazoCancelamento; // em segundos, no lugar dos três prazos, só na linha de comando

        // O código de segurança do QR Code versão 2 da NFC-e. É configuração, e não simulação: não entra no Resumo().
        int idCsc = 1;
        std::string csc = CSC_TESTE;

        // O que está fora do normal, em uma linha, ou vazio.
        std::string Resumo() const;
    };

    Opcoes Ler() const;
    // Muda só o que a função mudar: enquanto isso, um pedido pode ter usado a próxima rejeição.
    void Mudar(const std::function<void(Opcoes &)> &mudanca);
    // As opções, se for para rejeitar esta nota, este evento ou esta inutilização.
    std::optional<Opcoes> RejeitarEnvio();

private:
    mutable std::mutex m_mutex;
    Opcoes m_opcoes;
};
