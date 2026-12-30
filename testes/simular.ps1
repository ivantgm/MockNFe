# Testa no Windows cada simulação do MockNFe, pela linha de comando.
# Uso: powershell -ExecutionPolicy Bypass -File testes\simular.ps1 [Release|Debug] [PORTA]
param([string]$Config = 'Release', [int]$Porta = 18453)
$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [Text.Encoding]::UTF8
$bin = Join-Path $PSScriptRoot "..\x64\$Config"
$tmp = Join-Path ([IO.Path]::GetTempPath()) "mocknfe-$PID"
$falhas = 0
$servidor = $null

function Conferir($nome, $certo, $texto = '') {
    if (-not $certo) { $script:falhas++ }
    "  $(if ($certo) { 'certo  ' } else { 'ERRADO ' }) $nome" + $(if (-not $certo) { ": $texto" })
}
function Abrir($opcoes) {
    $script:servidor = Start-Process "$bin\MockNFe.exe" "--sem-janela --porta $Porta --pasta `"$tmp\dados`" $opcoes" `
        -PassThru -WindowStyle Hidden -RedirectStandardOutput "$tmp\servidor.log" -RedirectStandardError "$tmp\erro.log"
    $null = $script:servidor.Handle
    foreach ($i in 1..100) {
        if ($script:servidor.HasExited) { throw "O MockNFe não abriu: $(Get-Content "$tmp\erro.log" -Raw -Encoding UTF8)" }
        if ((Get-Content "$tmp\servidor.log" -Raw -Encoding UTF8) -match 'Ctrl\+C') { return }
        Start-Sleep -Milliseconds 100
    }
    throw 'O MockNFe demorou para abrir.'
}
function Fechar {
    if ($script:servidor -and -not $script:servidor.HasExited) {
        Stop-Process -Id $script:servidor.Id
        $script:servidor.WaitForExit()
    }
}
# O cmd junta o erro com a saída sem o PowerShell reclamar.
function Cliente($comando) {
    (& cmd /c "`"$bin\MockNFeCliente.exe`" --porta $Porta --pasta `"$tmp\dados`" $comando 2>&1") -join "`n"
}

New-Item -ItemType Directory $tmp | Out-Null
try {
    foreach ($codigo in 108, 109) {
        Abrir "--situacao $codigo"
        $r = Cliente "inutilizar 5 1 2"; Conferir "inutilização com a situação $codigo" ($r -match "^$codigo ") $r
        foreach ($svc in 'an', 'rs') {
            $r = Cliente "--svc $svc autorizar"; Conferir "a SVC-$svc atende com a situação $codigo" ($r -match 'Nota: 100 ') $r
        }
        $r = Cliente '--nfce autorizar'; Conferir "NFC-e com a situação $codigo" ($r -match "(?m)^$codigo ") $r
        $r = Cliente status; Conferir "status com a situação $codigo" ($r -match "^$codigo ") $r
        $r = Cliente autorizar; Conferir "envio com a situação $codigo" ($r -match "(?m)^$codigo ") $r
        Fechar
    }
    Abrir '--situacao 108 --situacao-em nfe'
    $r = Cliente status; Conferir 'só na NF-e: a NF-e' ($r -match '^108 ') $r
    $r = Cliente '--nfce status'; Conferir 'só na NF-e: a NFC-e atende' ($r -match '^107 ') $r
    Fechar; Abrir '--situacao nao-responder --situacao-em nfce'
    $r = Cliente status; Conferir 'só na NFC-e: a NF-e atende' ($r -match '^107 ') $r
    $r = Cliente '--nfce status'; Conferir 'só na NFC-e: a NFC-e' ($r -match 'não respondeu') $r
    Fechar

    $empresa = '98765432000198'
    foreach ($codigo in '108', 'nao-responder') {
        Abrir "--situacao $codigo --situacao-em an"
        $esperado = if ($codigo -eq '108') { '(?m)^108 ' } else { 'não respondeu' }
        $r = Cliente status; Conferir "só no Ambiente Nacional ($codigo): a NF-e atende" ($r -match '^107 ') $r
        $r = Cliente distribuir; Conferir "só no Ambiente Nacional ($codigo): a distribuição" ($r -match $esperado) $r
        $r = Cliente autorizar; $chave = [regex]::Match($r, '[0-9]{44}').Value
        $r = Cliente "manifestar $chave ciencia"; Conferir "só no Ambiente Nacional ($codigo): a manifestação" ($r -match $esperado) $r
        Fechar
    }

    Abrir ''
    $r = Cliente "receber $empresa --quantidade 3 --valor 1.234,56"
    $recebidas = @([regex]::Matches($r, '(?m)^Nota: 100 .*') | ForEach-Object { [regex]::Match($r.Substring($_.Index), '[0-9]{44}').Value })
    Conferir 'nota recebida: três autorizadas' ($recebidas.Count -eq 3) $r
    $chave = $recebidas[0]
    $r = Cliente "distribuir --cnpj $empresa"
    Conferir 'distribuir mostra os três resumos' ($r -match '^138 ' -and [regex]::Matches($r, 'resumo da nota .* 1234\.56').Count -eq 3) $r
    $r = Cliente "distribuir --cnpj $empresa --nsu 2"; Conferir 'distribuir a partir do NSU 2' ([regex]::Matches($r, 'resumo da nota').Count -eq 1) $r
    Push-Location $tmp
    try {
        $r = Cliente "baixar $chave --cnpj $empresa"
        Conferir 'baixar antes da ciência grava o resumo' ((Test-Path "$tmp\$chave-resNFe.xml") -and $r -match 'É só o resumo') $r
        $r = Cliente "manifestar $chave ciencia --cnpj $empresa"; Conferir 'manifestar a ciência' ($r -match 'Evento: 135 ') $r
        $r = Cliente "baixar $chave --cnpj $empresa"
        $xml = [xml](Get-Content "$tmp\$chave-procNFe.xml" -Raw -Encoding UTF8)
        Conferir 'baixar depois da ciência grava a nota' ($xml.nfeProc.NFe.infNFe.Id -eq "NFe$chave") $r
    }
    finally { Pop-Location }
    $r = Cliente "manifestar $chave outra --cnpj $empresa"; Conferir 'tipo de manifestação inválido' ($r -match 'Tipo inválido') $r
    $r = Cliente 'receber 12345678000194'; Conferir 'nota recebida para um CNPJ inválido' ($r -match 'CNPJ ou CPF é inválido') $r
    Fechar

    Abrir '--prazo-ciencia 1 --prazo-manifestacao 600 --prazo-download 1'
    Start-Sleep -Seconds 1
    $r = Cliente "manifestar $($recebidas[1]) ciencia --cnpj $empresa"; Conferir 'ciência fora do prazo' ($r -match 'Evento: 596 ') $r
    $r = Cliente "manifestar $($recebidas[1]) confirmacao --cnpj $empresa"; Conferir 'a confirmação ainda no prazo' ($r -match 'Evento: 135 ') $r
    $r = Cliente "baixar $($recebidas[1]) --cnpj $empresa"; Conferir 'download fora do prazo' ($r -match '^632 ') $r
    Fechar; Abrir '--prazo-manifestacao 1'
    foreach ($tipo in 'confirmacao', 'desconhecimento', 'nao-realizada') {
        $r = Cliente "manifestar $($recebidas[2]) $tipo --cnpj $empresa"; Conferir "$tipo fora do prazo" ($r -match 'Evento: 596 ') $r
    }
    $r = Cliente "manifestar $($recebidas[2]) ciencia --cnpj $empresa"; Conferir 'a ciência ainda no prazo' ($r -match 'Evento: 135 ') $r
    Fechar

    Abrir '--consumo-indevido --tempo-bloqueio 5'
    $total = [int][regex]::Match((Cliente "distribuir --cnpj $empresa"), 'maxNSU ([0-9]+)').Groups[1].Value
    $r = Cliente "distribuir --cnpj $empresa --nsu $total"; Conferir '656: consultar de novo sem esperar' ($r -match '^656 .*aguardado 1 hora') $r
    Start-Sleep -Seconds 3
    $r = Cliente "distribuir --cnpj $empresa --nsu $total"; Conferir '656: ainda no bloqueio' ($r -match '^656 .*aguardado 1 hora') $r
    Start-Sleep -Seconds 3
    $r = Cliente "distribuir --cnpj $empresa --nsu $total"; Conferir '656: a consulta no bloqueio recomeçou o tempo' ($r -match '^656 ') $r
    $r = Cliente distribuir; Conferir '656: outra empresa não fica bloqueada' ($r -match '^13[78] ') $r
    Start-Sleep -Seconds 6
    $r = Cliente "distribuir --cnpj $empresa --nsu $total"; Conferir '656: depois do bloqueio' ($r -match '^137 ') $r
    $r = Cliente "distribuir --cnpj $empresa --nsu 0"; Conferir '656: fora da sequência do ultNSU' ($r -match '^656 .*utilizado o ultNSU') $r
    Fechar; Abrir '--consumo-indevido --tempo-bloqueio 60'
    Push-Location $tmp
    try {
        $certas = 0
        foreach ($i in 1..20) { if ((Cliente "baixar $chave --cnpj $empresa") -match '^138 ') { $certas++ } }
        Conferir '656: vinte consultas pela chave' ($certas -eq 20) $certas
        $r = Cliente "baixar $chave --cnpj $empresa"; Conferir '656: a consulta 21' ($r -match '^656 .*limite de 20 consultas') $r
    }
    finally { Pop-Location }
    Fechar

    Abrir '--csc-id 2'
    $r = Cliente '--nfce --qrcode 2 autorizar'; Conferir 'CSC com outro identificador' ($r -match 'Nota: 462 ') $r
    $r = Cliente '--nfce --qrcode 3 --offline autorizar'; Conferir 'o QR Code 3 não usa o CSC' ($r -match 'Nota: 100 ') $r
    Fechar; Abrir '--csc OUTRO-CSC'
    $r = Cliente '--nfce --qrcode 2 --offline autorizar'; Conferir 'outro CSC' ($r -match 'Nota: 464 ') $r
    Fechar

    Abrir ''
    $r = Cliente '--nfce --qrcode 2 autorizar'; $primeira = [regex]::Match($r, '[0-9]{44}').Value
    $r = Cliente '--nfce --offline autorizar'; $segunda = [regex]::Match($r, '[0-9]{44}').Value
    $r = Cliente "substituir $primeira $segunda"; Conferir 'substituir' ($r -match 'Evento: 135 ') $r
    $r = Cliente "--nfce consultar $primeira"; Conferir 'a consulta mostra a substituição' ($r -match '^101 ') $r
    $r = Cliente '--nfce inutilizar 8 1 5'; Conferir 'inutilizar NFC-e' ($r -match '^102 ') $r
    $r = Cliente '--nfce lote'; $recibo = [regex]::Match($r, 'Recibo: ([0-9]{15})').Groups[1].Value
    $r = Cliente "--nfce recibo $recibo"; Conferir 'recibo da NFC-e' ($r -match '^104 ') $r
    $r = Cliente '--nfce --qrcode 2 autorizar'; $nfce = [regex]::Match($r, '[0-9]{44}').Value
    Fechar

    Abrir '--situacao nao-responder'
    $r = Cliente autorizar; Conferir 'sem resposta' ($r -match 'não respondeu') $r
    $chave = [regex]::Match($r, '[0-9]{44}').Value
    Fechar; Abrir ''
    $r = Cliente "consultar $chave"; Conferir 'a nota sem resposta não foi gravada' ($r -match '^217 ') $r
    Fechar

    Abrir '--situacao autorizar-sem-responder'
    $r = Cliente autorizar; Conferir 'autoriza e não responde' ($r -match 'não respondeu') $r
    $chave = [regex]::Match($r, '[0-9]{44}').Value
    $r = Cliente "consultar $chave"; Conferir 'a consulta acha a nota autorizada' ($r -match '^100 ') $r
    $r = Cliente "cancelar $chave"; Conferir 'cancela e não responde' ($r -match 'não respondeu') $r
    $r = Cliente "consultar $chave"; Conferir 'a consulta mostra o cancelamento' ($r -match '^101 ') $r
    Fechar

    Abrir '--demora 3'
    $tempo = Measure-Command { $script:r = Cliente status }
    Conferir "demora de 3 segundos" ($r -match '^107 ' -and $tempo.TotalSeconds -ge 3 -and $tempo.TotalSeconds -lt 6) "$($tempo.TotalSeconds) s, $r"
    Fechar

    Abrir '--rejeitar-proxima 778 --motivo "Informado NCM inexistente"'
    $r = Cliente autorizar; Conferir 'rejeita a próxima nota' ($r -match 'Nota: 778 Rejeição: Informado NCM inexistente') $r
    $r = Cliente autorizar; Conferir 'a seguinte volta ao normal' ($r -match 'Nota: 100 ') $r
    Fechar
    Abrir '--rejeitar-proxima 999'
    $r = Cliente 'inutilizar 6 1 2'; Conferir 'rejeita a próxima inutilização' ($r -match '^999 ') $r
    $r = Cliente 'inutilizar 6 1 2'; Conferir 'a mesma faixa depois' ($r -match '^102 ') $r
    Fechar
    Abrir ''
    $r = Cliente autorizar; $chave = [regex]::Match($r, '[0-9]{44}').Value
    Fechar; Abrir '--rejeitar-proxima 999'
    $r = Cliente "corrigir $chave `"O NOME DA RUA CERTO E OUTRO`""; Conferir 'rejeita o próximo evento' ($r -match 'Evento: 999 ') $r
    $r = Cliente "corrigir $chave `"O NOME DA RUA CERTO E OUTRO`""; Conferir 'o mesmo evento depois' ($r -match 'Evento: 135 ') $r
    Fechar

    Abrir '--prazo-cancelamento 1'
    Start-Sleep -Seconds 2
    $r = Cliente "cancelar $chave"; Conferir 'cancelamento fora do prazo' ($r -match 'Evento: 501 ') $r
    $r = Cliente "--nfce cancelar $nfce"; Conferir 'cancelamento da NFC-e fora do prazo' ($r -match 'Evento: 501 ') $r
    $r = Cliente "substituir $nfce $segunda"; Conferir 'substituição fora do prazo' ($r -match 'Evento: 501 ') $r
    Fechar
    Abrir '--svc-desativada'
    foreach ($svc in 'an', 'rs') {
        foreach ($comando in 'status', 'autorizar', 'inutilizar 7 1 1') {
            $r = Cliente "--svc $svc $comando"
            Conferir "SVC-$svc desativada: $comando" ($r -match "(?m)^114 SVC-$svc desabilitada") $r
        }
    }
    $r = Cliente autorizar; Conferir 'a Sefaz normal atende com a SVC desativada' ($r -match 'Nota: 100 ') $r
    Fechar

    Abrir '--rejeitar-todas 999'
    foreach ($i in 1, 2) { $r = Cliente autorizar; Conferir "rejeita todas ($i)" ($r -match 'Nota: 999 Rejeição: ') $r }
    Fechar

    Abrir '--recibo-105 2'
    $r = Cliente lote; $recibo = [regex]::Match($r, 'Recibo: ([0-9]{15})').Groups[1].Value
    foreach ($codigo in 105, 105, 104, 104) { $r = Cliente "recibo $recibo"; Conferir "consulta do recibo: $codigo" ($r -match "^$codigo ") $r }
    Fechar

    Abrir '--sem-conferir-cnpj'
    $r = Cliente teste
    $erros = @($r -split "`n" | Where-Object { $_ -cmatch 'ERRADO' })
    # Sem a conferência, o cancelamento passa, e os outros testes da mesma nota mudam junto.
    $notas = @($erros | Where-Object { $_ -cmatch 'Certificado (sem CNPJ|de outra empresa):' })
    Conferir 'sem conferir o CNPJ, a nota passa sem o 213 e o 292' `
        ($notas.Count -eq 2 -and -not ($notas -notmatch ': 100 \(esperado: (213|292)\)')) ($notas -join ' ')
    Conferir 'a inutilização também' ([bool]($erros -match 'Inutilização com certificado de outra empresa: 102')) ($erros -join ' ')
    Conferir 'e o evento também' ([bool]($erros -match 'Certificado sem CNPJ no evento: 135')) ($erros -join ' ')
    Fechar
}
finally {
    Fechar
    Remove-Item -Recurse -LiteralPath $tmp
}
if ($falhas) { "Com erro: $falhas"; exit 1 }
'Tudo certo.'
