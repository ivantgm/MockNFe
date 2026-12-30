#include "FramePrincipal.h"

#include "ClassDocZip.h"
#include "ClassException.h"
#include "ClassNotaRecebida.h"
#include "ClassXml.h"
#include "Util.h"

#include <wx/settings.h>
#include <wx/statbox.h>
#include <wx/utils.h>
#include <wx/wupdlock.h>

#include <algorithm>

namespace
{
const wchar_t *const TITULO = L"MockNFe - simulador da Sefaz, sem valor fiscal";

enum Coluna
{
    HORA,
    SERVICO,
    RESULTADO,
    CHAVE
};

// O que não estiver em UTF-8 aparece mesmo assim.
wxString Texto(const std::string &utf8)
{
    wxString texto = wxString::FromUTF8(utf8);
    if (texto.empty() && !utf8.empty())
        texto = wxString(utf8.data(), wxConvISO8859_1, utf8.size());
    texto.Replace(wxString(wxUniChar(0)), wxString(wxUniChar(0x2400))); // o campo pararia no primeiro
    return texto;
}

// Largura de um campo numérico. No GTK, os botões - e + ficam lado a lado e não cabem na do Windows: usa a natural.
int LarguraNumero(int largura)
{
#ifdef __WXGTK__
    (void)largura;
    return -1;
#else
    return largura;
#endif
}

void MostrarErro(const wxString &mensagem, wxWindow *pai)
{
    wxMessageBox(mensagem, "Erro", wxOK | wxICON_ERROR, pai);
}

// Os documentos da distribuição já abertos, um embaixo do outro, ou vazio.
std::string LerDocumentos(const std::string &resposta, bool formatar)
{
    std::string texto;
    try
    {
        for (const DocumentoDfe &documento : ClassDocZip::Ler(resposta))
            texto += "\n\nNSU " + documento.nsu + ", " + documento.esquema + ":\n" +
                     (formatar ? ClassXml::Formatar(documento.xml) : documento.xml);
    }
    catch (const MockException &e)
    {
        texto += "\n\n" + e.Mensagem();
    }
    return texto;
}

void Preencher(wxTextCtrl *campo, const std::string &conteudo, bool formatar)
{
    std::string texto = conteudo;
    if (formatar)
    {
        try
        {
            texto = ClassXml::Formatar(conteudo);
        }
        catch (const MockException &)
        {
            // Não é XML: aparece como veio.
        }
    }
    campo->ChangeValue(Texto(texto));
    campo->SetInsertionPoint(0);
    campo->ShowPosition(0);
}
}

FramePrincipal::FramePrincipal(const ConfigServidor &config, const std::filesystem::path &pasta,
                               const ClassSimulacao::Opcoes &simular)
    : FrameBasico(nullptr, wxID_ANY, TITULO), m_pasta(pasta),
      m_esquemas(ClassEsquemas::Pasta()), m_sefaz(pasta / "mocknfe.db", m_esquemas, m_simulacao),
      m_servidor(config, m_sefaz, m_simulacao, [this](const Pedido &pedido) { IncluirPedido(pedido); })
{
    m_simulacao.Mudar([&simular](ClassSimulacao::Opcoes &opcoes) { opcoes = simular; });
    wxPanel *topo = CriarTopo();

    m_divisaoResultado = new wxSplitterWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxSP_LIVE_UPDATE | wxSP_3D);
    wxSplitterWindow *divisao =
        new wxSplitterWindow(m_divisaoResultado, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxSP_LIVE_UPDATE | wxSP_3D);
    m_lista = new wxListCtrl(divisao, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxLC_REPORT | wxLC_SINGLE_SEL);
    m_lista->InsertColumn(HORA, "Hora", wxLIST_FORMAT_LEFT, FromDIP(65));
    m_lista->InsertColumn(SERVICO, L"Serviço", wxLIST_FORMAT_LEFT, FromDIP(205));
    m_lista->InsertColumn(RESULTADO, "Resultado", wxLIST_FORMAT_LEFT, FromDIP(375));
    m_lista->InsertColumn(CHAVE, "Chave", wxLIST_FORMAT_LEFT, FromDIP(300));
    m_lista->Bind(wxEVT_LIST_ITEM_SELECTED, [this](wxListEvent &) { MostrarSelecionado(); });

    wxSplitterWindow *textos =
        new wxSplitterWindow(divisao, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxSP_LIVE_UPDATE | wxSP_3D);
    wxPanel *recebido = CriarTexto(textos, "Recebido", m_txtRecebido);
    wxPanel *resposta = CriarTexto(textos, "Resposta", m_txtResposta);

    wxBoxSizer *principal = new wxBoxSizer(wxVERTICAL);
    principal->Add(topo, 0, wxEXPAND);
    principal->Add(m_divisaoResultado, 1, wxEXPAND);
    wxPanel *resultado = CriarResultado(m_divisaoResultado);
    SetSizer(principal);

    divisao->SetMinimumPaneSize(FromDIP(70));
    textos->SetMinimumPaneSize(FromDIP(120));
    divisao->SetSashGravity(0.3);
    textos->SetSashGravity(0.6);
    m_divisaoResultado->SetMinimumPaneSize(m_alturas[0]);
    m_divisaoResultado->SetSashGravity(1);
    SetMinClientSize(wxSize(topo->GetBestSize().x, topo->GetBestSize().y + FromDIP(310)));
    SetClientSize(FromDIP(wxSize(1000, 770)));
    // Cada divisão é feita com a janela já no tamanho final, senão o SashGravity muda a posição.
    Layout();
    m_divisaoResultado->SplitHorizontally(divisao, resultado, -m_alturas[0]);
    m_divisaoResultado->UpdateSize();
    divisao->SplitHorizontally(m_lista, textos, FromDIP(190));
    divisao->UpdateSize();
    textos->SplitVertically(recebido, resposta, FromDIP(590));

    Bind(wxEVT_CLOSE_WINDOW, &FramePrincipal::OnFechar, this);
    MudarSituacao(Situacao::Parado);
    m_lista->SetFocus();
}

FramePrincipal::~FramePrincipal()
{
    if (m_parando.joinable())
        m_parando.join();
    m_servidor.Parar();
}

wxPanel *FramePrincipal::CriarTopo()
{
    wxPanel *painel = new wxPanel(this);
    m_lblSituacao = new wxStaticText(painel, wxID_ANY, "Parado");
    m_lblSituacao->SetFont(m_lblSituacao->GetFont().Bold());
    m_edtPorta = new wxSpinCtrl(painel, wxID_ANY, wxEmptyString, wxDefaultPosition, FromDIP(wxSize(LarguraNumero(75), -1)),
                                wxSP_ARROW_KEYS, 1, 65535, m_servidor.Porta());
    m_btnIniciar = new wxButton(painel, wxID_ANY, "&Iniciar");
    wxButton *limpar = new wxButton(painel, wxID_ANY, "&Limpar");
    wxButton *receber = new wxButton(painel, wxID_ANY, "&Nota recebida...");
    receber->SetToolTip(L"Um fornecedor fictício emite notas para a sua empresa, para testar a distribuição e a manifestação.");
    wxButton *pasta = new wxButton(painel, wxID_ANY, "&Abrir pasta dos dados");
    m_chkFormatar = new wxCheckBox(painel, wxID_ANY, "&Formatar XML");
    m_chkFormatar->SetValue(true);

    const int borda = FromDIP(4);
    wxBoxSizer *controles = new wxBoxSizer(wxHORIZONTAL);
    controles->Add(new wxStaticText(painel, wxID_ANY, "Porta:"), 0, wxALIGN_CENTER_VERTICAL | wxALL, borda);
    controles->Add(m_edtPorta, 0, wxALIGN_CENTER_VERTICAL | wxALL, borda);
    controles->Add(m_btnIniciar, 0, wxALIGN_CENTER_VERTICAL | wxALL, borda);
    controles->Add(limpar, 0, wxALIGN_CENTER_VERTICAL | wxALL, borda);
    controles->Add(receber, 0, wxALIGN_CENTER_VERTICAL | wxALL, borda);
    controles->Add(pasta, 0, wxALIGN_CENTER_VERTICAL | wxALL, borda);
    controles->Add(m_chkFormatar, 0, wxALIGN_CENTER_VERTICAL | wxALL, borda);

    wxBoxSizer *sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(m_lblSituacao, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 2 * borda);
    sizer->Add(controles, 0, wxALL, borda);
    sizer->Add(CriarCsc(painel), 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 2 * borda);
    sizer->Add(CriarSimulacao(painel), 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 2 * borda);
    painel->SetSizer(sizer);

    m_btnIniciar->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) {
        if (m_situacao == Situacao::Parado)
            Iniciar();
        else if (m_situacao == Situacao::Ativo)
            Parar();
    });
    limpar->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { Limpar(); });
    receber->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { ReceberNotas(); });
    pasta->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { AbrirPasta(); });
    m_chkFormatar->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent &) { MostrarSelecionado(); });
    return painel;
}

wxSizer *FramePrincipal::CriarCsc(wxWindow *pai)
{
    const ClassSimulacao::Opcoes opcoes = m_simulacao.Ler();
    m_edtIdCsc = new wxSpinCtrl(pai, wxID_ANY, wxEmptyString, wxDefaultPosition, FromDIP(wxSize(LarguraNumero(75), -1)), wxSP_ARROW_KEYS, 1,
                                ClassSimulacao::ID_CSC_MAXIMO, opcoes.idCsc);
    m_edtCsc = new wxTextCtrl(pai, wxID_ANY, Texto(opcoes.csc));
    m_edtCsc->SetMaxLength(100);
    m_edtCsc->SetToolTip(L"O código de segurança do QR Code versão 2 da NFC-e. No ERP, use o mesmo.");
    const auto mudar = [this] {
        Simular([this](ClassSimulacao::Opcoes &o) { o.idCsc = m_edtIdCsc->GetValue(); });
    };
    m_edtIdCsc->Bind(wxEVT_SPINCTRL, [mudar](wxSpinEvent &) { mudar(); });
    m_edtIdCsc->Bind(wxEVT_TEXT, [mudar](wxCommandEvent &) { mudar(); });
    m_edtCsc->Bind(wxEVT_TEXT, [this](wxCommandEvent &) {
        Simular([this](ClassSimulacao::Opcoes &o) { o.csc = wxString(m_edtCsc->GetValue()).Trim().Trim(false).utf8_string(); });
    });

    const int borda = FromDIP(3);
    wxBoxSizer *sizer = new wxBoxSizer(wxHORIZONTAL);
    sizer->Add(new wxStaticText(pai, wxID_ANY, "CSC da NFC-e, identificador:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, borda);
    sizer->Add(m_edtIdCsc, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 2 * borda);
    sizer->Add(new wxStaticText(pai, wxID_ANY, L"Código:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, borda);
    sizer->Add(m_edtCsc, 1, wxALIGN_CENTER_VERTICAL);
    return sizer;
}

wxSizer *FramePrincipal::CriarSimulacao(wxWindow *pai)
{
    using Opcoes = ClassSimulacao::Opcoes;
    wxStaticBoxSizer *grupo = new wxStaticBoxSizer(wxVERTICAL, pai, "Simular");
    wxWindow *caixa = grupo->GetStaticBox();
    const auto numero = [this, caixa](int minimo, int maximo, int largura) {
        return new wxSpinCtrl(caixa, wxID_ANY, wxEmptyString, wxDefaultPosition, FromDIP(wxSize(LarguraNumero(largura), -1)),
                              wxSP_ARROW_KEYS, minimo, maximo, minimo);
    };

    // Na ordem dos valores da ClassSimulacao.
    m_cmbSituacao = new wxChoice(caixa, wxID_ANY);
    m_cmbSituacao->Append("Normal");
    m_cmbSituacao->Append("Paralisado momentaneamente (108)");
    m_cmbSituacao->Append(L"Paralisado sem previsão (109)");
    m_cmbSituacao->Append(L"Não responder");
    m_cmbSituacao->Append(L"Autorizar e não responder");
    m_cmbOnde = new wxChoice(caixa, wxID_ANY);
    m_cmbOnde->Append("Todos");
    m_cmbOnde->Append(L"Só NF-e");
    m_cmbOnde->Append(L"Só NFC-e");
    m_cmbOnde->Append(L"Só Ambiente Nacional");
    m_cmbOnde->SetToolTip(L"Onde a situação vale. A contingência, SVC-AN e SVC-RS, continua atendendo.");
    m_edtDemora = numero(0, ClassSimulacao::DEMORA_MAXIMA, 55);
    m_cmbRejeitar = new wxChoice(caixa, wxID_ANY);
    m_cmbRejeitar->Append(L"Não");
    m_cmbRejeitar->Append(L"Só o próximo");
    m_cmbRejeitar->Append("Todos");
    m_cmbRejeitar->SetToolTip(L"Vale para notas, eventos e inutilizações.");
    m_edtCodigo = numero(ClassSimulacao::CODIGO_MINIMO, ClassSimulacao::CODIGO_MAXIMO, 65);
    m_edtMotivo = new wxTextCtrl(caixa, wxID_ANY);
    m_edtMotivo->SetMaxLength(255);
    m_edtRecibo = numero(0, ClassSimulacao::CONSULTAS_MAXIMO, 50);
    m_chkCnpj = new wxCheckBox(caixa, wxID_ANY, "&Conferir o CNPJ do certificado");
    m_chkSvc = new wxCheckBox(caixa, wxID_ANY, "&SVC desativada (114)");
    m_chkSvc->SetToolTip(L"Os endereços da contingência, SVC-AN e SVC-RS, deixam de atender.");
    wxButton *normal = new wxButton(caixa, wxID_ANY, "&Voltar ao normal");
    m_lblSimulacao = new wxStaticText(caixa, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize,
                                      wxST_NO_AUTORESIZE | wxST_ELLIPSIZE_END);

    const int borda = FromDIP(3);
    const auto linha = [grupo, caixa, borda](std::initializer_list<std::pair<wxString, wxWindow *>> itens, wxWindow *cresce) {
        wxBoxSizer *sizer = new wxBoxSizer(wxHORIZONTAL);
        for (const auto &item : itens)
        {
            if (!item.first.empty())
                sizer->Add(new wxStaticText(caixa, wxID_ANY, item.first), 0, wxALIGN_CENTER_VERTICAL | wxALL, borda);
            if (item.second)
                sizer->Add(item.second, item.second == cresce ? 1 : 0, wxALIGN_CENTER_VERTICAL | wxALL, borda);
        }
        grupo->Add(sizer, 0, wxEXPAND);
    };
    linha({{L"Situação:", m_cmbSituacao}, {"em", m_cmbOnde}, {"Demora:", m_edtDemora}, {"segundos", nullptr}}, nullptr);
    linha({{"Rejeitar:", m_cmbRejeitar}, {L"Código:", m_edtCodigo}, {"Motivo:", m_edtMotivo}}, m_edtMotivo);
    linha({{"Recibo em processamento (105) nas primeiras", m_edtRecibo}, {"consultas", nullptr}, {"", m_chkCnpj}}, nullptr);
    grupo->Add(CriarConsumo(caixa), 0, wxEXPAND);
    linha({{"", m_chkSvc}, {"", m_lblSimulacao}, {"", normal}}, m_lblSimulacao);

    m_cmbSituacao->Bind(wxEVT_CHOICE, [this](wxCommandEvent &) {
        Simular([this](Opcoes &o) { o.situacao = static_cast<ClassSimulacao::Situacao>(m_cmbSituacao->GetSelection()); });
    });
    m_cmbOnde->Bind(wxEVT_CHOICE, [this](wxCommandEvent &) {
        Simular([this](Opcoes &o) { o.onde = static_cast<ClassSimulacao::Onde>(m_cmbOnde->GetSelection()); });
    });
    m_cmbRejeitar->Bind(wxEVT_CHOICE, [this](wxCommandEvent &) {
        Simular([this](Opcoes &o) { o.rejeitar = static_cast<ClassSimulacao::Rejeitar>(m_cmbRejeitar->GetSelection()); });
    });
    // O wxEVT_TEXT vem a cada número digitado, e o wxEVT_SPINCTRL, das setas.
    const auto aoMudar = [this](wxSpinCtrl *campo, int Opcoes::*opcao) {
        const auto mudar = [this, campo, opcao] { Simular([campo, opcao](Opcoes &o) { o.*opcao = campo->GetValue(); }); };
        campo->Bind(wxEVT_SPINCTRL, [mudar](wxSpinEvent &) { mudar(); });
        campo->Bind(wxEVT_TEXT, [mudar](wxCommandEvent &) { mudar(); });
    };
    MostrarSimulacao(); // antes dos eventos dos números
    aoMudar(m_edtDemora, &Opcoes::demora);
    aoMudar(m_edtCodigo, &Opcoes::codigo);
    aoMudar(m_edtRecibo, &Opcoes::consultasRecibo);
    m_edtMotivo->Bind(wxEVT_TEXT, [this](wxCommandEvent &) {
        Simular([this](Opcoes &o) { o.motivo = m_edtMotivo->GetValue().utf8_string(); });
    });
    m_chkCnpj->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent &) {
        Simular([this](Opcoes &o) { o.conferirCnpj = m_chkCnpj->GetValue(); });
    });
    m_chkSvc->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent &) {
        Simular([this](Opcoes &o) { o.svcDesativada = m_chkSvc->GetValue(); });
    });
    normal->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) {
        m_simulacao.Mudar([](Opcoes &o) {
            Opcoes inicial;
            inicial.idCsc = o.idCsc;
            inicial.csc = o.csc;
            o = inicial;
        });
        m_sefaz.LiberarConsumo();
        MostrarSimulacao();
    });
    return grupo;
}

wxSizer *FramePrincipal::CriarConsumo(wxWindow *pai)
{
    using Opcoes = ClassSimulacao::Opcoes;
    m_chkConsumo = new wxCheckBox(pai, wxID_ANY, "C&onsumo indevido (656)");
    m_chkConsumo->SetToolTip(L"Na distribuição de DF-e, bloqueia quem consulta de novo sem esperar, fora da sequência do ultNSU "
                             L"ou mais de 20 vezes por chave ou NSU.");
    m_edtBloqueio = new wxSpinCtrl(pai, wxID_ANY, wxEmptyString, wxDefaultPosition, FromDIP(wxSize(LarguraNumero(60), -1)),
                                   wxSP_ARROW_KEYS, 1, ClassSimulacao::BLOQUEIO_MAXIMO / 60, 60);
    wxButton *liberar = new wxButton(pai, wxID_ANY, "Li&berar consultas");
    liberar->SetToolTip(L"Tira o bloqueio de todos, sem esperar o tempo.");

    m_chkConsumo->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent &) {
        Simular([this](Opcoes &o) { o.consumoIndevido = m_chkConsumo->GetValue(); });
    });
    const auto mudar = [this] { Simular([this](Opcoes &o) { o.tempoBloqueio = m_edtBloqueio->GetValue() * 60; }); };
    m_edtBloqueio->Bind(wxEVT_SPINCTRL, [mudar](wxSpinEvent &) { mudar(); });
    m_edtBloqueio->Bind(wxEVT_TEXT, [this, mudar](wxCommandEvent &) {
        // Ao abrir, com um tempo da linha de comando que não é em minutos inteiros, o campo mostra só o mais próximo.
        if (m_edtBloqueio->GetValue() != (m_simulacao.Ler().tempoBloqueio + 59) / 60)
            mudar();
    });
    liberar->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { m_sefaz.LiberarConsumo(); });

    const int borda = FromDIP(3);
    wxBoxSizer *sizer = new wxBoxSizer(wxHORIZONTAL);
    sizer->Add(m_chkConsumo, 0, wxALIGN_CENTER_VERTICAL | wxALL, borda);
    sizer->Add(new wxStaticText(pai, wxID_ANY, L"na distribuição, com bloqueio de"), 0, wxALIGN_CENTER_VERTICAL | wxALL, borda);
    sizer->Add(m_edtBloqueio, 0, wxALIGN_CENTER_VERTICAL | wxALL, borda);
    sizer->Add(new wxStaticText(pai, wxID_ANY, "minutos"), 0, wxALIGN_CENTER_VERTICAL | wxALL, borda);
    sizer->Add(liberar, 0, wxALIGN_CENTER_VERTICAL | wxALL, borda);
    return sizer;
}

void FramePrincipal::Simular(const std::function<void(ClassSimulacao::Opcoes &)> &mudanca)
{
    m_simulacao.Mudar(mudanca);
    MostrarResumo();
}

void FramePrincipal::MostrarSimulacao()
{
    const ClassSimulacao::Opcoes opcoes = m_simulacao.Ler();
    m_cmbSituacao->SetSelection(static_cast<int>(opcoes.situacao));
    m_cmbOnde->SetSelection(static_cast<int>(opcoes.onde));
    m_edtDemora->SetValue(opcoes.demora);
    m_cmbRejeitar->SetSelection(static_cast<int>(opcoes.rejeitar));
    m_edtCodigo->SetValue(opcoes.codigo);
    m_edtMotivo->ChangeValue(Texto(opcoes.motivo));
    m_edtRecibo->SetValue(opcoes.consultasRecibo);
    m_chkCnpj->SetValue(opcoes.conferirCnpj);
    m_chkSvc->SetValue(opcoes.svcDesativada);
    m_chkConsumo->SetValue(opcoes.consumoIndevido);
    m_edtBloqueio->SetValue((opcoes.tempoBloqueio + 59) / 60);
    MostrarResumo();
}

void FramePrincipal::MostrarResumo()
{
    const wxString resumo = Texto(m_simulacao.Ler().Resumo());
    const bool ligada = !resumo.empty();
    m_lblSimulacao->SetFont(ligada ? GetFont().Bold() : GetFont());
    m_lblSimulacao->SetForegroundColour(ligada ? wxColour(190, 80, 0) : wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT));
    m_lblSimulacao->SetLabelText(ligada ? L"SIMULAÇÃO LIGADA: " + resumo : wxString(L"Nenhuma simulação ligada."));
    m_lblSimulacao->SetToolTip(resumo);
    m_lblSimulacao->Refresh();
    SetTitle(ligada ? wxString(L"[SIMULAÇÃO] ") + TITULO : wxString(TITULO));
}

wxPanel *FramePrincipal::CriarResultado(wxWindow *pai)
{
    // Na lista não cabe o detalhe de um erro de esquema, nem os documentos da distribuição.
    wxPanel *painel = new wxPanel(pai);
    m_txtResultado = new wxTextCtrl(painel, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize,
                                    wxTE_MULTILINE | wxTE_READONLY | wxTE_RICH2);
    wxStaticText *titulo = new wxStaticText(painel, wxID_ANY, "Resultado");
    const int borda = FromDIP(4);
    wxBoxSizer *sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(titulo, 0, wxALL, borda);
    sizer->Add(m_txtResultado, 1, wxEXPAND);
    painel->SetSizer(sizer);

    m_alturas[0] = titulo->GetBestSize().y + 2 * borda + m_txtResultado->GetSizeFromTextSize(-1, 3 * GetCharHeight()).y;
    m_alturas[1] = FromDIP(300);
    m_divisaoResultado->Bind(wxEVT_SPLITTER_SASH_POS_CHANGED, [this](wxSplitterEvent &event) {
        event.Skip();
        if (event.GetEventObject() == m_divisaoResultado) // o evento das outras divisões também passa por aqui
            m_alturas[m_comDocumentos] = m_divisaoResultado->GetClientSize().y - event.GetSashPosition();
    });
    return painel;
}

void FramePrincipal::AcertarResultado(bool documentos)
{
    if (documentos == m_comDocumentos)
        return;
    m_comDocumentos = documentos;
    // Sobra sempre um pedaço da lista e dos textos.
    const int altura = std::min(m_alturas[documentos], m_divisaoResultado->GetClientSize().y - FromDIP(150));
    m_divisaoResultado->SetSashPosition(-std::max(altura, m_alturas[0]));
}

wxPanel *FramePrincipal::CriarTexto(wxWindow *pai, const wxString &titulo, wxTextCtrl *&texto)
{
    wxPanel *painel = new wxPanel(pai);
    // Com wxTE_RICH2, uma linha muito comprida, como a de um lote sem quebras, aparece inteira.
    texto = new wxTextCtrl(painel, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize,
                           wxTE_MULTILINE | wxTE_READONLY | wxTE_DONTWRAP | wxTE_RICH2);
    texto->SetFont(wxFont(wxFontInfo(10).Family(wxFONTFAMILY_TELETYPE)));
    wxBoxSizer *sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(new wxStaticText(painel, wxID_ANY, titulo), 0, wxALL, FromDIP(4));
    sizer->Add(texto, 1, wxEXPAND);
    painel->SetSizer(sizer);
    return painel;
}

void FramePrincipal::MudarSituacao(Situacao situacao)
{
    m_situacao = situacao;
    m_lblSituacao->SetLabel(situacao == Situacao::Ativo     ? "No ar em " + Texto(m_servidor.Endereco())
                            : situacao == Situacao::Parando ? wxString("Parando...")
                                                            : wxString("Parado"));
    m_lblSituacao->SetForegroundColour(situacao == Situacao::Ativo ? wxColour(0, 110, 0) : wxColour(170, 0, 0));
    m_lblSituacao->Refresh();
    m_btnIniciar->SetLabel(situacao == Situacao::Parado ? "&Iniciar" : "&Parar");
    m_btnIniciar->Enable(situacao != Situacao::Parando);
    m_edtPorta->Enable(situacao == Situacao::Parado);
}

void FramePrincipal::Iniciar()
{
    try
    {
        wxBusyCursor ampulheta;
        m_servidor.SetPorta(m_edtPorta->GetValue());
        m_servidor.Iniciar();
        MudarSituacao(Situacao::Ativo);
    }
    catch (const MockException &e)
    {
        MudarSituacao(Situacao::Parado);
        MostrarErro(Texto(e.Mensagem()), this);
    }
}

void FramePrincipal::Parar()
{
    MudarSituacao(Situacao::Parando);
    if (m_parando.joinable())
        m_parando.join(); // a anterior, que já acabou
    m_parando = std::thread([this] {
        m_servidor.Parar();
        CallAfter([this] { MudarSituacao(Situacao::Parado); });
    });
}

void FramePrincipal::Limpar()
{
    m_pedidos.clear();
    m_lista->DeleteAllItems();
    m_txtRecebido->Clear();
    m_txtResposta->Clear();
    m_txtResultado->Clear();
    AcertarResultado(false);
}

void FramePrincipal::AbrirPasta()
{
    const wxString pasta = Texto(Util::Texto(std::filesystem::absolute(m_pasta)));
    if (!wxLaunchDefaultApplication(pasta))
        MostrarErro(L"Não foi possível abrir a pasta " + pasta + ".", this);
}

void FramePrincipal::ReceberNotas()
{
    FrameNotaRecebida frame(this, m_recebida);
    if (frame.ShowModal() != wxID_OK)
        return;
    m_recebida = frame.Ler();
    try
    {
        wxBusyCursor ampulheta;
        for (int i = 0; i < m_recebida.quantidade; ++i)
        {
            const ClassNotaTeste nota = ClassNotaRecebida::Criar(m_recebida.documento, m_recebida.centavos);
            Pedido pedido;
            pedido.hora = Util::DataHora().substr(11, 8);
            pedido.servico = "Nota recebida";
            pedido.recebido = ClassNotaTeste::Envio({nota.xml}, true);
            const Resposta resposta = m_sefaz.Autorizar(pedido.recebido, ClassSefaz::Autorizador::Normal);
            pedido.resposta = resposta.xml;
            pedido.resultado = resposta.resultado;
            pedido.chave = nota.chave;
            IncluirPedido(pedido);
        }
    }
    catch (const MockException &e)
    {
        MostrarErro(Texto(e.Mensagem()), this);
    }
}

void FramePrincipal::IncluirPedido(const Pedido &pedido)
{
    std::lock_guard<std::mutex> trava(m_mutex);
    m_novos.push_back(pedido);
    if (m_novos.size() == 1) // senão, a janela já foi avisada
        CallAfter([this] { IncluirNovos(); });
}

void FramePrincipal::IncluirNovos()
{
    std::vector<Pedido> novos;
    {
        std::lock_guard<std::mutex> trava(m_mutex);
        novos.swap(m_novos);
    }
    if (novos.empty())
        return;

    const int selecionado = Selecionado();
    const bool seguir = selecionado == wxNOT_FOUND || selecionado == m_lista->GetItemCount() - 1;
    {
        wxWindowUpdateLocker bloqueio(m_lista);
        for (Pedido &pedido : novos)
        {
            const long linha = m_lista->InsertItem(m_lista->GetItemCount(), Texto(pedido.hora));
            m_lista->SetItem(linha, SERVICO, Texto(pedido.servico));
            m_lista->SetItem(linha, RESULTADO, Texto(pedido.resultado));
            m_lista->SetItem(linha, CHAVE, Texto(pedido.chave));
            m_pedidos.push_back(std::move(pedido));
        }
        while (m_pedidos.size() > MAXIMO_PEDIDOS)
        {
            m_lista->DeleteItem(0);
            m_pedidos.pop_front();
        }
    }
    // A próxima rejeição pode ter sido usada agora.
    if (static_cast<int>(m_simulacao.Ler().rejeitar) != m_cmbRejeitar->GetSelection())
    {
        m_cmbRejeitar->SetSelection(static_cast<int>(m_simulacao.Ler().rejeitar));
        MostrarResumo();
    }
    // Quem escolheu um pedido antigo continua nele, até ele sair da memória.
    if (seguir || Selecionado() == wxNOT_FOUND)
        Selecionar(m_lista->GetItemCount() - 1);
}

int FramePrincipal::Selecionado() const
{
    return static_cast<int>(m_lista->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED));
}

void FramePrincipal::Selecionar(int linha)
{
    const long estado = wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED;
    m_lista->SetItemState(linha, estado, estado); // o evento da lista mostra os textos
    m_lista->EnsureVisible(linha);
}

void FramePrincipal::MostrarSelecionado()
{
    const int linha = Selecionado();
    if (linha < 0 || linha >= static_cast<int>(m_pedidos.size()))
        return;
    const Pedido &pedido = m_pedidos[static_cast<size_t>(linha)];
    wxWindowUpdateLocker bloqueio(this);
    Preencher(m_txtRecebido, pedido.recebido, m_chkFormatar->GetValue());
    Preencher(m_txtResposta, pedido.resposta, m_chkFormatar->GetValue());
    const std::string documentos = LerDocumentos(pedido.resposta, m_chkFormatar->GetValue());
    // No Windows, o Resultado cresce antes, para começar mostrando o texto desde o alto.
    AcertarResultado(!documentos.empty());
    m_txtResultado->ChangeValue(Texto(pedido.resultado + documentos));
    m_txtResultado->SetInsertionPoint(0);
    m_txtResultado->ShowPosition(0);
}

void FramePrincipal::OnFechar(wxCloseEvent &)
{
    // Os pedidos em andamento terminam antes, com a janela já escondida.
    Hide();
    if (m_parando.joinable())
        m_parando.join();
    m_servidor.Parar();
    Destroy();
}
