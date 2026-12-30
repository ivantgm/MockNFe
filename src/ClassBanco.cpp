#include "ClassBanco.h"

#include "ClassException.h"
#include "Util.h"

#include <sqlite3.h>

namespace
{
class Comando
{
public:
    Comando(sqlite3 *db, const char *sql, const std::vector<std::string> &valores) : m_db(db)
    {
        sqlite3_stmt *stmt = nullptr;
        if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK)
            Falhar();
        m_stmt.reset(stmt);
        for (size_t i = 0; i < valores.size(); ++i)
        {
            if (sqlite3_bind_text(stmt, static_cast<int>(i + 1), valores[i].data(), static_cast<int>(valores[i].size()),
                                  SQLITE_TRANSIENT) != SQLITE_OK)
                Falhar();
        }
    }

    bool Avancar()
    {
        const int resultado = sqlite3_step(m_stmt.get());
        if (resultado != SQLITE_ROW && resultado != SQLITE_DONE)
            Falhar();
        return resultado == SQLITE_ROW;
    }

    std::string Texto(int coluna)
    {
        const auto *texto = sqlite3_column_text(m_stmt.get(), coluna);
        return texto ? std::string(reinterpret_cast<const char *>(texto),
                                   static_cast<size_t>(sqlite3_column_bytes(m_stmt.get(), coluna)))
                     : "";
    }

    long long Inteiro(int coluna) { return sqlite3_column_int64(m_stmt.get(), coluna); }

private:
    [[noreturn]] void Falhar() { throw MockException(std::string("Erro no banco de dados: ") + sqlite3_errmsg(m_db)); }

    struct Finalizar
    {
        void operator()(sqlite3_stmt *stmt) const { sqlite3_finalize(stmt); }
    };
    sqlite3 *m_db;
    std::unique_ptr<sqlite3_stmt, Finalizar> m_stmt;
};
}

void ClassBanco::Fechar::operator()(sqlite3 *db) const
{
    sqlite3_close(db);
}

ClassBanco::ClassBanco(const std::filesystem::path &arquivo)
{
    sqlite3 *db = nullptr;
    const int resultado = sqlite3_open(Util::Texto(arquivo).c_str(), &db);
    m_db.reset(db);
    if (resultado != SQLITE_OK)
        throw MockException("Não foi possível abrir o banco " + Util::Texto(arquivo) + ".");
    sqlite3_busy_timeout(db, 5000);
    GuardarCopia(arquivo);
    Executar("CREATE TABLE IF NOT EXISTS nota ("
             " id INTEGER PRIMARY KEY AUTOINCREMENT,"
             " chave TEXT NOT NULL UNIQUE,"
             " protocolo TEXT NOT NULL,"
             " dh_recbto TEXT NOT NULL,"
             " dig_val TEXT NOT NULL,"
             " xml TEXT NOT NULL)");
    // UF, e de CNPJ até o número, que estão dentro da chave.
    Executar("CREATE INDEX IF NOT EXISTS nota_numero ON nota (substr(chave, 1, 2), substr(chave, 7, 28))");
    Executar("CREATE TABLE IF NOT EXISTS lote_item ("
             " id INTEGER PRIMARY KEY AUTOINCREMENT,"
             " recibo TEXT NOT NULL,"
             " chave TEXT NOT NULL,"
             " prot_nfe TEXT NOT NULL)");
    Executar("CREATE INDEX IF NOT EXISTS lote_item_recibo ON lote_item (recibo)");
    Executar("CREATE TABLE IF NOT EXISTS sequencia ("
             " id INTEGER PRIMARY KEY AUTOINCREMENT,"
             " nome TEXT NOT NULL UNIQUE,"
             " valor INTEGER NOT NULL)");
    Executar("CREATE TABLE IF NOT EXISTS evento ("
             " id INTEGER PRIMARY KEY AUTOINCREMENT,"
             " chave TEXT NOT NULL,"
             " tipo TEXT NOT NULL,"
             " sequencia INTEGER NOT NULL,"
             " xml TEXT NOT NULL,"
             " retorno TEXT NOT NULL,"
             " UNIQUE (chave, tipo, sequencia))");
    Executar("CREATE TABLE IF NOT EXISTS inutilizacao ("
             " id INTEGER PRIMARY KEY AUTOINCREMENT,"
             " serie TEXT NOT NULL,"
             " inicio TEXT NOT NULL,"
             " fim TEXT NOT NULL,"
             " protocolo TEXT NOT NULL,"
             " dh_recbto TEXT NOT NULL,"
             " xml TEXT NOT NULL)");
    Executar("CREATE INDEX IF NOT EXISTS inutilizacao_serie ON inutilizacao (serie, inicio)");
    Executar("CREATE TABLE IF NOT EXISTS documento ("
             " id INTEGER PRIMARY KEY AUTOINCREMENT,"
             " interessado TEXT NOT NULL," // CNPJ ou CPF
             " nsu INTEGER NOT NULL,"
             " esquema TEXT NOT NULL,"
             " chave TEXT NOT NULL,"
             " xml TEXT NOT NULL,"
             " UNIQUE (interessado, nsu))");
    Executar("CREATE INDEX IF NOT EXISTS documento_chave ON documento (chave, interessado)");
}

void ClassBanco::GuardarCopia(const std::filesystem::path &arquivo)
{
    const std::string tabela = "SELECT 1 FROM sqlite_master WHERE type = 'table' AND name = ?";
    if (!Existe(tabela, {"nota"}) || Existe(tabela, {"documento"}))
        return;
    const char *const final = Existe(tabela, {"evento"}) ? "-antes-da-distribuicao.db" : "-antes-dos-eventos.db";
    std::filesystem::path copia = arquivo;
    copia.replace_filename(arquivo.stem().concat(final));
    std::error_code erro;
    std::filesystem::copy_file(arquivo, copia, std::filesystem::copy_options::skip_existing, erro);
    if (erro)
        throw MockException("Não foi possível copiar o banco para " + Util::Texto(copia) + " antes de atualizá-lo.");
}

bool ClassBanco::Existe(const std::string &sql, const std::vector<std::string> &valores)
{
    return Comando(m_db.get(), sql.c_str(), valores).Avancar();
}

void ClassBanco::Executar(const std::string &sql)
{
    if (sqlite3_exec(m_db.get(), sql.c_str(), nullptr, nullptr, nullptr) != SQLITE_OK)
        throw MockException(std::string("Erro no banco de dados: ") + sqlite3_errmsg(m_db.get()));
}

std::optional<Nota> ClassBanco::Ler(const std::string &condicao, const std::vector<std::string> &valores)
{
    const std::string sql = "SELECT chave, protocolo, dh_recbto, dig_val, xml FROM nota WHERE " + condicao;
    Comando comando(m_db.get(), sql.c_str(), valores);
    if (!comando.Avancar())
        return std::nullopt;
    return Nota{comando.Texto(0), comando.Texto(1), comando.Texto(2), comando.Texto(3), comando.Texto(4)};
}

std::optional<Nota> ClassBanco::Procurar(const std::string &chave)
{
    return Ler("chave = ?", {chave});
}

std::optional<Nota> ClassBanco::ProcurarNumero(const std::string &chave)
{
    return Ler("substr(chave, 1, 2) = ? AND substr(chave, 7, 28) = ? AND (substr(chave, 21, 2) <> '65' OR substr(chave, 35, 1) = ?)",
               {chave.substr(0, 2), chave.substr(6, 28), chave.substr(34, 1)});
}

std::optional<Nota> ClassBanco::ProcurarFaixa(const std::string &serie, const std::string &inicio, const std::string &fim)
{
    return Ler("substr(chave, 1, 2) = ? AND substr(chave, 7, 28) BETWEEN ? AND ?",
               {serie.substr(0, 2), serie.substr(2) + inicio, serie.substr(2) + fim});
}

void ClassBanco::Incluir(const Nota &nota)
{
    Comando(m_db.get(), "INSERT INTO nota (chave, protocolo, dh_recbto, dig_val, xml) VALUES (?, ?, ?, ?, ?)",
            {nota.chave, nota.protocolo, nota.dataHora, nota.digest, nota.xml})
        .Avancar();
}

std::vector<std::string> ClassBanco::Chaves()
{
    std::vector<std::string> chaves;
    Comando comando(m_db.get(), "SELECT chave FROM nota ORDER BY id", {});
    while (comando.Avancar())
        chaves.push_back(comando.Texto(0));
    return chaves;
}

long long ClassBanco::Proximo(const std::string &sequencia)
{
    Comando(m_db.get(), "INSERT OR IGNORE INTO sequencia (nome, valor) VALUES (?, 0)", {sequencia}).Avancar();
    Comando(m_db.get(), "UPDATE sequencia SET valor = valor + 1 WHERE nome = ?", {sequencia}).Avancar();
    Comando comando(m_db.get(), "SELECT valor FROM sequencia WHERE nome = ?", {sequencia});
    comando.Avancar();
    return comando.Inteiro(0);
}

void ClassBanco::IncluirLote(const std::string &recibo, const std::vector<ItemLote> &itens)
{
    for (const ItemLote &item : itens)
        Comando(m_db.get(), "INSERT INTO lote_item (recibo, chave, prot_nfe) VALUES (?, ?, ?)",
                {recibo, item.chave, item.protNFe})
            .Avancar();
}

std::vector<ItemLote> ClassBanco::LerLote(const std::string &recibo)
{
    std::vector<ItemLote> itens;
    Comando comando(m_db.get(), "SELECT chave, prot_nfe FROM lote_item WHERE recibo = ? ORDER BY id", {recibo});
    while (comando.Avancar())
        itens.push_back({comando.Texto(0), comando.Texto(1)});
    return itens;
}

void ClassBanco::IncluirEvento(const Evento &evento)
{
    Comando(m_db.get(), "INSERT INTO evento (chave, tipo, sequencia, xml, retorno) VALUES (?, ?, CAST(? AS INTEGER), ?, ?)",
            {evento.chave, evento.tipo, std::to_string(evento.sequencia), evento.xml, evento.retorno})
        .Avancar();
}

std::vector<Evento> ClassBanco::LerEventos(const std::string &chave)
{
    std::vector<Evento> eventos;
    Comando comando(m_db.get(), "SELECT tipo, sequencia, xml, retorno FROM evento WHERE chave = ? ORDER BY id", {chave});
    while (comando.Avancar())
        eventos.push_back({chave, comando.Texto(0), static_cast<int>(comando.Inteiro(1)), comando.Texto(2), comando.Texto(3)});
    return eventos;
}

bool ClassBanco::TemEvento(const std::string &chave, const std::string &tipo, int sequencia)
{
    return Existe("SELECT 1 FROM evento WHERE chave = ?1 AND tipo = ?2 AND (?3 = '0' OR sequencia = CAST(?3 AS INTEGER))",
                  {chave, tipo, std::to_string(sequencia)});
}

std::string ClassBanco::UltimaManifestacao(const std::string &chave)
{
    Comando comando(m_db.get(), "SELECT tipo FROM evento WHERE chave = ? AND tipo LIKE '2102%' ORDER BY id DESC LIMIT 1", {chave});
    return comando.Avancar() ? comando.Texto(0) : "";
}

void ClassBanco::IncluirDocumento(const std::string &interessado, const Documento &documento)
{
    Comando(m_db.get(),
            "INSERT INTO documento (interessado, nsu, esquema, chave, xml) "
            "SELECT ?1, COALESCE(MAX(nsu), 0) + 1, ?2, ?3, ?4 FROM documento WHERE interessado = ?1",
            {interessado, documento.esquema, documento.chave, documento.xml})
        .Avancar();
}

long long ClassBanco::MaiorNsu(const std::string &interessado)
{
    Comando comando(m_db.get(), "SELECT COALESCE(MAX(nsu), 0) FROM documento WHERE interessado = ?", {interessado});
    comando.Avancar();
    return comando.Inteiro(0);
}

std::vector<Documento> ClassBanco::LerDocumentos(const std::string &interessado, long long desde, int quantidade)
{
    std::vector<Documento> documentos;
    Comando comando(m_db.get(),
                    "SELECT nsu, esquema, chave, xml FROM documento WHERE interessado = ? AND nsu >= CAST(? AS INTEGER) "
                    "ORDER BY nsu LIMIT CAST(? AS INTEGER)",
                    {interessado, std::to_string(desde), std::to_string(quantidade)});
    while (comando.Avancar())
        documentos.push_back({comando.Inteiro(0), comando.Texto(1), comando.Texto(2), comando.Texto(3)});
    return documentos;
}

std::optional<Documento> ClassBanco::ProcurarDocumento(const std::string &interessado, const std::string &chave,
                                                       const std::string &esquema)
{
    Comando comando(m_db.get(),
                    "SELECT nsu, esquema, chave, xml FROM documento WHERE chave = ? AND interessado = ? AND esquema = ? "
                    "ORDER BY nsu LIMIT 1",
                    {chave, interessado, esquema});
    if (!comando.Avancar())
        return std::nullopt;
    return Documento{comando.Inteiro(0), comando.Texto(1), comando.Texto(2), comando.Texto(3)};
}

void ClassBanco::IncluirInutilizacao(const Inutilizacao &inutilizacao)
{
    Comando(m_db.get(), "INSERT INTO inutilizacao (serie, inicio, fim, protocolo, dh_recbto, xml) VALUES (?, ?, ?, ?, ?, ?)",
            {inutilizacao.serie, inutilizacao.inicio, inutilizacao.fim, inutilizacao.protocolo, inutilizacao.dataHora,
             inutilizacao.xml})
        .Avancar();
}

bool ClassBanco::TemInutilizacao(const std::string &serie, const std::string &inicio, const std::string &fim)
{
    return Existe("SELECT 1 FROM inutilizacao WHERE serie = ? AND inicio = ? AND fim = ?", {serie, inicio, fim});
}

bool ClassBanco::TemInutilizado(const std::string &serie, const std::string &inicio, const std::string &fim)
{
    return Existe("SELECT 1 FROM inutilizacao WHERE serie = ?1 AND inicio <= ?3 AND fim >= ?2", {serie, inicio, fim});
}

ClassBanco::Transacao::Transacao(ClassBanco &banco) : m_banco(banco)
{
    m_banco.Executar("BEGIN IMMEDIATE");
}

ClassBanco::Transacao::~Transacao()
{
    if (m_aberta)
        sqlite3_exec(m_banco.m_db.get(), "ROLLBACK", nullptr, nullptr, nullptr);
}

void ClassBanco::Transacao::Confirmar()
{
    m_banco.Executar("COMMIT");
    m_aberta = false;
}
