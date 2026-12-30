#include "ClassNotaTeste.h"

#include "ClassXml.h"
#include "Util.h"

#include <cstdio>
#include <random>

namespace
{
std::string TagDocumento(const std::string &documento)
{
    const std::string tag = documento.size() == 11 ? "CPF" : "CNPJ";
    return "<" + tag + ">" + documento + "</" + tag + ">";
}

std::string Reais(long long centavos)
{
    char texto[32];
    std::snprintf(texto, sizeof(texto), "%lld.%02lld", centavos / 100, centavos % 100);
    return texto;
}

// Com a alíquota em milésimos de por cento, arredondado.
long long Imposto(long long base, long long aliquota)
{
    return (base * aliquota + 50000) / 100000;
}
}

ClassNotaTeste ClassNotaTeste::Montar(const Dados &dados)
{
    const bool nfce = dados.nfce;
    const std::string &cnpj = dados.cnpj;
    const std::string &uf = dados.uf;
    const int tpEmis = dados.tpEmis;
    int numero = dados.numero;
    static std::mt19937 sorteio{std::random_device{}()};
    if (numero == 0)
        numero = std::uniform_int_distribution<int>(1, 999999999)(sorteio);
    const int codigo = std::uniform_int_distribution<int>(10000000, 99999998)(sorteio);
    const std::string agora = Util::DataHora(dados.emissao);

    // UF, ano e mês, CNPJ, modelo, série, número, forma de emissão e código.
    char fim[40];
    std::snprintf(fim, sizeof(fim), "%s001%09d%d%08d", nfce ? "65" : "55", numero, tpEmis, codigo);
    ClassNotaTeste nota;
    nota.chave = uf + agora.substr(2, 2) + agora.substr(5, 2) + cnpj + fim;
    nota.chave += Util::DigitoChave(nota.chave);

    const std::string contingencia =
        tpEmis == 1 ? "" : "<dhCont>" + agora + "</dhCont><xJust>SEFAZ DO ESTADO FORA DO AR</xJust>";
    // Em homologação, o nome do destinatário da NF-e e o primeiro produto da NFC-e são fixos.
    std::string destinatario =
        nfce ? ""
             : "<dest>" + TagDocumento(dados.destinatario) + "<xNome>NF-E EMITIDA EM AMBIENTE DE HOMOLOGACAO - SEM VALOR FISCAL</xNome>"
               "<enderDest><xLgr>RUA DE TESTE</xLgr><nro>2</nro><xBairro>CENTRO</xBairro><cMun>3550308</cMun>"
               "<xMun>SAO PAULO</xMun><UF>SP</UF><CEP>01001000</CEP><cPais>1058</cPais><xPais>BRASIL</xPais></enderDest>"
               "<indIEDest>9</indIEDest></dest>";
    for (const std::string &autorizado : dados.autorizados)
        destinatario += "<autXML>" + TagDocumento(autorizado) + "</autXML>";
    const std::string transporte =
        dados.transportador.empty()
            ? "<modFrete>9</modFrete>"
            : "<modFrete>0</modFrete><transporta>" + TagDocumento(dados.transportador) + "<xNome>TRANSPORTADORA FICTICIA</xNome></transporta>";
    const std::string valor = Reais(dados.centavos);
    const long long icms = Imposto(dados.centavos, 18000);
    const long long basePis = dados.centavos - icms;
    const long long pis = Imposto(basePis, 1650);
    const long long cofins = Imposto(basePis, 7600);
    const long long baseIbs = basePis - pis - cofins;
    const std::string ibs = Reais(Imposto(baseIbs, 100));
    const std::string cbs = Reais(Imposto(baseIbs, 900));
    const std::string produto =
        nfce ? "NOTA FISCAL EMITIDA EM AMBIENTE DE HOMOLOGACAO - SEM VALOR FISCAL" : "CAMISETA DE TESTE";
    nota.xml = std::string("<NFe xmlns=\"") + ClassXml::NS_NFE + "\"><infNFe versao=\"4.00\" Id=\"NFe" + nota.chave + "\">"
        "<ide><cUF>" + uf + "</cUF><cNF>" + std::to_string(codigo) + "</cNF><natOp>VENDA DE MERCADORIA</natOp><mod>" + (nfce ? "65" : "55") + "</mod>"
        "<serie>1</serie><nNF>" + std::to_string(numero) + "</nNF><dhEmi>" + agora + "</dhEmi><tpNF>1</tpNF><idDest>1</idDest>"
        "<cMunFG>3550308</cMunFG><tpImp>" + (nfce ? "4" : "1") + "</tpImp><tpEmis>" + std::to_string(tpEmis) + "</tpEmis><cDV>" + nota.chave.back() + "</cDV><tpAmb>2</tpAmb>"
        "<finNFe>1</finNFe><indFinal>1</indFinal><indPres>1</indPres><procEmi>0</procEmi><verProc>MOCKNFE 1.0</verProc>" + contingencia + "</ide>"
        "<emit><CNPJ>" + cnpj + "</CNPJ><xNome>" + dados.nome + "</xNome><enderEmit><xLgr>RUA DE TESTE</xLgr><nro>1</nro>"
        "<xBairro>CENTRO</xBairro><cMun>3550308</cMun><xMun>SAO PAULO</xMun><UF>SP</UF><CEP>01001000</CEP><cPais>1058</cPais>"
        "<xPais>BRASIL</xPais></enderEmit><IE>110042490114</IE><CRT>3</CRT></emit>"
        + destinatario +
        "<det nItem=\"1\"><prod><cProd>1</cProd><cEAN>SEM GTIN</cEAN><xProd>" + produto + "</xProd><NCM>61091000</NCM>"
        "<CFOP>5102</CFOP><uCom>UN</uCom><qCom>1.0000</qCom><vUnCom>" + valor + "</vUnCom><vProd>" + valor + "</vProd>"
        "<cEANTrib>SEM GTIN</cEANTrib><uTrib>UN</uTrib><qTrib>1.0000</qTrib><vUnTrib>" + valor + "</vUnTrib><indTot>1</indTot></prod>"
        "<imposto><ICMS><ICMS00><orig>0</orig><CST>00</CST><modBC>3</modBC><vBC>" + valor + "</vBC><pICMS>18.00</pICMS>"
        "<vICMS>" + Reais(icms) + "</vICMS></ICMS00></ICMS>"
        "<PIS><PISAliq><CST>01</CST><vBC>" + Reais(basePis) + "</vBC><pPIS>1.65</pPIS><vPIS>" + Reais(pis) + "</vPIS></PISAliq></PIS>"
        "<COFINS><COFINSAliq><CST>01</CST><vBC>" + Reais(basePis) + "</vBC><pCOFINS>7.60</pCOFINS><vCOFINS>" + Reais(cofins) + "</vCOFINS></COFINSAliq></COFINS>"
        "<IBSCBS><CST>000</CST><cClassTrib>000001</cClassTrib><gIBSCBS><vBC>" + Reais(baseIbs) + "</vBC>"
        "<gIBSUF><pIBSUF>0.1000</pIBSUF><vIBSUF>" + ibs + "</vIBSUF></gIBSUF>"
        "<gIBSMun><pIBSMun>0.0000</pIBSMun><vIBSMun>0.00</vIBSMun></gIBSMun><vIBS>" + ibs + "</vIBS>"
        "<gCBS><pCBS>0.9000</pCBS><vCBS>" + cbs + "</vCBS></gCBS></gIBSCBS></IBSCBS></imposto></det>"
        "<total><ICMSTot><vBC>" + valor + "</vBC><vICMS>" + Reais(icms) + "</vICMS><vICMSDeson>0.00</vICMSDeson><vFCP>0.00</vFCP><vBCST>0.00</vBCST>"
        "<vST>0.00</vST><vFCPST>0.00</vFCPST><vFCPSTRet>0.00</vFCPSTRet><vProd>" + valor + "</vProd><vFrete>0.00</vFrete>"
        "<vSeg>0.00</vSeg><vDesc>0.00</vDesc><vII>0.00</vII><vIPI>0.00</vIPI><vIPIDevol>0.00</vIPIDevol><vPIS>" + Reais(pis) + "</vPIS>"
        "<vCOFINS>" + Reais(cofins) + "</vCOFINS><vOutro>0.00</vOutro><vNF>" + valor + "</vNF></ICMSTot>"
        "<IBSCBSTot><vBCIBSCBS>" + Reais(baseIbs) + "</vBCIBSCBS><gIBS><gIBSUF><vDif>0.00</vDif><vDevTrib>0.00</vDevTrib><vIBSUF>" + ibs + "</vIBSUF>"
        "</gIBSUF><gIBSMun><vDif>0.00</vDif><vDevTrib>0.00</vDevTrib><vIBSMun>0.00</vIBSMun></gIBSMun><vIBS>" + ibs + "</vIBS>"
        "<vCredPres>0.00</vCredPres><vCredPresCondSus>0.00</vCredPresCondSus></gIBS><gCBS><vDif>0.00</vDif>"
        "<vDevTrib>0.00</vDevTrib><vCBS>" + cbs + "</vCBS><vCredPres>0.00</vCredPres><vCredPresCondSus>0.00</vCredPresCondSus></gCBS>"
        "</IBSCBSTot></total>"
        "<transp>" + transporte + "</transp><pag><detPag><tPag>01</tPag><vPag>" + valor + "</vPag></detPag></pag>"
        "</infNFe></NFe>";
    return nota;
}

ClassNotaTeste ClassNotaTeste::Criar(int numero, long long emissao, const std::string &cnpj, int tpEmis,
                                      const std::string &uf)
{
    Dados dados;
    dados.numero = numero;
    dados.emissao = emissao;
    dados.cnpj = cnpj;
    dados.tpEmis = tpEmis;
    dados.uf = uf;
    return Montar(dados);
}

ClassNotaTeste ClassNotaTeste::CriarNfce(int numero, long long emissao, int tpEmis, const std::string &uf,
                                          const std::string &cnpj)
{
    Dados dados;
    dados.numero = numero;
    dados.emissao = emissao;
    dados.cnpj = cnpj;
    dados.tpEmis = tpEmis;
    dados.uf = uf;
    dados.nfce = true;
    return Montar(dados);
}

std::string ClassNotaTeste::Envio(const std::vector<std::string> &notas, bool sincrono)
{
    std::string envio = std::string("<enviNFe versao=\"4.00\" xmlns=\"") + ClassXml::NS_NFE + "\"><idLote>1</idLote><indSinc>" +
                        (sincrono ? "1" : "0") + "</indSinc>";
    for (const std::string &nota : notas)
        envio += nota;
    return envio + "</enviNFe>";
}
