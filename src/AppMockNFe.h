#pragma once

#include "ClassServidor.h"

#include <wx/wx.h>

// O MockNFe com janela. Sem ela, o wxWidgets nem é iniciado.
class AppMockNFe : public wxApp
{
public:
    AppMockNFe(const ConfigServidor &config, const std::filesystem::path &pasta, const ClassSimulacao::Opcoes &simular)
        : m_config(config), m_pasta(pasta), m_simular(simular)
    {
    }

    // Só volta quando a janela fecha, com o código de saída do programa.
    static int Executar(const ConfigServidor &config, const std::filesystem::path &pasta,
                        const ClassSimulacao::Opcoes &simular, int argc, char **argv);

    bool OnInit() override;
    bool OnExceptionInMainLoop() override;

private:
    ConfigServidor m_config;
    std::filesystem::path m_pasta;
    ClassSimulacao::Opcoes m_simular;
};
