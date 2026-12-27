#include "ClassSoap.h"

#include "ClassException.h"
#include "ClassXml.h"
#include "Util.h"

namespace
{
const char *const NS_SOAP12 = "http://www.w3.org/2003/05/soap-envelope";

std::string Envelope(const std::string &corpo)
{
    return std::string("<?xml version=\"1.0\" encoding=\"utf-8\"?><soap:Envelope xmlns:soap=\"") + NS_SOAP12 +
           "\"><soap:Body>" + corpo + "</soap:Body></soap:Envelope>";
}

std::string NamespaceServico(const std::string &servico)
{
    return std::string(ClassXml::NS_NFE) + "/wsdl/" + servico;
}

// O envelope com o elemento vazio, para saber se o erro está fora dele.
std::string SemConteudo(const std::string &envelope, const std::string &elemento)
{
    const size_t nome = envelope.find(elemento);
    const size_t inicio = nome == std::string::npos ? nome : envelope.find('>', nome);
    const size_t fim = envelope.rfind(elemento);
    const size_t fecha = fim == std::string::npos ? fim : envelope.rfind("</", fim);
    if (inicio == std::string::npos || fecha == std::string::npos || fecha <= inicio)
        return envelope;
    return envelope.substr(0, inicio + 1) + envelope.substr(fecha);
}

// O conteúdo do elemento do corpo, sem passar pela libxml2, para não mudar o que foi assinado.
std::string Conteudo(const std::string &envelope, const std::string &elemento, const std::string &ns)
{
    std::unique_ptr<ClassXml> xml;
    try
    {
        xml = std::make_unique<ClassXml>(envelope);
    }
    catch (const MockException &e)
    {
        try
        {
            xml = std::make_unique<ClassXml>(SemConteudo(envelope, elemento));
        }
        catch (const MockException &)
        {
            throw SoapException("Envelope SOAP inválido: " + e.Mensagem());
        }
    }
    if (ClassXml::Nome(xml->Raiz()) != "Envelope" || ClassXml::Namespace(xml->Raiz()) != NS_SOAP12)
        throw SoapException("O pedido precisa ser um envelope SOAP 1.2.");
    const xmlNodePtr corpo = ClassXml::Filho(xml->Raiz(), "Body");
    if (ClassXml::Filho(corpo, "nfeDadosMsgZip"))
        throw SoapException("O MockNFe ainda não aceita a mensagem compactada (nfeDadosMsgZip).");
    const xmlNodePtr mensagem = ClassXml::Filho(corpo, elemento);
    if (!mensagem)
        throw SoapException("O envelope SOAP não tem o elemento " + elemento + ".");
    if (!ns.empty() && ClassXml::Namespace(mensagem) != ns)
        throw SoapException("O namespace do " + elemento + " precisa ser " + ns + ".");

    const std::string nome =
        (mensagem->ns && mensagem->ns->prefix ? std::string(reinterpret_cast<const char *>(mensagem->ns->prefix)) + ":" : "") +
        elemento;
    const auto trechos = ClassXml::Trechos(envelope, nome);
    if (trechos.size() != 1)
        throw SoapException("O elemento " + elemento + " está vazio ou repetido.");
    const std::string &trecho = trechos[0];
    const size_t inicio = trecho.find('>') + 1;
    const std::string original = trecho.substr(inicio, trecho.rfind("</") - inicio);
    const std::string conteudo = Util::Aparar(original);
    if (conteudo.compare(0, 5, "<?xml") == 0)
        throw SoapException("Tire a declaração <?xml ...?> de dentro do " + elemento + ".");
    if (conteudo.empty() || conteudo[0] != '<' || conteudo.compare(0, 9, "<![CDATA[") == 0)
        throw SoapException("O " + elemento + " precisa ter o XML direto, e não como texto ou CDATA.");
    return original;
}
}

std::string ClassSoap::LerPedido(const std::string &envelope, const std::string &servico)
{
    return Conteudo(envelope, "nfeDadosMsg", NamespaceServico(servico));
}

std::string ClassSoap::Pedido(const std::string &servico, const std::string &xml)
{
    return Envelope("<nfeDadosMsg xmlns=\"" + NamespaceServico(servico) + "\">" + xml + "</nfeDadosMsg>");
}

std::string ClassSoap::LerResposta(const std::string &envelope)
{
    return Util::Aparar(Conteudo(envelope, "nfeResultMsg", ""));
}

std::string ClassSoap::Resposta(const std::string &servico, const std::string &xml)
{
    return Envelope("<nfeResultMsg xmlns=\"" + NamespaceServico(servico) + "\">" + xml + "</nfeResultMsg>");
}

std::string ClassSoap::Erro(const std::string &motivo)
{
    return Envelope("<soap:Fault><soap:Code><soap:Value>soap:Sender</soap:Value></soap:Code><soap:Reason>"
                    "<soap:Text xml:lang=\"pt-BR\">" +
                    Util::EscaparXml(motivo) + "</soap:Text></soap:Reason></soap:Fault>");
}
