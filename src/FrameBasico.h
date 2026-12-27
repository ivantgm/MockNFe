#pragma once

#include <wx/wx.h>

#include <utility>

#ifdef __WXMSW__
#include <wx/msw/wrapwin.h>
#endif

// Base das telas, como a do ERP. O Alt+letra funciona nos botões e caixas de marcar de
// qualquer painel da tela: o Windows só procura no painel que está com o foco.
template <class TJanela>
class FrameBasico : public TJanela
{
public:
    template <class... Args>
    explicit FrameBasico(Args &&...args) : TJanela(std::forward<Args>(args)...)
    {
        // O CHAR_HOOK chega aqui antes do controle que está com o foco.
        this->Bind(wxEVT_CHAR_HOOK, &FrameBasico::OnTecla, this);
        this->Bind(wxEVT_SHOW, [this](wxShowEvent &event) {
            event.Skip();
#ifdef __WXMSW__
            // Mostra o sublinhado dos atalhos desde o começo.
            if (event.IsShown())
                ::SendMessage(this->GetHandle(), WM_CHANGEUISTATE, MAKEWPARAM(UIS_CLEAR, UISF_HIDEACCEL), 0);
#endif
        });
    }

private:
    static wxControl *ControleDoAtalho(const wxWindow *pai, wxChar letra)
    {
        for (wxWindow *janela : pai->GetChildren())
        {
            if (janela->IsTopLevel() || !janela->IsShown() || !janela->IsThisEnabled())
                continue;
            wxControl *controle = wxDynamicCast(janela, wxButton);
            if (!controle)
                controle = wxDynamicCast(janela, wxCheckBox);
            if (controle && wxString(letra).IsSameAs(controle->GetLabel().AfterFirst('&').Left(1), false))
                return controle;
            if (wxControl *dentro = ControleDoAtalho(janela, letra))
                return dentro;
        }
        return nullptr;
    }

    void OnTecla(wxKeyEvent &event)
    {
        const int tecla = event.GetKeyCode();
        wxControl *controle = nullptr;
        if (event.GetModifiers() == wxMOD_ALT && tecla > ' ' && tecla < 127)
            controle = ControleDoAtalho(this, static_cast<wxChar>(tecla));
        if (!controle)
        {
            event.Skip();
            return;
        }
        wxCheckBox *caixa = wxDynamicCast(controle, wxCheckBox);
        if (caixa)
            caixa->SetValue(!caixa->GetValue());
        wxCommandEvent clique(caixa ? wxEVT_CHECKBOX : wxEVT_BUTTON, controle->GetId());
        clique.SetEventObject(controle);
        clique.SetInt(caixa && caixa->GetValue());
        wxPostEvent(controle, clique);
    }
};
