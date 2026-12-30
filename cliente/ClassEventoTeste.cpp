#include "ClassEventoTeste.h"

#include "ClassXml.h"
#include "Util.h"

#include <cstdio>

namespace
{
// O texto é fixo, definido pelo esquema.
const char *const CONDICAO_USO =
    "A Carta de Correcao e disciplinada pelo paragrafo 1o-A do art. 7o do Convenio S/N, de 15 de dezembro de 1970 e pode ser "
    "utilizada para regularizacao de erro ocorrido na emissao de documento fiscal, desde que o erro nao esteja relacionado "
    "com: I - as variaveis que determinam o valor do imposto tais como: base de calculo, aliquota, diferenca de preco, "
    "quantidade, valor da operacao ou da prestacao; II - a correcao de dados cadastrais que implique mudanca do remetente ou "
    "do destinatario; III - a data de emissao ou de saida.";

ClassEventoTeste Criar(const std::string &chave, const std::string &tipo, int sequencia, const std::string &detalhe)
{
    return {chave, tipo, sequencia, chave.substr(6, 14), chave.substr(0, 2), Util::DataHora(), detalhe};
}
}

ClassEventoTeste ClassEventoTeste::Cancelar(const std::string &chave, const std::string &protocolo)
{
    return Criar(chave, "110111", 1,
                 "<descEvento>Cancelamento</descEvento><nProt>" + protocolo +
                     "</nProt><xJust>VENDA CANCELADA PELO CLIENTE</xJust>");
}

ClassEventoTeste ClassEventoTeste::Substituir(const std::string &chave, const std::string &protocolo,
                                              const std::string &substituta)
{
    return Criar(chave, "110112", 1,
                 "<descEvento>Cancelamento por substituicao</descEvento><cOrgaoAutor>" + chave.substr(0, 2) +
                     "</cOrgaoAutor><tpAutor>1</tpAutor><verAplic>MOCKNFE 1.0</verAplic><nProt>" + protocolo +
                     "</nProt><xJust>NOTA EMITIDA DE NOVO EM CONTINGENCIA</xJust><chNFeRef>" + substituta + "</chNFeRef>");
}

ClassEventoTeste ClassEventoTeste::Corrigir(const std::string &chave, const std::string &correcao, int sequencia)
{
    return Criar(chave, "110110", sequencia,
                 "<descEvento>Carta de Correcao</descEvento><xCorrecao>" + Util::EscaparXml(correcao) + "</xCorrecao><xCondUso>" +
                     CONDICAO_USO + "</xCondUso>");
}

ClassEventoTeste ClassEventoTeste::Manifestar(const std::string &chave, const std::string &tipo,
                                              const std::string &destinatario, int sequencia)
{
    const std::string descricao = tipo == "210200"   ? "Confirmacao da Operacao"
                                  : tipo == "210210" ? "Ciencia da Operacao"
                                  : tipo == "210220" ? "Desconhecimento da Operacao"
                                                     : "Operacao nao Realizada";
    ClassEventoTeste evento = Criar(chave, tipo, sequencia,
                                    "<descEvento>" + descricao + "</descEvento>" +
                                        (tipo == "210240" ? "<xJust>MERCADORIA DEVOLVIDA NA ENTREGA</xJust>" : ""));
    evento.cnpj = destinatario;
    evento.orgao = "91";
    return evento;
}

std::string ClassEventoTeste::Xml() const
{
    const std::string autor = cnpj.size() == 11 ? "CPF" : "CNPJ";
    char fim[16];
    std::snprintf(fim, sizeof(fim), "%02d", sequencia);
    return std::string("<evento versao=\"1.00\" xmlns=\"") + ClassXml::NS_NFE + "\"><infEvento Id=\"ID" + tipo + chave + fim +
           "\"><cOrgao>" + orgao + "</cOrgao><tpAmb>2</tpAmb><" + autor + ">" + cnpj + "</" + autor + "><chNFe>" + chave + "</chNFe><dhEvento>" +
           dataHora + "</dhEvento><tpEvento>" + tipo + "</tpEvento><nSeqEvento>" + std::to_string(sequencia) +
           "</nSeqEvento><verEvento>1.00</verEvento><detEvento versao=\"1.00\">" + detalhe + "</detEvento></infEvento></evento>";
}

ClassInutilizacaoTeste::ClassInutilizacaoTeste(int serie, int inicio, int fim)
    : serie(serie), inicio(inicio), fim(fim), ano(Util::Ano2())
{
}

std::string ClassInutilizacaoTeste::Xml() const
{
    // Modelo, série e a faixa, com os zeros.
    char fimId[40];
    std::snprintf(fimId, sizeof(fimId), "%s%03d%09d%09d", modelo.c_str(), serie, inicio, fim);
    return std::string("<inutNFe versao=\"4.00\" xmlns=\"") + ClassXml::NS_NFE + "\"><infInut Id=\"ID" + uf + ano + cnpj + fimId +
           "\"><tpAmb>2</tpAmb><xServ>INUTILIZAR</xServ><cUF>" + uf + "</cUF><ano>" + ano + "</ano><CNPJ>" + cnpj +
           "</CNPJ><mod>" + modelo + "</mod><serie>" + std::to_string(serie) + "</serie><nNFIni>" + std::to_string(inicio) +
           "</nNFIni><nNFFin>" + std::to_string(fim) + "</nNFFin><xJust>NUMEROS PULADOS POR ENGANO</xJust></infInut></inutNFe>";
}
