#include "ClassConsumo.h"

#include "ClassException.h"

#include <ctime>

namespace
{
// Como a Sefaz os manda, sem acentos.
const char *const ESPERAR = "Rejeicao: Consumo Indevido. Deve ser aguardado 1 hora para efetuar nova solicitação";
const char *const SEQUENCIA =
    "Rejeicao: Consumo Indevido. Deve ser utilizado o ultNSU nas solicitacoes subsequentes. Tente apos 1 hora";
const char *const LIMITE = "Rejeicao: Consumo Indevido. Ultrapassou o limite de 20 consultas por hora";

std::string Detalhe(int tempo)
{
    return "simulação: bloqueado por " + (tempo % 60 == 0 ? std::to_string(tempo / 60) + " min" : std::to_string(tempo) + " s");
}
}

void ClassConsumo::Conferir(const std::string &interessado, const std::string &ultNsu, int tempo)
{
    const long long agora = static_cast<long long>(std::time(nullptr));
    Registro &registro = m_registros[interessado];
    const auto bloquear = [&](const std::string &motivo) {
        registro.motivo = motivo;
        registro.bloqueadoAte = agora + tempo;
        throw RejeicaoException(656, motivo, Detalhe(tempo));
    };
    if (registro.bloqueadoAte > agora)
        bloquear(registro.motivo);
    if (registro.bloqueadoAte != 0) // o bloqueio acabou: começa de novo
        registro = Registro();

    if (ultNsu.empty())
    {
        while (!registro.consultas.empty() && registro.consultas.front() + tempo <= agora)
            registro.consultas.pop_front();
        if (registro.consultas.size() >= MAXIMO_CONSULTAS)
            bloquear(LIMITE);
        registro.consultas.push_back(agora);
        return;
    }
    if (registro.respondido == 0 || registro.respondido + tempo <= agora)
        return;
    if (ultNsu != registro.ultNsu)
        bloquear(SEQUENCIA);
    if (registro.fim)
        bloquear(ESPERAR);
}

void ClassConsumo::Respondido(const std::string &interessado, const std::string &ultNsu, bool fim)
{
    Registro &registro = m_registros[interessado];
    registro.respondido = static_cast<long long>(std::time(nullptr));
    registro.ultNsu = ultNsu;
    registro.fim = fim;
}
