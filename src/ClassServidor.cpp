#define CPPHTTPLIB_OPENSSL_SUPPORT
#include <httplib.h>

#include "ClassServidor.h"

#include "ClassException.h"
#include "ClassSoap.h"
#include "Util.h"

#include <openssl/ssl.h>

#include <chrono>

namespace
{
const size_t TAMANHO_MAXIMO = 10 * 1024 * 1024;
const size_t THREADS = 64; // com a demora simulada, cada pedido ocupa uma por até dois minutos

// A cpp-httplib mudou o tipo do contexto entre as versões.
[[maybe_unused]] SSL_CTX *Contexto(SSL_CTX &contexto)
{
    return &contexto;
}
[[maybe_unused]] SSL_CTX *Contexto(void *contexto)
{
    return static_cast<SSL_CTX *>(contexto);
}

// O certificado do cliente é obrigatório, mas qualquer um serve: aqui são todos de teste.
int AceitarCertificado(int, X509_STORE_CTX *)
{
    return 1;
}

// O certificado que o cliente usou na conexão.
DonoCertificado Dono(const httplib::Request &pedido)
{
    const SSL *ssl = static_cast<const SSL *>(pedido.ssl);
    const std::unique_ptr<X509, void (*)(X509 *)> certificado(ssl ? SSL_get_peer_certificate(ssl) : nullptr, X509_free);
    return ClassConferencia::Dono(certificado.get());
}

// O pedido que a thread está atendendo. Quem atende o preenche, e o registro da cpp-httplib,
// que é chamado para todos, até os que ela mesma recusa, o completa e avisa.
thread_local Pedido pedidoAtual;
// Se é para fechar a conexão sem responder a este pedido.
thread_local bool semResposta = false;

void Anotar(const std::string &servico, const std::string &resultado, const std::string &chave, const std::string &resumo)
{
    pedidoAtual.servico = servico;
    pedidoAtual.resultado = resultado;
    pedidoAtual.chave = chave;
    pedidoAtual.resumo = resumo;
}
}

struct ClassServidor::Http
{
    template <class Preparar>
    explicit Http(const Preparar &preparar) : servidor(preparar)
    {
    }
    httplib::SSLServer servidor;
};

ClassServidor::ClassServidor(const ConfigServidor &config, ClassSefaz &sefaz, const ClassSimulacao &simulacao, Aviso aviso)
    : m_config(config), m_simulacao(simulacao), m_aviso(std::move(aviso))
{
    using Autorizador = ClassSefaz::Autorizador;
    struct Item
    {
        std::string nome;
        std::string caminho; // na SVRS
        Resposta (ClassSefaz::*atender)(const std::string &, Autorizador);
        bool grava;
    };
    const auto incluir = [this, &sefaz](const Item &item, const std::string &caminho, Autorizador autorizador,
                                        const std::string &rotulo) {
        m_servicos[Util::Minusculas(caminho)] = {
            item.nome, item.nome + rotulo, caminho, item.grava, [&sefaz, autorizador] { return sefaz.SituacaoDe(autorizador); },
            [&sefaz, atender = item.atender, autorizador](const std::string &xml, const DonoCertificado &) { return (sefaz.*atender)(xml, autorizador); }};
    };
    for (const Item &item : {
             Item{"NFeStatusServico4", "/ws/NfeStatusServico/NfeStatusServico4.asmx", &ClassSefaz::Status, false},
             Item{"NFeAutorizacao4", "/ws/NfeAutorizacao/NFeAutorizacao4.asmx", &ClassSefaz::Autorizar, true},
             Item{"NFeRetAutorizacao4", "/ws/NfeRetAutorizacao/NFeRetAutorizacao4.asmx", &ClassSefaz::ConsultarRecibo, false},
             Item{"NFeConsultaProtocolo4", "/ws/NfeConsulta/NfeConsulta4.asmx", &ClassSefaz::ConsultarNota, false},
             Item{"NFeRecepcaoEvento4", "/ws/recepcaoevento/recepcaoevento4.asmx", &ClassSefaz::RegistrarEvento, true},
             Item{"NFeInutilizacao4", "/ws/nfeinutilizacao/nfeinutilizacao4.asmx", &ClassSefaz::Inutilizar, true},
         })
    {
        incluir(item, item.caminho, Autorizador::Normal, " (NF-e)");
        incluir(item, "/nfce" + item.caminho, Autorizador::Nfce, " (NFC-e)");
        incluir(item, "/svc-an/" + item.nome + "/" + item.nome + ".asmx", Autorizador::SvcAn, " (SVC-AN)");
        incluir(item, "/svc-rs" + item.caminho, Autorizador::SvcRs, " (SVC-RS)");
    }
    const std::string nacional = " (Nacional)";
    incluir({"NFeRecepcaoEvento4", "", &ClassSefaz::RegistrarEvento, true}, "/an/NFeRecepcaoEvento4/NFeRecepcaoEvento4.asmx",
            Autorizador::An, nacional);
    const std::string nome = ClassSoap::DISTRIBUICAO;
    const std::string caminho = "/an/" + nome + "/" + nome + ".asmx";
    m_servicos[Util::Minusculas(caminho)] = {
        nome, nome + nacional, caminho, false, [&sefaz] { return sefaz.SituacaoDe(Autorizador::An); },
        [&sefaz](const std::string &xml, const DonoCertificado &certificado) { return sefaz.Distribuir(xml, certificado); }};
}

ClassServidor::~ClassServidor()
{
    Parar();
}

std::string ClassServidor::Endereco() const
{
    return "https://" + m_config.endereco + ":" + std::to_string(m_config.porta);
}

std::vector<std::string> ClassServidor::Caminhos() const
{
    std::vector<std::string> caminhos;
    for (const auto &item : m_servicos)
        caminhos.push_back(item.second.caminho);
    return caminhos;
}

void ClassServidor::Iniciar()
{
    Parar();
    const std::string certificado = Util::Texto(m_config.certificado);
    const std::string chave = Util::Texto(m_config.chave);
    const bool exigir = m_config.exigirCertificado;
    auto http = std::make_unique<Http>([&](auto &&contexto) {
        SSL_CTX *ctx = Contexto(contexto);
        SSL_CTX_set_min_proto_version(ctx, TLS1_2_VERSION);
        if (exigir)
            SSL_CTX_set_verify(ctx, SSL_VERIFY_PEER | SSL_VERIFY_FAIL_IF_NO_PEER_CERT, AceitarCertificado);
        static const unsigned char sessao[] = "MockNFe";
        SSL_CTX_set_session_id_context(ctx, sessao, sizeof(sessao) - 1);
        return SSL_CTX_use_certificate_chain_file(ctx, certificado.c_str()) == 1 &&
               SSL_CTX_use_PrivateKey_file(ctx, chave.c_str(), SSL_FILETYPE_PEM) == 1 &&
               SSL_CTX_check_private_key(ctx) == 1;
    });
    httplib::SSLServer &servidor = http->servidor;
    if (!servidor.is_valid())
        throw MockException("Não foi possível usar o certificado do servidor, " + certificado + ".");
    servidor.set_payload_max_length(TAMANHO_MAXIMO);
    // O padrão da cpp-httplib deixa dois programas abrirem a mesma porta, e aí cada pedido
    // cai em um deles. Assim, o segundo recebe um erro.
    servidor.set_socket_options([](socket_t sock) {
        const int sim = 1;
#ifdef _WIN32
        const int opcao = SO_EXCLUSIVEADDRUSE;
#else
        const int opcao = SO_REUSEADDR; // no Linux, só permite reabrir logo depois de fechar
#endif
        setsockopt(sock, SOL_SOCKET, opcao, reinterpret_cast<const char *>(&sim), sizeof(sim));
    });
    servidor.new_task_queue = [] { return new httplib::ThreadPool(THREADS); };
    PrepararServicos(*http);
    if (!servidor.bind_to_port(m_config.endereco, m_config.porta))
        throw MockException("A porta " + std::to_string(m_config.porta) +
                            " já está em uso ou não pode ser aberta. Escolha outra porta.");

    m_parando = false; // sem trava: nenhum pedido está sendo atendido
    m_http = std::move(http);
    m_thread = std::thread([&servidor] { servidor.listen_after_bind(); });
    servidor.wait_until_ready(); // antes disso, o stop() não teria efeito
}

void ClassServidor::Parar()
{
    {
        std::lock_guard<std::mutex> trava(m_mutex);
        m_parando = true;
    }
    m_acordar.notify_all();
    if (m_http)
        m_http->servidor.stop();
    Esperar();
    m_http.reset();
}

void ClassServidor::Esperar()
{
    if (m_thread.joinable())
        m_thread.join();
}

void ClassServidor::Demorar()
{
    std::unique_lock<std::mutex> trava(m_mutex);
    m_acordar.wait_for(trava, std::chrono::seconds(m_simulacao.Ler().demora), [this] { return m_parando; });
}

void ClassServidor::PrepararServicos(Http &http)
{
    httplib::SSLServer &servidor = http.servidor;
    const std::string tipo = "application/soap+xml; charset=utf-8";
    servidor.Post(R"(/.*)", [this, tipo](const httplib::Request &pedido, httplib::Response &resposta) {
        const auto encontrado = m_servicos.find(Util::Minusculas(pedido.path));
        if (encontrado == m_servicos.end())
        {
            resposta.status = 404;
            resposta.set_content("Serviço inexistente: " + pedido.path, "text/plain; charset=utf-8");
            Anotar(pedido.path, "HTTP 404: serviço inexistente", "", "404 " + pedido.path);
            return;
        }
        const Servico &servico = encontrado->second;
        // Sem responder, a cpp-httplib não chama o registro: o aviso sai daqui.
        const auto desligar = [&](const std::string &resultado, const std::string &chave, const std::string &resumo) {
            semResposta = true;
            Pedido completo;
            completo.hora = Util::DataHora().substr(11, 8);
            completo.servico = servico.rotulo;
            completo.resultado = "Sem resposta (simulação). " + resultado;
            completo.chave = chave;
            completo.resumo = servico.rotulo + ": sem resposta (simulação). " + resumo;
            completo.recebido = pedido.body;
            m_aviso(completo);
        };
        Demorar();
        const ClassSimulacao::Situacao situacao = servico.situacao();
        if (situacao == ClassSimulacao::Situacao::NaoResponder)
        {
            desligar("O pedido não foi processado.", "", "O pedido não foi processado.");
            return;
        }
        try
        {
            const Resposta retorno = servico.atender(ClassSoap::LerPedido(pedido.body, servico.nome), Dono(pedido));
            if (situacao == ClassSimulacao::Situacao::AutorizarSemResponder && servico.grava)
            {
                desligar(retorno.resultado, retorno.chave, retorno.resumo);
                return;
            }
            resposta.set_content(ClassSoap::Resposta(servico.nome, retorno.xml), tipo);
            Anotar(servico.rotulo, retorno.resultado, retorno.chave, servico.rotulo + ": " + retorno.resumo);
        }
        catch (const SoapException &e)
        {
            resposta.status = 400;
            resposta.set_content(ClassSoap::Erro(e.Mensagem()), tipo);
            Anotar(servico.rotulo, "SOAP Fault: " + e.Mensagem(), "", servico.rotulo + ": " + e.Mensagem());
        }
        catch (const std::exception &e)
        {
            resposta.status = 500;
            resposta.set_content(ClassSoap::Erro("Erro interno do MockNFe."), tipo);
            Anotar(servico.rotulo, std::string("Erro interno: ") + e.what(), "",
                   servico.rotulo + ": erro interno: " + e.what());
        }
    });
    servidor.Get("/", [this](const httplib::Request &, httplib::Response &resposta) {
        std::string texto = "MockNFe: simulador da Sefaz, sem valor fiscal.\n\n";
        for (const auto &item : m_servicos)
            texto += item.second.rotulo + "  " + item.second.caminho + "\n";
        resposta.set_content(texto, "text/plain; charset=utf-8");
        Anotar("/", "HTTP 200: lista dos serviços", "", "200 /");
    });
    // Um cabeçalho com zero bytes faz a cpp-httplib fechar a conexão sem mandar nada.
    servidor.set_header_writer([](httplib::Stream &saida, httplib::Headers &cabecalhos) -> ssize_t {
        if (semResposta)
        {
            semResposta = false;
            return 0;
        }
        std::string texto;
        for (const auto &cabecalho : cabecalhos)
            texto += cabecalho.first + ": " + cabecalho.second + "\r\n";
        texto += "\r\n";
        return saida.write(texto.data(), texto.size());
    });
    servidor.set_logger([this](const httplib::Request &pedido, const httplib::Response &resposta) {
        Pedido completo = std::move(pedidoAtual);
        pedidoAtual = Pedido();
        if (completo.servico.empty()) // recusado antes de chegar a um serviço
        {
            completo.servico = pedido.path.empty() ? "?" : pedido.path;
            completo.resultado = "HTTP " + std::to_string(resposta.status) + ": recusado (" + pedido.method + ")";
            completo.resumo = std::to_string(resposta.status) + " " + pedido.method + " " + completo.servico;
        }
        completo.hora = Util::DataHora().substr(11, 8);
        completo.recebido = pedido.body;
        completo.resposta = resposta.body;
        m_aviso(completo);
    });
}
