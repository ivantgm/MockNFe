#pragma once

#include "ClassSefaz.h"

#include <condition_variable>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct ConfigServidor
{
    std::string endereco = "127.0.0.1";
    int porta = 8443;
    bool exigirCertificado = true;
    std::filesystem::path certificado;
    std::filesystem::path chave;
};

// Um pedido atendido, ou recusado, com tudo em UTF-8.
struct Pedido
{
    std::string hora;      // HH:MM:SS
    std::string servico;   // ou o caminho, se não for de um serviço
    std::string resultado; // cStat e motivo, ou o erro
    std::string chave;     // da nota, se houver
    std::string resumo;    // o que aparece no terminal
    std::string recebido;  // o corpo, exatamente como chegou
    std::string resposta;
};

// Servidor HTTPS. Os caminhos são os mesmos da SVRS, com /nfce na frente para a NFC-e e, na contingência, os da SVC-AN e da SVC-RS
// depois de /svc-an e /svc-rs. O Ambiente Nacional usa /an: no ERP, só muda o começo do endereço.
class ClassServidor
{
public:
    // Chamada a cada pedido, em uma das threads do servidor, e às vezes em mais de uma ao mesmo tempo.
    using Aviso = std::function<void(const Pedido &)>;

    ClassServidor(const ConfigServidor &config, ClassSefaz &sefaz, const ClassSimulacao &simulacao, Aviso aviso);
    ~ClassServidor();
    ClassServidor(const ClassServidor &) = delete;
    ClassServidor &operator=(const ClassServidor &) = delete;

    // Atende em outra thread. Lança MockException se a porta não puder ser aberta.
    void Iniciar();
    // Termina os pedidos em andamento, sem a demora simulada, e só então volta. Um cliente que não termina de enviar
    // pode segurar por alguns segundos.
    void Parar();
    // Só volta quando o servidor para.
    void Esperar();

    int Porta() const { return m_config.porta; }
    void SetPorta(int porta) { m_config.porta = porta; } // vale no próximo Iniciar()
    std::string Endereco() const;
    std::vector<std::string> Caminhos() const;

private:
    struct Servico
    {
        std::string nome;
        std::string rotulo; // o nome e quem atende: NF-e, NFC-e, uma SVC ou o Ambiente Nacional
        std::string caminho;
        bool grava; // recebe notas, eventos ou inutilizações, e não uma consulta
        std::function<ClassSimulacao::Situacao()> situacao; // a simulada, se valer para este endereço
        std::function<Resposta(const std::string &, const DonoCertificado &)> atender;
    };
    struct Http; // a cpp-httplib fica só no .cpp

    void PrepararServicos(Http &http);
    // Espera a demora simulada, ou até o Parar().
    void Demorar();

    ConfigServidor m_config;
    const ClassSimulacao &m_simulacao;
    Aviso m_aviso;
    std::map<std::string, Servico> m_servicos; // pelo caminho em minúsculas
    std::unique_ptr<Http> m_http;
    std::mutex m_mutex;
    std::condition_variable m_acordar;
    bool m_parando = false;
    std::thread m_thread;
};
