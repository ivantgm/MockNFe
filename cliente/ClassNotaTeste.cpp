#include "ClassNotaTeste.h"

#include "ClassXml.h"
#include "Util.h"

#include <cstdio>
#include <random>

namespace
{
ClassNotaTeste Montar(int numero, long long emissao, const std::string &cnpj, int tpEmis, const std::string &uf, bool nfce)
{
    static std::mt19937 sorteio{std::random_device{}()};
    if (numero == 0)
        numero = std::uniform_int_distribution<int>(1, 999999999)(sorteio);
    const int codigo = std::uniform_int_distribution<int>(10000000, 99999998)(sorteio);
    const std::string agora = Util::DataHora(emissao);

    // UF, ano e mês, CNPJ, modelo, série, número, forma de emissão e código.
    char fim[40];
    std::snprintf(fim, sizeof(fim), "%s001%09d%d%08d", nfce ? "65" : "55", numero, tpEmis, codigo);
    ClassNotaTeste nota;
    nota.chave = uf + agora.substr(2, 2) + agora.substr(5, 2) + cnpj + fim;
    nota.chave += Util::DigitoChave(nota.chave);

    const std::string contingencia =
        tpEmis == 1 ? "" : "<dhCont>" + agora + "</dhCont><xJust>SEFAZ DO ESTADO FORA DO AR</xJust>";
    // Em homologação, o nome do destinatário da NF-e e o primeiro produto da NFC-e são fixos.
    const std::string destinatario =
        nfce ? ""
             : "<dest><CPF>11144477735</CPF><xNome>NF-E EMITIDA EM AMBIENTE DE HOMOLOGACAO - SEM VALOR FISCAL</xNome>"
               "<enderDest><xLgr>RUA DE TESTE</xLgr><nro>2</nro><xBairro>CENTRO</xBairro><cMun>3550308</cMun>"
               "<xMun>SAO PAULO</xMun><UF>SP</UF><CEP>01001000</CEP><cPais>1058</cPais><xPais>BRASIL</xPais></enderDest>"
               "<indIEDest>9</indIEDest></dest>";
    const std::string produto =
        nfce ? "NOTA FISCAL EMITIDA EM AMBIENTE DE HOMOLOGACAO - SEM VALOR FISCAL" : "CAMISETA DE TESTE";
    nota.xml = std::string("<NFe xmlns=\"") + ClassXml::NS_NFE + "\"><infNFe versao=\"4.00\" Id=\"NFe" + nota.chave + "\">"
        "<ide><cUF>" + uf + "</cUF><cNF>" + std::to_string(codigo) + "</cNF><natOp>VENDA DE MERCADORIA</natOp><mod>" + (nfce ? "65" : "55") + "</mod>"
        "<serie>1</serie><nNF>" + std::to_string(numero) + "</nNF><dhEmi>" + agora + "</dhEmi><tpNF>1</tpNF><idDest>1</idDest>"
        "<cMunFG>3550308</cMunFG><tpImp>" + (nfce ? "4" : "1") + "</tpImp><tpEmis>" + std::to_string(tpEmis) + "</tpEmis><cDV>" + nota.chave.back() + "</cDV><tpAmb>2</tpAmb>"
        "<finNFe>1</finNFe><indFinal>1</indFinal><indPres>1</indPres><procEmi>0</procEmi><verProc>MOCKNFE 1.0</verProc>" + contingencia + "</ide>"
        "<emit><CNPJ>" + cnpj + "</CNPJ><xNome>EMPRESA FICTICIA LTDA</xNome><enderEmit><xLgr>RUA DE TESTE</xLgr><nro>1</nro>"
        "<xBairro>CENTRO</xBairro><cMun>3550308</cMun><xMun>SAO PAULO</xMun><UF>SP</UF><CEP>01001000</CEP><cPais>1058</cPais>"
        "<xPais>BRASIL</xPais></enderEmit><IE>110042490114</IE><CRT>3</CRT></emit>"
        + destinatario +
        "<det nItem=\"1\"><prod><cProd>1</cProd><cEAN>SEM GTIN</cEAN><xProd>" + produto + "</xProd><NCM>61091000</NCM>"
        "<CFOP>5102</CFOP><uCom>UN</uCom><qCom>1.0000</qCom><vUnCom>100.00</vUnCom><vProd>100.00</vProd>"
        "<cEANTrib>SEM GTIN</cEANTrib><uTrib>UN</uTrib><qTrib>1.0000</qTrib><vUnTrib>100.00</vUnTrib><indTot>1</indTot></prod>"
        "<imposto><ICMS><ICMS00><orig>0</orig><CST>00</CST><modBC>3</modBC><vBC>100.00</vBC><pICMS>18.00</pICMS>"
        "<vICMS>18.00</vICMS></ICMS00></ICMS>"
        "<PIS><PISAliq><CST>01</CST><vBC>82.00</vBC><pPIS>1.65</pPIS><vPIS>1.35</vPIS></PISAliq></PIS>"
        "<COFINS><COFINSAliq><CST>01</CST><vBC>82.00</vBC><pCOFINS>7.60</pCOFINS><vCOFINS>6.23</vCOFINS></COFINSAliq></COFINS>"
        "<IBSCBS><CST>000</CST><cClassTrib>000001</cClassTrib><gIBSCBS><vBC>74.42</vBC>"
        "<gIBSUF><pIBSUF>0.1000</pIBSUF><vIBSUF>0.07</vIBSUF></gIBSUF>"
        "<gIBSMun><pIBSMun>0.0000</pIBSMun><vIBSMun>0.00</vIBSMun></gIBSMun><vIBS>0.07</vIBS>"
        "<gCBS><pCBS>0.9000</pCBS><vCBS>0.67</vCBS></gCBS></gIBSCBS></IBSCBS></imposto></det>"
        "<total><ICMSTot><vBC>100.00</vBC><vICMS>18.00</vICMS><vICMSDeson>0.00</vICMSDeson><vFCP>0.00</vFCP><vBCST>0.00</vBCST>"
        "<vST>0.00</vST><vFCPST>0.00</vFCPST><vFCPSTRet>0.00</vFCPSTRet><vProd>100.00</vProd><vFrete>0.00</vFrete>"
        "<vSeg>0.00</vSeg><vDesc>0.00</vDesc><vII>0.00</vII><vIPI>0.00</vIPI><vIPIDevol>0.00</vIPIDevol><vPIS>1.35</vPIS>"
        "<vCOFINS>6.23</vCOFINS><vOutro>0.00</vOutro><vNF>100.00</vNF></ICMSTot>"
        "<IBSCBSTot><vBCIBSCBS>74.42</vBCIBSCBS><gIBS><gIBSUF><vDif>0.00</vDif><vDevTrib>0.00</vDevTrib><vIBSUF>0.07</vIBSUF>"
        "</gIBSUF><gIBSMun><vDif>0.00</vDif><vDevTrib>0.00</vDevTrib><vIBSMun>0.00</vIBSMun></gIBSMun><vIBS>0.07</vIBS>"
        "<vCredPres>0.00</vCredPres><vCredPresCondSus>0.00</vCredPresCondSus></gIBS><gCBS><vDif>0.00</vDif>"
        "<vDevTrib>0.00</vDevTrib><vCBS>0.67</vCBS><vCredPres>0.00</vCredPres><vCredPresCondSus>0.00</vCredPresCondSus></gCBS>"
        "</IBSCBSTot></total>"
        "<transp><modFrete>9</modFrete></transp><pag><detPag><tPag>01</tPag><vPag>100.00</vPag></detPag></pag>"
        "</infNFe></NFe>";
    return nota;
}
}

ClassNotaTeste ClassNotaTeste::Criar(int numero, long long emissao, const std::string &cnpj, int tpEmis,
                                      const std::string &uf)
{
    return Montar(numero, emissao, cnpj, tpEmis, uf, false);
}

ClassNotaTeste ClassNotaTeste::CriarNfce(int numero, long long emissao, int tpEmis, const std::string &uf,
                                          const std::string &cnpj)
{
    return Montar(numero, emissao, cnpj, tpEmis, uf, true);
}
