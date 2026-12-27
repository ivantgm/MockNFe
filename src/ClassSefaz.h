#pragma once

#include "ClassBanco.h"
#include "ClassEsquemas.h"
#include "ClassSimulacao.h"

#include <map>
#include <mutex>
#include <string>

// Resposta de um serviço, com o que aparece no terminal e na janela.
struct Resposta
{
    std::string xml;
    std::string resumo;    // no terminal, com uma linha para cada nota
    std::string resultado; // na janela, em uma linha só
    std::string chave;     // da nota, se houver
};

// As regras da Sefaz e das duas SVC, com um banco só. Recebe e devolve só o XML da NF-e, sem o SOAP.
class ClassSefaz
{
public:
    enum class Autorizador // quem atende o endereço usado
    {
        Normal, // a Sefaz do estado, para a NF-e
        Nfce,   // a Sefaz do estado, para a NFC-e
        SvcAn,  // contingência do Ambiente Nacional
        SvcRs   // contingência do Rio Grande do Sul
    };

    ClassSefaz(const std::filesystem::path &banco, const ClassEsquemas &esquemas, ClassSimulacao &simulacao)
        : m_esquemas(esquemas), m_simulacao(simulacao), m_banco(banco)
    {
    }

    // A situação simulada, que não vale para as SVC.
    ClassSimulacao::Situacao SituacaoDe(Autorizador autorizador) const;

    Resposta Status(const std::string &pedido, Autorizador autorizador);
    Resposta Autorizar(const std::string &pedido, Autorizador autorizador);
    Resposta ConsultarRecibo(const std::string &pedido, Autorizador autorizador);
    Resposta ConsultarNota(const std::string &pedido, Autorizador autorizador);
    // Em ClassSefazEventos.cpp.
    Resposta RegistrarEvento(const std::string &pedido, Autorizador autorizador);
    Resposta Inutilizar(const std::string &pedido, Autorizador autorizador);

private:
    struct NotaProcessada
    {
        std::string chave;
        std::string protNFe;
        std::string resultado; // código, motivo e o detalhe, que não vai na resposta
    };
    struct EventoProcessado
    {
        std::string chave;
        std::string retEvento;
        std::string resultado; // com o nome do evento
    };
    NotaProcessada ProcessarNota(const std::string &xml, Autorizador autorizador);
    EventoProcessado ProcessarEvento(const std::string &xml, Autorizador autorizador);

    // Lança 108, 109 ou 114, se for para simular.
    void ConferirServico(Autorizador autorizador) const;
    void ConferirUf(const std::string &uf, Autorizador autorizador) const;
    // Só a NF-e, ou só a NFC-e, em cada endereço.
    void ConferirModelo(const std::string &modelo, Autorizador autorizador) const;
    // Sem o nome do esquema, vale o do elemento raiz.
    void ConferirEsquema(const ClassXml &xml, int codigo, const std::string &motivo, const std::string &esquema = "") const;
    // Com qualquer um dos dois eventos de cancelamento.
    bool Cancelada(const std::string &chave);
    // Lança a rejeição que a pessoa pediu, se for para este envio.
    void SimularRejeicao();
    std::string NovoProtocolo(char autorizador, const std::string &uf);

    const ClassEsquemas &m_esquemas;
    ClassSimulacao &m_simulacao;
    std::map<std::string, int> m_consultas; // quantas vezes cada recibo já respondeu 105
    std::mutex m_mutex; // o servidor atende vários pedidos ao mesmo tempo
    ClassBanco m_banco;
};
