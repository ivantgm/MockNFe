#pragma once

#include "FrameBasico.h"

#include <wx/spinctrl.h>

#include <string>

// Pede os dados das notas que um fornecedor fictício vai emitir para a empresa.
class FrameNotaRecebida : public FrameBasico<wxDialog>
{
public:
    struct Dados
    {
        std::string documento; // CNPJ ou CPF, sem os sinais
        int quantidade = 1;
        long long centavos = 10000;
    };
    // Começa com os dados da última vez.
    FrameNotaRecebida(wxWindow *pai, const Dados &dados);
    // Depois do ShowModal(), se a pessoa confirmou.
    const Dados &Ler() const { return m_dados; }

private:
    void Confirmar();

    Dados m_dados;
    wxTextCtrl *m_edtDocumento;
    wxSpinCtrl *m_edtQuantidade;
    wxTextCtrl *m_edtValor;
};
