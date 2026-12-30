#include "FrameNotaRecebida.h"

#include "ClassException.h"
#include "ClassNotaRecebida.h"

FrameNotaRecebida::FrameNotaRecebida(wxWindow *pai, const Dados &dados)
    : FrameBasico(pai, wxID_ANY, "Nota recebida"), m_dados(dados)
{
    m_edtDocumento = new wxTextCtrl(this, wxID_ANY, wxString::FromUTF8(dados.documento));
    m_edtDocumento->SetToolTip(L"O CNPJ ou o CPF de quem recebe, com ou sem os sinais. O CNPJ pode ter letras.");
    m_edtQuantidade = new wxSpinCtrl(this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize, wxSP_ARROW_KEYS, 1,
                                     ClassNotaRecebida::QUANTIDADE_MAXIMA, dados.quantidade);
    m_edtValor = new wxTextCtrl(this, wxID_ANY, wxString::Format("%lld,%02lld", dados.centavos / 100, dados.centavos % 100));

    const int borda = FromDIP(5);
    wxStaticText *explicacao =
        new wxStaticText(this, wxID_ANY, L"Um fornecedor fictício emite as notas para a sua empresa, e elas aparecem na "
                                         L"distribuição de DF-e. Use o CNPJ que está no cadastro da empresa, no ERP.");
    explicacao->Wrap(FromDIP(380));
    wxFlexGridSizer *campos = new wxFlexGridSizer(2, borda, borda);
    campos->AddGrowableCol(1);
    const auto campo = [this, campos](const wxString &titulo, wxWindow *controle, int estica) {
        campos->Add(new wxStaticText(this, wxID_ANY, titulo), 0, wxALIGN_CENTER_VERTICAL);
        campos->Add(controle, 0, estica);
    };
    campo("CNPJ ou CPF da empresa:", m_edtDocumento, wxEXPAND);
    campo("Quantidade de notas:", m_edtQuantidade, 0);
    campo("Valor de cada uma, em reais:", m_edtValor, 0);

    wxButton *criar = new wxButton(this, wxID_ANY, "C&riar");
    wxButton *cancelar = new wxButton(this, wxID_CANCEL, "&Cancelar");
    criar->SetDefault();
    wxBoxSizer *botoes = new wxBoxSizer(wxHORIZONTAL);
    botoes->AddStretchSpacer();
    botoes->Add(criar, 0, wxRIGHT, borda);
    botoes->Add(cancelar);

    wxBoxSizer *sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(explicacao, 0, wxALL, 2 * borda);
    sizer->Add(campos, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 2 * borda);
    sizer->Add(botoes, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 2 * borda);
    SetSizerAndFit(sizer);
    CentreOnParent();
    m_edtDocumento->SetFocus();

    criar->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { Confirmar(); });
}

void FrameNotaRecebida::Confirmar()
{
    wxTextCtrl *campo = m_edtDocumento;
    try
    {
        Dados dados;
        dados.documento = ClassNotaRecebida::LerDocumento(campo->GetValue().utf8_string());
        campo = m_edtValor;
        dados.centavos = ClassNotaRecebida::LerValor(campo->GetValue().utf8_string());
        dados.quantidade = m_edtQuantidade->GetValue();
        m_dados = dados;
        EndModal(wxID_OK);
    }
    catch (const MockException &e)
    {
        wxMessageBox(wxString::FromUTF8(e.Mensagem()), "Erro", wxOK | wxICON_ERROR, this);
        campo->SetFocus();
        campo->SelectAll();
    }
}
