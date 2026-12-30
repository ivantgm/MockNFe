#include "ClassSimulacao.h"

std::string ClassSimulacao::Opcoes::Resumo() const
{
    std::string texto;
    const auto incluir = [&texto](const std::string &item) { texto += (texto.empty() ? "" : "; ") + item; };
    if (situacao == Situacao::ParalisadoMomentaneamente)
        incluir("paralisado (108)");
    else if (situacao == Situacao::ParalisadoSemPrevisao)
        incluir("paralisado (109)");
    else if (situacao == Situacao::NaoResponder)
        incluir("não responde");
    else if (situacao == Situacao::AutorizarSemResponder)
        incluir("autoriza e não responde");
    if (situacao != Situacao::Normal && onde != Onde::Todos)
        texto += onde == Onde::Nfe ? ", só a NF-e" : onde == Onde::Nfce ? ", só a NFC-e" : ", só o Ambiente Nacional";
    if (demora > 0)
        incluir("demora de " + std::to_string(demora) + " s");
    if (rejeitar != Rejeitar::Nao)
        incluir("rejeita " + std::string(rejeitar == Rejeitar::Todas ? "todos" : "o próximo") + " (" + std::to_string(codigo) + ")");
    if (consultasRecibo > 0)
        incluir("recibo com " + std::to_string(consultasRecibo) + " x 105");
    if (!conferirCnpj)
        incluir("sem conferir o CNPJ");
    if (svcDesativada)
        incluir("SVC desativada");
    if (prazoCancelamento)
        incluir("cancelamento em até " + std::to_string(*prazoCancelamento) + " s");
    if (prazoCiencia)
        incluir("ciência em até " + std::to_string(*prazoCiencia) + " s");
    if (prazoManifestacao)
        incluir("manifestação em até " + std::to_string(*prazoManifestacao) + " s");
    if (prazoDownload)
        incluir("download em até " + std::to_string(*prazoDownload) + " s");
    if (consumoIndevido)
        incluir("consumo indevido (656), " +
                (tempoBloqueio % 60 == 0 ? std::to_string(tempoBloqueio / 60) + " min" : std::to_string(tempoBloqueio) + " s"));
    return texto;
}

ClassSimulacao::Opcoes ClassSimulacao::Ler() const
{
    std::lock_guard<std::mutex> trava(m_mutex);
    return m_opcoes;
}

void ClassSimulacao::Mudar(const std::function<void(Opcoes &)> &mudanca)
{
    std::lock_guard<std::mutex> trava(m_mutex);
    mudanca(m_opcoes);
}

std::optional<ClassSimulacao::Opcoes> ClassSimulacao::RejeitarEnvio()
{
    std::lock_guard<std::mutex> trava(m_mutex);
    if (m_opcoes.rejeitar == Rejeitar::Nao)
        return std::nullopt;
    const Opcoes opcoes = m_opcoes;
    if (m_opcoes.rejeitar == Rejeitar::Proxima)
        m_opcoes.rejeitar = Rejeitar::Nao;
    return opcoes;
}
