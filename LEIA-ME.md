# MockNFe

Simulador local dos serviços da Sefaz, para testar a emissão de NF-e e NFC-e do ERP sem internet e sem valor fiscal.

## Compilar e usar

Precisa do Visual Studio 2022, com C++, e do vcpkg integrado a ele (`vcpkg integrate install`, uma vez só).

1. Abra `MockNFe.sln` e escolha a plataforma x64.
2. Aperte F5: ele compila e abre a janela do MockNFe, que é o projeto de inicialização.
3. Com ele aberto, rode o MockNFeCliente, que testa todos os serviços: no Gerenciador de Soluções, botão direito no projeto, Depurar > Iniciar Nova Instância.

Na primeira vez, a compilação demora vários minutos, porque o vcpkg baixa e compila as bibliotecas do `vcpkg.json`, como o wxWidgets, em `x64\vcpkg_installed`. Elas são só deste projeto.

Os executáveis ficam em `x64\Debug` e `x64\Release`. Para compilar sem abrir o Visual Studio, use `compilar.bat` (Release) ou `compilar.bat Debug`. Depois, na pasta do projeto, um em cada terminal:

```bat
x64\Release\MockNFe.exe
x64\Release\MockNFeCliente.exe
```

O cliente também envia uma coisa de cada vez: `autorizar`, `consultar CHAVE`, `cancelar CHAVE`, `corrigir CHAVE "TEXTO"`, `inutilizar SERIE INICIO FIM` e outros. Com `--svc an` ou `--svc rs`, usa a contingência. Com `--nfce`, a NFC-e: `--nfce --qrcode 2 autorizar` usa o QR Code versão 2, e `--offline`, a emissão em contingência. `substituir CHAVE SUBSTITUTA` cancela uma NFC-e que foi emitida de novo.

`--ajuda` mostra as opções dos dois. As notas ficam em `dados\mocknfe.db` (SQLite), na pasta do projeto. Um banco de antes dos eventos é copiado para `mocknfe-antes-dos-eventos.db` ao abrir. Para começar do zero, pare o MockNFe e apague esse arquivo.

### No Linux

Testado no Ubuntu 22.04, com o GCC 11 e o wxWidgets 3.3.3. Instale os pacotes, uma vez só:

```bash
sudo apt update
sudo apt install g++ cmake libssl-dev libxml2-dev libsqlite3-dev
sudo apt install libxml2-utils xmlsec1 curl   # só para os testes
```

Precisa também do wxWidgets 3.2 ou mais novo, com os arquivos de desenvolvimento. O pacote do Ubuntu 22.04 é o 3.0, que não serve: nele, compile o wxWidgets a partir do código-fonte. `wx-config --version` mostra a versão em uso.

Depois, na pasta do projeto:

```bash
cmake -S . -B x64/linux -DCMAKE_BUILD_TYPE=Release
cmake --build x64/linux -j4
x64/linux/MockNFe
```

Com ele aberto, rode `x64/linux/MockNFeCliente` em outro terminal. Para o teste de ponta a ponta, que abre o próprio servidor, use `bash testes/testar.sh x64/linux`.

Se a cpp-httplib do sistema faltar ou for antiga, como a do Ubuntu 22.04, o CMake baixa uma do GitHub. Por isso, a primeira configuração pode precisar de internet.

Se aparecer `Could NOT find OpenSSL` ou `Could NOT find LibXml2`, falta o `libssl-dev` ou o `libxml2-dev`.

#### No VS Code

Instale o `gdb` e as extensões C/C++ e CMake Tools, da Microsoft, e abra a pasta do projeto, não o `.sln`. A configuração está em `.vscode`, e os executáveis, de Debug, ficam em `build`.

- **Compilar:** Ctrl+Shift+B.
- **Depurar:** F5, com "MockNFe" escolhido em Executar e Depurar. O cliente também está lá: rode-o com o MockNFe aberto.
- **Testar:** Ctrl+Shift+P, Tarefas: Executar Tarefa de Teste.

## A janela

O MockNFe já abre atendendo. Se a porta estiver em uso, ele avisa: escolha outra e clique em Iniciar.

- **CSC da NFC-e:** o código de segurança do QR Code versão 2. O ERP precisa usar o mesmo.
- **Lista:** cada pedido, com a hora, o serviço (NF-e, NFC-e ou SVC), o resultado e a chave da nota. Os recusados também aparecem. Ficam os 500 últimos, só enquanto o programa está aberto.
- **Recebido e Resposta:** o texto do pedido escolhido. O mais novo é escolhido sozinho; clique em um mais antigo para ficar nele, e no último para voltar a acompanhar.
- **Resultado:** o que o MockNFe respondeu, com o detalhe do erro, como o campo que não passou no esquema. Esse detalhe não vai na resposta, porque a Sefaz também não o manda.
- **Formatar XML:** só muda o que aparece. Desmarcado, mostra o texto como chegou.
- **Limpar:** esvazia a tela. As notas continuam no banco.
- **Abrir pasta dos dados:** onde estão o banco e, em `certificados`, o `cliente.pfx`.

Uma conexão que cai antes do pedido, como a de um cliente sem certificado, não aparece na lista.

Para testes automáticos, `MockNFe.exe --sem-janela` escreve os pedidos no terminal. O terminal não espera o programa: use `start /wait` no `cmd`, ou feche-o com Ctrl+C.

## Simular

O grupo Simular, na janela, vale na hora, com o MockNFe atendendo. Enquanto algo estiver ligado, a janela avisa em laranja e no título. Ele sempre abre no normal.

| Na janela | No terminal | O que faz |
|---|---|---|
| Situação: Paralisado momentaneamente | `--situacao 108` | responde 108 |
| Situação: Paralisado sem previsão | `--situacao 109` | responde 109 |
| Situação: Não responder | `--situacao nao-responder` | fecha a conexão sem processar o pedido |
| Situação: Autorizar e não responder | `--situacao autorizar-sem-responder` | grava a nota, o evento ou a inutilização e fecha a conexão. O ERP precisa consultar a chave antes de enviar de novo |
| Situação em | `--situacao-em nfce` | onde a situação vale: na NF-e, na NFC-e ou nas duas |
| Demora | `--demora 30` | espera de 0 a 120 segundos antes de processar |
| Rejeitar: Só o próximo | `--rejeitar-proxima 778` | rejeita um envio (nota, evento ou inutilização) com o código e volta ao normal |
| Rejeitar: Todos | `--rejeitar-todas 778` | rejeita todos os envios com o código |
| Motivo | `--motivo "Informado NCM inexistente"` | o texto dessa rejeição |
| Recibo em processamento | `--recibo-105 2` | as primeiras consultas de cada recibo respondem 105 |
| Conferir o CNPJ do certificado, desmarcado | `--sem-conferir-cnpj` | aceita o `cliente.pfx` com qualquer empresa do ERP: não usa o 213 nem o 292 |
| SVC desativada | `--svc-desativada` | os endereços da contingência respondem 114 |
| (só no terminal) | `--prazo-cancelamento 60` | prazo do cancelamento, em segundos, para testar o 501 sem esperar |

A Situação não vale para a SVC: com a Sefaz do estado parada, a contingência continua atendendo, como na vida real. A demora e o Rejeitar valem para todos os endereços.

## Apontar o ERP para ele

O endereço é `https://127.0.0.1:8443`, com os mesmos caminhos da SVRS, a Sefaz Virtual do Rio Grande do Sul:

| Serviço | Caminho |
|---|---|
| NFeStatusServico4 | `/ws/NfeStatusServico/NfeStatusServico4.asmx` |
| NFeAutorizacao4 | `/ws/NfeAutorizacao/NFeAutorizacao4.asmx` |
| NFeRetAutorizacao4 | `/ws/NfeRetAutorizacao/NFeRetAutorizacao4.asmx` |
| NFeConsultaProtocolo4 | `/ws/NfeConsulta/NfeConsulta4.asmx` |
| NFeRecepcaoEvento4 | `/ws/recepcaoevento/recepcaoevento4.asmx` |
| NFeInutilizacao4 | `/ws/nfeinutilizacao/nfeinutilizacao4.asmx` |

### NFC-e

Tem endereço próprio, como na Sefaz: `/nfce` antes dos caminhos da tabela acima, como em `/nfce/ws/NfeAutorizacao/NFeAutorizacao4.asmx`. Uma NF-e ali volta com 775, e uma NFC-e no endereço da NF-e, com 450.

O QR Code pode ser da versão 2 ou da 3. A 2 usa o CSC: no MockNFe, o identificador é `1` e o código, `MOCKNFE-CSC-DE-TESTE-000001`. Mude na janela ou com `--csc-id` e `--csc`.

Na versão 3 off-line, a assinatura é a do manual do QR Code 6.0: RSA com SHA-1, em Base64, sobre os parâmetros antes do último `|`, com o mesmo certificado que assina a nota. Emitente com CPF só pode usar a versão 3.

Em contingência off-line (`tpEmis` 9), a nota precisa de `dhCont` e `xJust`. A SVC não atende a NFC-e (783).

A NF-e só pode ser off-line com o DANFE Simplificado Tipo 2 (`tpImp` 6), e o QR Code dela, se houver, passa pelas mesmas conferências.

### Contingência

Atende na mesma porta, com o banco de sempre: uma nota autorizada na contingência aparece também na consulta da Sefaz normal.

| SVC | Endereço | tpEmis | Estados |
|---|---|---|---|
| SVC-AN | `/svc-an/SERVICO/SERVICO.asmx`, como em `/svc-an/NFeAutorizacao4/NFeAutorizacao4.asmx` | 6 | os outros |
| SVC-RS | `/svc-rs` antes dos caminhos da tabela acima, como em `/svc-rs/ws/NfeAutorizacao/NFeAutorizacao4.asmx` | 7 | AM, BA, GO, MA, MS, MT, PE e PR |

A nota em contingência precisa de `dhCont` e `xJust`.

Na primeira execução, ele cria em `dados\certificados`:

- `cliente.pfx`, senha `1234`: certificado fictício da empresa, CNPJ 12.345.678/0001-95. Pode ir no cadastro de empresas do ERP. A Sefaz não o aceita.
- `servidor.crt`: o ERP precisa confiar nele para conectar. Não desligue a conferência do certificado no ERP por causa do teste.

A pasta `dados` tem chaves privadas, só de teste: não a distribua.

## O que ele faz

- Aceita SOAP 1.2 em HTTPS, exige certificado do cliente (qualquer um serve) e atende todas as UFs.
- Uma nota por lote usa resposta síncrona (`indSinc` 1). De 2 a 50 notas usam recibo (`indSinc` 0).
- Confere cada pedido pelos esquemas oficiais, da pasta `esquemas` ao lado do programa. Na autorização, um campo errado recusa o lote inteiro (225); nos outros serviços, é o 215.
- NF-e, modelo 55, e NFC-e, modelo 65, com QR Code versão 2 ou 3.
- Cancelamento (110111), em até 24 horas da autorização na NF-e e 30 minutos na NFC-e, e cancelamento por substituição da NFC-e (110112), em até 168 horas.
- Carta de correção da NF-e (110110), até 20 por nota. A consulta da nota traz os eventos.
- Inutilização de até 10.000 números por pedido.
- Contingência SVC-AN e SVC-RS.
- Respostas normais: 100, 101, 102, 103, 104, 106, 107, 128 e 135.
- Rejeições do pedido inteiro: 215, 217, 225, 236, 239, 243, 252, 404, 410, 452, 516, 587, 588 e 765.
- Rejeições de cada nota: 204, 206, 213, 228, 252, 253, 290, 291, 292, 297, 298, 450, 502, 539, 556, 557, 558, 570, 598, 703, 711, 713, 775, 783, 866 e 869.
- Rejeições só da NFC-e: 373, 394, 397, 398, 399, 444, 462, 464, 583, 704, 705, 706, 707, 709, 715, 716, 717, 729, 742, 753, 760, 789 e 865.
- Rejeições de cada evento: 213, 222, 252, 290, 291, 292, 297, 298, 450, 455, 491, 492, 493, 494, 501, 572, 573, 574, 577, 578, 580, 594, 775, 783 e 784.
- Rejeições da inutilização: 201, 213, 215, 224, 241, 252, 256, 290, 291, 292, 297, 298, 450, 453, 454, 563, 775 e 783.
- Pagamentos e troco: o total é o `vNFTot`, se a nota tiver, e senão o `vNF`. São Paulo não aplica o 866, da falta de troco: com `cUF` 35, essa nota é aceita.
- Só aceita homologação (`tpAmb` 2).

## O que ainda não faz

Uma nota autorizada aqui **ainda pode ser rejeitada pela Sefaz**. O MockNFe não confere os impostos, os totais, os cadastros nem se o certificado é da ICP-Brasil. Também faltam a mensagem compactada, os outros eventos, como a manifestação do destinatário, o cancelamento fora do prazo e o EPEC.

Na NFC-e, ele também não confere o prazo de envio da nota emitida em contingência off-line nem o endereço do site no QR Code.

## Pastas

- `src`: servidor e classes comuns. `cliente`: programa de teste.
- `esquemas`: esquemas oficiais da NF-e 4.00, pacote PL_010i (NT 2025.002), copiados do projeto sped-nfe. A compilação os copia para o lado do programa.
- `testes/simular.ps1`: testa cada simulação no Windows. O MockNFeCliente testa as rejeições.
- `testes/testar.sh`: teste de ponta a ponta no Linux, com xmllint, xmlsec1 e curl.
