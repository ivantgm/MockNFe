#pragma once

#include "ClassServidor.h"
#include "FrameBasico.h"
#include "FrameNotaRecebida.h"

#include <wx/choice.h>
#include <wx/listctrl.h>
#include <wx/spinctrl.h>
#include <wx/splitter.h>

#include <deque>
#include <mutex>

// Janela do MockNFe: liga e desliga o servidor e mostra o que ele recebe e responde.
class FramePrincipal : public FrameBasico<wxFrame>
{
public:
    static constexpr size_t MAXIMO_PEDIDOS = 500; // os mais antigos saem da memória

    // Os certificados e o banco já precisam existir na pasta.
    FramePrincipal(const ConfigServidor &config, const std::filesystem::path &pasta, const ClassSimulacao::Opcoes &simular);
    ~FramePrincipal() override;

    // Mostra o erro, se houver, e deixa a pessoa escolher outra porta.
    void Iniciar();

private:
    enum class Situacao
    {
        Parado,
        Ativo,
        Parando
    };

    wxPanel *CriarTopo();
    wxSizer *CriarCsc(wxWindow *pai);
    wxSizer *CriarSimulacao(wxWindow *pai);
    // Cada controle muda só a opção dele, na hora.
    void Simular(const std::function<void(ClassSimulacao::Opcoes &)> &mudanca);
    void MostrarSimulacao(); // acerta os controles pelo que está valendo
    void MostrarResumo();
    // O 656 da distribuição de DF-e.
    wxSizer *CriarConsumo(wxWindow *pai);
    // O quadro de baixo, que cresce quando há documentos da distribuição.
    wxPanel *CriarResultado(wxWindow *pai);
    void AcertarResultado(bool documentos);
    wxPanel *CriarTexto(wxWindow *pai, const wxString &titulo, wxTextCtrl *&texto);
    void MudarSituacao(Situacao situacao);
    void Parar();
    void Limpar();
    void AbrirPasta();
    // Pede os dados e autoriza notas de um fornecedor fictício para a empresa.
    void ReceberNotas();
    void IncluirPedido(const Pedido &pedido);
    void IncluirNovos();
    int Selecionado() const;
    void Selecionar(int linha);
    void MostrarSelecionado();
    void OnFechar(wxCloseEvent &event);

    std::filesystem::path m_pasta;
    ClassEsquemas m_esquemas;
    ClassSimulacao m_simulacao;
    ClassSefaz m_sefaz;
    std::thread m_parando; // o Parar() pode demorar, e a janela não pode travar
    Situacao m_situacao = Situacao::Parado;
    std::deque<Pedido> m_pedidos; // na ordem das linhas da lista

    // Os pedidos chegam nas threads do servidor e esperam aqui até a janela os pegar.
    std::mutex m_mutex;
    std::vector<Pedido> m_novos;

    wxStaticText *m_lblSituacao;
    wxSpinCtrl *m_edtPorta;
    wxButton *m_btnIniciar;
    wxCheckBox *m_chkFormatar;
    wxChoice *m_cmbSituacao;
    wxSpinCtrl *m_edtDemora;
    wxChoice *m_cmbRejeitar;
    wxSpinCtrl *m_edtCodigo;
    wxTextCtrl *m_edtMotivo;
    wxSpinCtrl *m_edtRecibo;
    wxCheckBox *m_chkCnpj;
    wxCheckBox *m_chkSvc;
    wxChoice *m_cmbOnde;
    wxCheckBox *m_chkConsumo;
    wxSpinCtrl *m_edtBloqueio;
    wxSpinCtrl *m_edtIdCsc;
    wxTextCtrl *m_edtCsc;
    wxStaticText *m_lblSimulacao;
    wxListCtrl *m_lista;
    wxTextCtrl *m_txtRecebido;
    wxTextCtrl *m_txtResposta;
    wxTextCtrl *m_txtResultado;
    wxSplitterWindow *m_divisaoResultado;
    int m_alturas[2]; // do Resultado, sem e com documentos: a que a pessoa arrastar
    bool m_comDocumentos = false;
    FrameNotaRecebida::Dados m_recebida; // os da última vez

    ClassServidor m_servidor; // o último: para antes de o resto ser destruído
};
