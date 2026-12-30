# MockNFe

Simulador local dos serviços da Sefaz para NF-e e NFC-e. Serve para testar um ERP sem internet: a emissão, os eventos e o recebimento de notas.

**Só para testes.** As notas não têm valor fiscal, o programa não se liga à Sefaz e só aceita o ambiente de homologação (`tpAmb` 2).

## O que ele simula

- Autorização de NF-e e NFC-e, consulta da nota e do recibo e status do serviço.
- Cancelamento, cancelamento por substituição, carta de correção e inutilização.
- Contingência SVC-AN e SVC-RS, da NF-e, e off-line, da NFC-e.
- Manifestação do destinatário e distribuição de DF-e, que baixa o XML das notas recebidas.
- Problemas da vida real: Sefaz parada, falta de resposta, demora, rejeições e consumo indevido.

São dois programas: o **MockNFe**, o simulador, com uma janela que mostra o que recebeu e respondeu, e o **MockNFeCliente**, que envia notas fictícias a ele, pelo terminal.

## Compilar

### No Windows

Precisa do Visual Studio 2022, com C++, e do vcpkg integrado a ele (`vcpkg integrate install`, uma vez só).

1. Abra `MockNFe.sln` e escolha a plataforma x64.
2. Aperte F5: ele compila e abre a janela do MockNFe, que é o projeto de inicialização.

Na primeira vez, a compilação demora vários minutos, porque o vcpkg baixa e compila as bibliotecas do [vcpkg.json](vcpkg.json), como o wxWidgets, em `x64\vcpkg_installed`. Elas são só deste projeto.

Para compilar sem abrir o Visual Studio, use `compilar.bat` (Release) ou `compilar.bat Debug`. Os executáveis ficam em `x64\Release` e `x64\Debug`.

### No Linux

A versão anterior, ainda sem a distribuição e a manifestação, foi testada no Ubuntu 22.04, com o GCC 11 e o wxWidgets 3.3.3. A atual ainda não foi compilada no Linux.

Instale os pacotes, uma vez só:

```bash
sudo apt update
sudo apt install g++ cmake libssl-dev libxml2-dev libsqlite3-dev zlib1g-dev
sudo apt install libxml2-utils xmlsec1 curl   # só para os testes
```

Precisa também do wxWidgets 3.2 ou mais novo, com os arquivos de desenvolvimento. O pacote do Ubuntu 22.04 é o 3.0, que não serve: nele, compile o wxWidgets a partir do código-fonte. `wx-config --version` mostra a versão em uso.

Depois, na pasta do projeto:

```bash
cmake -S . -B x64/linux -DCMAKE_BUILD_TYPE=Release
cmake --build x64/linux -j4
x64/linux/MockNFe
```

Se a cpp-httplib do sistema faltar ou for antiga, como a do Ubuntu 22.04, o CMake baixa uma do GitHub. Por isso, a primeira configuração pode precisar de internet.

Se aparecer `Could NOT find OpenSSL`, `LibXml2` ou `ZLIB`, falta o `libssl-dev`, o `libxml2-dev` ou o `zlib1g-dev`.

### No VS Code, no Linux

Instale o `gdb` e as extensões C/C++ e CMake Tools, da Microsoft, e abra a pasta do projeto, não o `.sln`. A configuração está em `.vscode`, e os executáveis, de Debug, ficam em `build`.

- **Compilar:** Ctrl+Shift+B.
- **Depurar:** F5, com "MockNFe" escolhido em Executar e Depurar. O cliente também está lá: rode-o com o MockNFe aberto.
- **Testar:** Ctrl+Shift+P, Tarefas: Executar Tarefa de Teste.

## Primeiros passos

1. Abra o MockNFe, pelo Visual Studio ou por um terminal na pasta do projeto. Ele já começa atendendo em `https://127.0.0.1:8443`:

   ```bat
   x64\Release\MockNFe.exe
   ```

2. Em outro terminal, na mesma pasta, rode o MockNFeCliente, que testa todos os serviços:

   ```bat
   x64\Release\MockNFeCliente.exe
   ```

   No Visual Studio, com o MockNFe aberto: no Gerenciador de Soluções, botão direito no MockNFeCliente, Depurar > Iniciar Nova Instância.

   No Linux, os programas são `x64/linux/MockNFe` e `x64/linux/MockNFeCliente`.

3. No ERP, use os endereços e o certificado abaixo.

Na primeira execução, o MockNFe cria em `dados\certificados`:

- `cliente.pfx`, senha `1234`: certificado fictício da empresa, CNPJ 12.345.678/0001-95. A Sefaz não o aceita.
- `servidor.crt`: o ERP precisa confiar nele para conectar. Não desligue a conferência do certificado no ERP por causa do teste.

A pasta `dados` tem chaves privadas, só de teste: não a distribua.

As notas ficam em `dados\mocknfe.db` (SQLite). A pasta `dados` é criada onde o programa é iniciado: na do projeto, pelo Visual Studio ou pelos comandos acima. Use `--pasta` para escolher outra. Ao abrir um banco de uma versão anterior, ele grava antes uma cópia ao lado, como `mocknfe-antes-da-distribuicao.db`. Para começar do zero, feche o MockNFe e apague o `mocknfe.db`.

## A janela

O MockNFe já abre atendendo. Se a porta estiver em uso, ele avisa: escolha outra e clique em Iniciar.

- **CSC da NFC-e:** o código de segurança do QR Code versão 2. O ERP precisa usar o mesmo.
- **Nota recebida:** um fornecedor fictício emite notas para a sua empresa. Veja "Distribuição e manifestação".
- **Lista:** cada pedido, com a hora, o serviço (NF-e, NFC-e, SVC ou Nacional), o resultado e a chave da nota. Os recusados também aparecem. Ficam os 500 últimos, só enquanto o programa está aberto.
- **Recebido e Resposta:** o texto do pedido escolhido. O mais novo é escolhido sozinho; clique em um mais antigo para ficar nele, e no último para voltar a acompanhar.
- **Resultado:** o que o MockNFe respondeu, com o detalhe do erro, como o campo que não passou no esquema. Esse detalhe não vai na resposta, porque a Sefaz também não o manda. Na distribuição, mostra também cada documento já aberto, com o NSU e o tipo.
- **Formatar XML:** só muda o que aparece. Desmarcado, mostra o texto como chegou.
- **Limpar:** esvazia a tela. As notas continuam no banco.
- **Abrir pasta dos dados:** onde estão o banco e, em `certificados`, o `cliente.pfx`.

Uma conexão que cai antes do pedido, como a de um cliente sem certificado, não aparece na lista.

## Endereços

O endereço é `https://127.0.0.1:8443`. Os caminhos são os mesmos da SVRS, a Sefaz Virtual do Rio Grande do Sul:

| Serviço | Caminho |
|---|---|
| NFeStatusServico4 | `/ws/NfeStatusServico/NfeStatusServico4.asmx` |
| NFeAutorizacao4 | `/ws/NfeAutorizacao/NFeAutorizacao4.asmx` |
| NFeRetAutorizacao4 | `/ws/NfeRetAutorizacao/NFeRetAutorizacao4.asmx` |
| NFeConsultaProtocolo4 | `/ws/NfeConsulta/NfeConsulta4.asmx` |
| NFeRecepcaoEvento4 | `/ws/recepcaoevento/recepcaoevento4.asmx` |
| NFeInutilizacao4 | `/ws/nfeinutilizacao/nfeinutilizacao4.asmx` |

O Ambiente Nacional fica na mesma porta, em `/an`:

| Serviço | Caminho |
|---|---|
| NFeRecepcaoEvento4, só para a manifestação | `/an/NFeRecepcaoEvento4/NFeRecepcaoEvento4.asmx` |
| NFeDistribuicaoDFe | `/an/NFeDistribuicaoDFe/NFeDistribuicaoDFe.asmx` |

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

## Simular

O grupo Simular, na janela, vale na hora, com o MockNFe atendendo. Enquanto algo estiver ligado, a janela avisa em laranja e no título. Ele sempre abre no normal.

| Na janela | No terminal | O que faz |
|---|---|---|
| Situação: Paralisado momentaneamente | `--situacao 108` | responde 108 |
| Situação: Paralisado sem previsão | `--situacao 109` | responde 109 |
| Situação: Não responder | `--situacao nao-responder` | fecha a conexão sem processar o pedido |
| Situação: Autorizar e não responder | `--situacao autorizar-sem-responder` | grava a nota, o evento ou a inutilização e fecha a conexão. O ERP precisa consultar a chave antes de enviar de novo |
| Situação em | `--situacao-em nfce` | onde a situação vale: em todos, ou só na NF-e (`nfe`), na NFC-e (`nfce`) ou no Ambiente Nacional (`an`) |
| Demora | `--demora 30` | espera de 0 a 120 segundos antes de processar |
| Rejeitar: Só o próximo | `--rejeitar-proxima 778` | rejeita um envio (nota, evento ou inutilização) com o código e volta ao normal |
| Rejeitar: Todos | `--rejeitar-todas 778` | rejeita todos os envios com o código |
| Motivo | `--motivo "Informado NCM inexistente"` | o texto dessa rejeição |
| Recibo em processamento | `--recibo-105 2` | as primeiras consultas de cada recibo respondem 105 |
| Conferir o CNPJ do certificado, desmarcado | `--sem-conferir-cnpj` | aceita o `cliente.pfx` com qualquer empresa do ERP: não usa o 213, o 292, o 472 nem o 593 |
| Consumo indevido (656) | `--consumo-indevido` | a distribuição bloqueia, com o 656, quem consulta demais |
| Bloqueio de N minutos | `--tempo-bloqueio 60` | quanto dura o bloqueio. No terminal, é em segundos |
| SVC desativada | `--svc-desativada` | os endereços da contingência respondem 114 |
| (só no terminal) | `--prazo-cancelamento 60` | prazo do cancelamento, em segundos, para testar o 501 sem esperar |
| (só no terminal) | `--prazo-ciencia 60` | prazo da ciência da operação, em segundos, para testar o 596 |
| (só no terminal) | `--prazo-manifestacao 60` | o mesmo, das outras manifestações |
| (só no terminal) | `--prazo-download 60` | prazo para baixar pela chave, em segundos, para testar o 632 |

A Situação não vale para a SVC: com a Sefaz do estado parada, a contingência continua atendendo, como na vida real. A demora e o Rejeitar valem para todos os endereços.

## Distribuição e manifestação

A distribuição de DF-e é como a empresa descobre as notas emitidas para ela e baixa o XML. A manifestação do destinatário é como ela responde à nota.

Para testar no ERP:

1. Clique em Nota recebida, na janela, e digite o CNPJ da sua empresa, a quantidade e o valor.
2. No ERP, consulte a distribuição: vem um resumo de cada nota (`resNFe`).
3. Registre a ciência da operação e consulte de novo: agora vem a nota completa (`procNFe`), em um NSU novo.

O certificado precisa ser da mesma empresa, olhando os 8 primeiros caracteres do CNPJ. O `cliente.pfx` é do CNPJ 12.345.678/0001-95: para usar outro CNPJ com ele, desmarque Conferir o CNPJ do certificado.

O MockNFeCliente faz o mesmo sem o ERP: veja "O MockNFeCliente", mais abaixo.

O que cada um recebe:

| Quem | O que recebe |
|---|---|
| Destinatário | o resumo da nota e o do cancelamento. Depois da ciência, da confirmação ou da operação não realizada, a nota completa e, dali em diante, os eventos completos. O desconhecimento não libera a nota |
| Transportador e quem está no `autXML` | a nota completa e o cancelamento |
| Emitente | só as manifestações do destinatário |

- Cada CNPJ ou CPF tem a sua sequência de NSU, e cada consulta traz até 50 documentos. As notas que já estavam no banco também entram.
- A NFC-e não entra na distribuição nem tem manifestação.
- A ciência pode ser registrada até 10 dias depois da autorização, e as outras, até 90. Vale a última. Se ela for a confirmação, a nota não pode ser cancelada (221).
- O XML da nota sai igual ao que chegou, e a assinatura continua valendo.
- Os esquemas oficiais da distribuição ainda só aceitam números no CNPJ. O MockNFe aceita também letras, mas o ERP não deve conferir esses documentos pelo esquema.

Com Consumo indevido ligado, o 656 aparece ao consultar de novo depois de já ter recebido tudo, ao usar um `ultNSU` que não é o da última resposta e na consulta 21 por chave ou por NSU. Consultar durante o bloqueio recomeça o tempo. Liberar consultas tira o bloqueio de todos, e fechar o MockNFe também.

## Pelo terminal

`--ajuda` mostra todas as opções dos dois programas.

### O MockNFe

| Opção | O que faz |
|---|---|
| `--porta 8443` | a porta |
| `--endereco 127.0.0.1` | o endereço em que atende. O padrão é só este computador |
| `--pasta dados` | onde ficam o banco e os certificados |
| `--sem-certificado` | não exige o certificado do cliente |
| `--sem-janela` | escreve os pedidos no terminal, para testes automáticos |

As opções das simulações estão em "Simular". No Windows, com `--sem-janela`, o terminal não espera o programa: use `start /wait` no `cmd`, ou feche-o com Ctrl+C.

### O MockNFeCliente

| Comando | O que faz |
|---|---|
| `teste` | testa todos os serviços e confere as respostas. É o padrão |
| `status` | consulta o status do serviço |
| `autorizar` | cria, assina e envia uma nota |
| `lote` e `recibo NUMERO` | envia duas notas em um lote e consulta o recibo |
| `consultar CHAVE` | consulta uma nota |
| `cancelar CHAVE` | cancela uma nota |
| `corrigir CHAVE "TEXTO"` | envia uma carta de correção |
| `inutilizar SERIE INICIO FIM` | inutiliza números |
| `substituir CHAVE SUBSTITUTA` | cancela uma NFC-e que foi emitida de novo |
| `receber CNPJ` | um fornecedor fictício emite notas para esse CNPJ ou CPF |
| `distribuir` | mostra os documentos que a empresa recebeu |
| `manifestar CHAVE TIPO` | `ciencia`, `confirmacao`, `desconhecimento` ou `nao-realizada` |
| `baixar CHAVE` | grava o XML da nota na pasta em que você está, ou o resumo, antes da manifestação |

- `--svc an` ou `--svc rs` usa a contingência.
- `--nfce` usa a NFC-e: `--nfce --qrcode 2 autorizar` usa o QR Code versão 2, e `--offline`, a emissão em contingência.
- `--salvar PASTA` grava os XMLs enviados e recebidos.

Um exemplo de nota recebida, do começo ao fim. O MockNFeCliente cria sozinho o certificado do CNPJ escolhido:

```bat
x64\Release\MockNFeCliente.exe receber 98765432000198 --quantidade 3 --valor 150,00
x64\Release\MockNFeCliente.exe distribuir --cnpj 98765432000198
x64\Release\MockNFeCliente.exe manifestar CHAVE ciencia --cnpj 98765432000198
x64\Release\MockNFeCliente.exe baixar CHAVE --cnpj 98765432000198
```

Em `distribuir`, `--nsu 50` traz só o que vem depois do NSU 50.

## Testes

- O MockNFeCliente, sem comando, testa os serviços e as rejeições.
- [testes/simular.ps1](testes/simular.ps1) testa as simulações e os prazos, no Windows. Ele abre o próprio servidor:

  ```powershell
  powershell -ExecutionPolicy Bypass -File testes\simular.ps1 Release
  ```

- [testes/testar.sh](testes/testar.sh) testa de ponta a ponta no Linux, com xmllint, xmlsec1 e curl. Também abre o próprio servidor:

  ```bash
  bash testes/testar.sh x64/linux
  ```

## O que ele confere

- Aceita SOAP 1.2 em HTTPS, exige certificado do cliente (qualquer um serve) e atende todas as UFs.
- Uma nota por lote usa resposta síncrona (`indSinc` 1). De 2 a 50 notas usam recibo (`indSinc` 0).
- Confere cada pedido pelos esquemas oficiais, da pasta `esquemas` ao lado do programa. Na autorização, um campo errado recusa o lote inteiro (225); nos outros serviços, é o 215.
- NF-e, modelo 55, e NFC-e, modelo 65, com QR Code versão 2 ou 3.
- Cancelamento (110111), em até 24 horas da autorização na NF-e e 30 minutos na NFC-e, e cancelamento por substituição da NFC-e (110112), em até 168 horas.
- Carta de correção da NF-e (110110), até 20 por nota. A consulta da nota traz os eventos.
- Manifestação do destinatário (210200, 210210, 210220 e 210240) e distribuição de DF-e por último NSU, por NSU e por chave.
- Inutilização de até 10.000 números por pedido.
- Contingência SVC-AN e SVC-RS.
- Respostas normais: 100, 101, 102, 103, 104, 106, 107, 128, 135, 137 e 138.
- Rejeições do pedido inteiro: 215, 217, 225, 236, 239, 243, 252, 404, 410, 452, 516, 587, 588 e 765.
- Rejeições de cada nota: 204, 206, 213, 228, 252, 253, 290, 291, 292, 297, 298, 450, 502, 539, 556, 557, 558, 570, 598, 703, 711, 713, 775, 783, 866 e 869.
- Rejeições só da NFC-e: 373, 394, 397, 398, 399, 444, 462, 464, 583, 704, 705, 706, 707, 709, 715, 716, 717, 729, 742, 753, 760, 789 e 865.
- Rejeições de cada evento: 213, 221, 222, 252, 290, 291, 292, 297, 298, 450, 455, 491, 492, 493, 494, 501, 572, 573, 574, 577, 578, 580, 594, 775, 783 e 784.
- Rejeições só da manifestação: 575, 595, 596, 650, 651 e 655.
- Rejeições da distribuição: 215, 217, 236, 239, 252, 404, 472, 489, 490, 589, 593, 614 a 619, 632, 640, 641, 653 e 656.
- Rejeições da inutilização: 201, 213, 215, 224, 241, 252, 256, 290, 291, 292, 297, 298, 450, 453, 454, 563, 775 e 783.
- Pagamentos e troco: o total é o `vNFTot`, se a nota tiver, e senão o `vNF`. São Paulo não aplica o 866, da falta de troco: com `cUF` 35, essa nota é aceita.

## O que ele não confere

Uma nota autorizada aqui **ainda pode ser rejeitada pela Sefaz**. O MockNFe não confere os impostos, os totais, os cadastros nem se o certificado é da ICP-Brasil. Na NFC-e, também não confere o prazo de envio da nota emitida em contingência off-line nem o endereço do site no QR Code.

Ainda não existem a mensagem compactada, o cancelamento fora do prazo, o EPEC e os outros eventos.

Pode ser diferente da Sefaz:

- A distribuição só tem NF-e e os eventos dela, e a consulta por NSU não esconde os documentos com mais de 90 dias.
- A confirmação e a operação não realizada são aceitas em nota já cancelada.
- O texto das rejeições 472, 640 e 641 pode ser outro.

## Pastas

- [src](src): o simulador e as classes comuns. [cliente](cliente): o MockNFeCliente.
- [esquemas](esquemas): esquemas oficiais da NF-e, pacote PL_010i (NT 2025.002), copiados do projeto sped-nfe. A compilação os copia para o lado do programa.
- [testes](testes): os testes automáticos.
