#pragma once

#include "ClassBanco.h"
#include "ClassXml.h"

#include <set>
#include <string>

// Os documentos que cada CNPJ ou CPF recebe na distribuição, gravados com o NSU dele quando a nota é autorizada ou um
// evento é registrado. Só para a NF-e. Cada chamada precisa estar em uma transação do banco.
class ClassDistribuicao
{
public:
    static constexpr const char *RES_NFE = "resNFe_v1.01.xsd";
    static constexpr const char *PROC_NFE = "procNFe_v4.00.xsd";
    static constexpr const char *RES_EVENTO = "resEvento_v1.01.xsd";
    static constexpr const char *PROC_EVENTO = "procEventoNFe_v1.00.xsd";

    static constexpr const char *CONFIRMACAO = "210200";
    static constexpr const char *CIENCIA = "210210";
    static constexpr const char *DESCONHECIMENTO = "210220";
    static constexpr const char *NAO_REALIZADA = "210240";
    static bool Manifestacao(const std::string &tpEvento);

    // Quem tem interesse em uma nota, pelo CNPJ ou CPF. Uma pessoa só aparece em um dos papéis.
    struct Interessados
    {
        std::string emitente;
        std::string destinatario;       // recebe o resumo e, depois de se manifestar, a nota
        std::set<std::string> completo; // transportador e autXML, que recebem logo a nota
    };
    static Interessados Ler(const ClassXml &nota);

    // Inclui, uma vez só, as notas que já estavam no banco antes de existir a distribuição.
    explicit ClassDistribuicao(ClassBanco &banco);

    void Autorizada(const Nota &nota);
    void Registrado(const Nota &nota, const Evento &evento);

private:
    void Incluir(const std::string &interessado, const std::string &esquema, const std::string &chave, const std::string &xml);

    ClassBanco &m_banco;
};
