#!/bin/bash
# Testa de ponta a ponta no Linux e confere os XMLs com ferramentas de fora:
# xmllint (esquemas oficiais), xmlsec1 (assinatura) e curl.
# Uso: testes/testar.sh PASTA_DOS_EXECUTAVEIS [PORTA]
set -u
bin=$(cd "$1" && pwd); porta=${2:-18443}
esquemas=$(cd "$(dirname "$0")/../esquemas" && pwd)
tmp=$(mktemp -d); falhas=0
"$bin/MockNFe" --sem-janela --porta "$porta" --pasta "$tmp/dados" > "$tmp/servidor.log" 2>&1 &
servidor=$!
trap 'kill $servidor 2>/dev/null; rm -rf "$tmp"' EXIT
for _ in $(seq 50); do grep -q 'NfeStatusServico4.asmx' "$tmp/servidor.log" && break; sleep 0.2; done
certo() { echo "  certo   $1"; }
errado() { echo "  ERRADO  $1"; falhas=$((falhas + 1)); }

"$bin/MockNFeCliente" --porta "$porta" --pasta "$tmp/dados" --salvar "$tmp/xml" || falhas=$((falhas + 1))

for arquivo in "$tmp"/xml/*.xml; do
    raiz=$(basename "$arquivo" .xml | cut -d- -f2)
    case $raiz in
    nfeProc) nome=procNFe_v4.00;;
    distDFeInt|retDistDFeInt|resNFe|resEvento) nome=${raiz}_v1.01;;
    procEventoNFe)
        case $(xmllint --xpath 'string(//*[local-name()="tpEvento"])' "$arquivo") in
        110110) nome=procCCeNFe_v1.00;; 110111) nome=procEventoCancNFe_v1.00;; *) nome=procConfRecebtoNFe_v1.00;;
        esac;;
    *Evento) nome=${raiz}_v1.00;;
    *) nome=${raiz}_v4.00;;
    esac
    esquema=$esquemas/$nome.xsd
    if saida=$(xmllint --nonet --noout --schema "$esquema" "$arquivo" 2>&1); then certo "esquema de $(basename "$arquivo")"
    else errado "esquema de $(basename "$arquivo"): $saida"; fi
done

for arquivo in "$tmp"/xml/*-nfeProc.xml; do
    nome=$(basename "$arquivo")
    xmllint --xpath '/*/*[local-name()="NFe"]' "$arquivo" > "$tmp/nota.xml"
    # As notas baixadas da distribuição são de outros certificados de teste: confia no que está em cada uma.
    { echo '-----BEGIN CERTIFICATE-----'
      xmllint --xpath 'string(//*[local-name()="X509Certificate"])' "$arquivo" | tr -d ' \n' | fold -w 64; echo
      echo '-----END CERTIFICATE-----'; } > "$tmp/nota.crt"
    if xmlsec1 --verify --enabled-key-data x509 --trusted-pem "$tmp/nota.crt" \
        --id-attr:Id http://www.portalfiscal.inf.br/nfe:infNFe "$tmp/nota.xml" > "$tmp/xmlsec.log" 2>&1
    then certo "assinatura de $nome conferida pelo xmlsec1"; else errado "assinatura de $nome: $(cat "$tmp/xmlsec.log")"; fi
done

pedir() { curl -sS --noproxy '*' --cacert "$tmp/dados/certificados/servidor.crt" "$@" 2>&1; }
url=https://127.0.0.1:$porta/ws/NfeStatusServico/NfeStatusServico4.asmx
pfx=(--cert-type P12 --cert "$tmp/dados/certificados/cliente.pfx:1234")
if pedir "$url" -d x > /dev/null; then errado "aceitou sem certificado"; else certo "recusa a conexão sem certificado"; fi
corpo='<soap12:Envelope xmlns:soap12="http://www.w3.org/2003/05/soap-envelope" xmlns:xsi="http://www.w3.org/2001/XMLSchema-instance"><soap12:Body><nfeDadosMsg xmlns="http://www.portalfiscal.inf.br/nfe/wsdl/NFeStatusServico4"><consStatServ versao="4.00" xmlns="http://www.portalfiscal.inf.br/nfe"><tpAmb>2</tpAmb><cUF>43</cUF><xServ>STATUS</xServ></consStatServ></nfeDadosMsg></soap12:Body></soap12:Envelope>'
case $(pedir "${pfx[@]}" "$url" -d "$corpo") in *'<cStat>107<'*'<cUF>43<'*) certo "curl com o cliente.pfx";; *) errado "curl com o cliente.pfx";; esac
case $(pedir "${pfx[@]}" "$url" -d 'lixo') in *Fault*) certo "SOAP Fault em pedido inválido";; *) errado "pedido inválido";; esac
case $(pedir "${pfx[@]}" "$url" -d "${corpo/<tpAmb>2/<tpAmb>}") in *Fault*|*'<cStat>215<'*) certo "tpAmb vazio";; *) errado "tpAmb vazio";; esac
saida=$(cd "$tmp" && timeout 10 "$bin/MockNFe" --sem-janela --porta "$porta" 2>&1)
case $saida in *'já está em uso'*) certo "porta em uso";; *) errado "porta em uso: $saida";; esac
for i in $(seq 20); do "$bin/MockNFeCliente" --porta "$porta" --pasta "$tmp/dados" autorizar > "$tmp/p$i" 2>&1 & pids[i]=$!; done
wait "${pids[@]}"
n=$(cat "$tmp"/p* | grep Protocolo | sort -u | wc -l)
[ "$n" = 20 ] && certo "20 envios ao mesmo tempo" || errado "20 envios ao mesmo tempo: $n protocolos"
[ $falhas = 0 ] && echo "Tudo certo." || { echo "Com erro: $falhas"; cat "$tmp/servidor.log"; exit 1; }
