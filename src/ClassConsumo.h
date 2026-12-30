#pragma once

#include <deque>
#include <map>
#include <string>

// O consumo indevido da distribuição (656), de cada CNPJ ou CPF. Fica só na memória. Quem usa precisa garantir uma
// chamada por vez.
class ClassConsumo
{
public:
    static constexpr size_t MAXIMO_CONSULTAS = 20; // do consNSU e do consChNFe, juntos, em uma hora

    // Antes de responder. Lança o 656 e bloqueia, ou recomeça o bloqueio. O ultNsu é o do distNSU, ou vazio nas outras
    // consultas. O tempo é o do bloqueio, em segundos, no lugar da "hora" de todas as regras.
    void Conferir(const std::string &interessado, const std::string &ultNsu, int tempo);
    // Depois de responder a um distNSU.
    void Respondido(const std::string &interessado, const std::string &ultNsu, bool fim);
    void Liberar() { m_registros.clear(); }

private:
    struct Registro
    {
        long long bloqueadoAte = 0;
        std::string motivo;
        long long respondido = 0; // quando foi o último distNSU
        std::string ultNsu;       // o que ele devolveu
        bool fim = false;         // se era igual ao maxNSU
        std::deque<long long> consultas;
    };
    std::map<std::string, Registro> m_registros;
};
