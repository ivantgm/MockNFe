#pragma once

#include <stdexcept>
#include <string>

// Base de todos os erros do MockNFe. A mensagem é em português e em UTF-8.
class MockException : public std::runtime_error
{
public:
    explicit MockException(const std::string &mensagem) : std::runtime_error(mensagem) {}
    std::string Mensagem() const { return what(); }
};

// Pedido que não chega a ser uma mensagem da NF-e. A resposta é um SOAP Fault.
class SoapException : public MockException
{
public:
    using MockException::MockException;
};

// XML diferente do esquema oficial. A mensagem diz os campos.
class EsquemaException : public MockException
{
public:
    using MockException::MockException;
};

// Mensagem que a Sefaz responderia com um código de rejeição. O detalhe ajuda a achar o erro, mas
// só aparece no MockNFe: a Sefaz não o manda, e por isso ele não vai na resposta.
class RejeicaoException : public MockException
{
public:
    RejeicaoException(int codigo, const std::string &motivo, const std::string &detalhe = "")
        : MockException(motivo), m_codigo(codigo), m_detalhe(detalhe)
    {
    }
    int Codigo() const { return m_codigo; }
    const std::string &Detalhe() const { return m_detalhe; }

private:
    int m_codigo;
    std::string m_detalhe;
};
