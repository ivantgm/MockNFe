#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

struct sqlite3;

struct Nota
{
    std::string chave;
    std::string protocolo;
    std::string dataHora; // dhRecbto
    std::string digest;   // digVal
    std::string xml;      // a NFe como foi recebida
};

// Resultado de uma nota de um lote assíncrono, que fica esperando a consulta do recibo.
struct ItemLote
{
    std::string chave;
    std::string protNFe;
};

// Cancelamento ou carta de correção de uma nota.
struct Evento
{
    std::string chave;
    std::string tipo; // tpEvento
    int sequencia = 0;
    std::string xml;     // o evento como foi recebido
    std::string retorno; // o retEvento
};

// Números que não vão ter nota.
struct Inutilizacao
{
    std::string serie; // UF, CNPJ, modelo e série, com os zeros, como na chave
    std::string inicio; // com nove números
    std::string fim;
    std::string protocolo;
    std::string dataHora;
    std::string xml;
};

// Notas, lotes, eventos e inutilizações guardados em SQLite. Quem usa precisa garantir uma chamada por vez.
class ClassBanco
{
public:
    explicit ClassBanco(const std::filesystem::path &arquivo);

    std::optional<Nota> Procurar(const std::string &chave);
    // A nota da mesma UF, CNPJ, modelo, série e número, com qualquer chave. Na NFC-e, também da mesma
    // forma de emissão: o número de uma on-line pode se repetir em contingência.
    std::optional<Nota> ProcurarNumero(const std::string &chave);
    // Alguma nota com o número na faixa. A série e os números são como na Inutilizacao.
    std::optional<Nota> ProcurarFaixa(const std::string &serie, const std::string &inicio, const std::string &fim);
    void Incluir(const Nota &nota);
    // Número que nunca se repete neste banco, para protocolos e recibos.
    long long Proximo(const std::string &sequencia);

    void IncluirLote(const std::string &recibo, const std::vector<ItemLote> &itens);
    std::vector<ItemLote> LerLote(const std::string &recibo);

    void IncluirEvento(const Evento &evento);
    std::vector<Evento> LerEventos(const std::string &chave);
    // Com zero, em qualquer sequência.
    bool TemEvento(const std::string &chave, const std::string &tipo, int sequencia = 0);

    void IncluirInutilizacao(const Inutilizacao &inutilizacao);
    // Exatamente a mesma faixa.
    bool TemInutilizacao(const std::string &serie, const std::string &inicio, const std::string &fim);
    // Se algum número da faixa já foi inutilizado.
    bool TemInutilizado(const std::string &serie, const std::string &inicio, const std::string &fim);

    // Desfaz tudo ao sair do bloco, se não houver Confirmar().
    class Transacao
    {
    public:
        explicit Transacao(ClassBanco &banco);
        ~Transacao();
        Transacao(const Transacao &) = delete;
        Transacao &operator=(const Transacao &) = delete;
        void Confirmar();

    private:
        ClassBanco &m_banco;
        bool m_aberta = true;
    };

private:
    struct Fechar
    {
        void operator()(sqlite3 *db) const;
    };
    void Executar(const std::string &sql);
    bool Existe(const std::string &sql, const std::vector<std::string> &valores);
    // Copia um banco de antes dos eventos, na mesma pasta, antes de criar as tabelas que faltam.
    void GuardarCopia(const std::filesystem::path &arquivo);
    std::optional<Nota> Ler(const std::string &condicao, const std::vector<std::string> &valores);

    std::unique_ptr<sqlite3, Fechar> m_db;
};
