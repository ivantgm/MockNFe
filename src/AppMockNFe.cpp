#include "AppMockNFe.h"

#include "FramePrincipal.h"

#ifdef __WXMSW__
#include <wx/msw/wrapwin.h>
#endif

int AppMockNFe::Executar(const ConfigServidor &config, const std::filesystem::path &pasta,
                         const ClassSimulacao::Opcoes &simular, int argc, char **argv)
{
    wxApp::SetInstance(new AppMockNFe(config, pasta, simular)); // o wxWidgets a destrói
#ifdef __WXMSW__
    (void)argc;
    (void)argv;
    return wxEntry(::GetModuleHandle(nullptr));
#else
    return wxEntry(argc, argv);
#endif
}

bool AppMockNFe::OnInit()
{
    // As opções já foram lidas no main(): o wxApp::OnInit() não conhece as nossas.
    try
    {
        FramePrincipal *frame = new FramePrincipal(m_config, m_pasta, m_simular);
        frame->Show(true);
        frame->Iniciar();
        return true;
    }
    catch (const std::exception &e)
    {
        wxMessageBox(wxString::FromUTF8(e.what()), "Erro", wxOK | wxICON_ERROR);
        return false;
    }
}

// Rede de segurança: exception que nenhuma tela tratou vira mensagem, em vez de fechar o programa.
bool AppMockNFe::OnExceptionInMainLoop()
{
    wxString mensagem = "Erro inesperado.";
    try
    {
        throw;
    }
    catch (const std::exception &e)
    {
        mensagem = wxString::FromUTF8(e.what());
    }
    catch (...)
    {
    }
    wxMessageBox(mensagem, "Erro", wxOK | wxICON_ERROR);
    return true;
}
