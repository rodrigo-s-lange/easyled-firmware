# M0 — roteiro de fechamento em bancada

Data de preparação: 2026-10-18; unidade substituída em 2026-10-31
Referência histórica inicial: `easyled-firmware/main` contém `380d210`
Unidade M0 atual: `hardware_id=08d1f96b6bb0`, porta local `COM6`

**Atualização de coordenação vigente: 05/12/2026.** Última imagem física
registrada: `0.1.0-m0.7ada4de.1203.spidma2`, SPI/DMA, configuração 10/Plasma.
RTC1 está integrada em código na PR #11, mas ainda não está na placa.
Ver a seção [RTC1 e estado preservado](#rtc1-e-estado-preservado--05122026)
e o [parecer versionado](RUNTIME-CONTROL-REVIEW-20261205.md). Registros
anteriores mantêm sua data e não equivalem a novas operações físicas.

Este arquivo é o checklist operacional para fechar o M0 com uma unidade real.
Ele não contém e nunca deve receber senhas, tokens, segredos ou certificados
privados. Marque um gate somente quando sua evidência estiver registrada.

```mermaid
flowchart LR
    G0["✅ G0<br/>Bancada validada"] --> G1["✅ G1<br/>Pacote utilizado no boot"]
    G1 --> G2["✅ G2<br/>Perfil operacional utilizado"]
    G2 --> G3["✅ G3<br/>Identidade provisionada"]
    G3 --> G4["✅ G4<br/>Boot provisionado"]
    G4 --> G5["✅ G5<br/>MQTT + telemetria"]
    G5 --> G6["✅ G6<br/>Config 10 / Plasma"]
    G6 --> G7["G7<br/>Falhas e reboot"]
    G7 --> G8["G8<br/>M0 encerrado"]
```

## Estado resumido

| Gate | Estado | Responsável principal | Resultado exigido |
|---|---|---|---|
| G0 — bancada | ✅ concluído | Firmware/lab | Unidade, boot seguro e matriz GPIO16/372 GRB validados |
| G1 — pacote do backend | ✅ pacote utilizado no primeiro boot de 30/11; conferir ambiente antes de nova janela | Plataforma | Entrega privada e flags/ingestão prontas; estado do ambiente exige evidência própria |
| G2 — perfil local | ✅ operacional utilizado nos boots registrados, incluindo spidma2; RTC1 físico ainda pendente | Firmware/lab | Build operacional privado com versão/hash e datas TLS conferidos |
| G3 — identidade NVS | ✅ provisionada e reutilizada nos boots registrados | Firmware/lab | Backup/readback preservados; nenhuma nova operação NVS prevista nesta revisão |
| G4 — bootstrap | ✅ concluído em 30/11/2026 | Conjunto | HTTPS 200, credencial MQTT durável, WSS conectado |
| G5 — telemetria | ✅ concluído em 30/11/2026 | Conjunto | `state` e `capability_reported` ingeridos e correlacionados |
| G6 — comando real | ✅ configuração 10/Plasma com ACK e aceite visual registrados; set_runtime físico pendente | Conjunto | `apply_config` chega e termina em `command_applied` |
| G7 — recuperação | ⏳ reboot/reconexão registrados; demais aceites continuam pendentes | Conjunto | Reboot, duplicata e falha preservam o estado correto |
| G8 — aceite | ⬜ pendente | Rodrigo | Pacote de evidências revisado e M0 declarado concluído |

### Preparação de primeiro boot — atualização de 27/11/2026

**Registro histórico da preparação de 27/11; ver a atualização de 05/12 no início.**
Cadastro, claim e primeira credencial HTTPS não serão repetidos. R2 técnica
(22 testes independentes sem skips) e R2.1 documental continuam aprovadas;
não foi refeita essa revisão. Nenhuma ferramenta foi conectada à placa nesta
rodada, não houve nova leitura física, reset, apagamento, gravação, imagem NVS
operacional, emissão de credencial ou alteração de serviços.

O próximo marco autorizado para preparação é primeiro boot provisionado,
bootstrap HTTPS, MQTT autenticado/assinatura cmd QoS1, ingestão correlacionada
de state/capability_reported e um reboot/reconexão. **apply_config fica para a
janela seguinte.** Publicador OFF e ausência de comandos/outbox/retained cmd
são gates prévios e devem permanecer assim durante toda a primeira prova.
G6, o restante de G7 e G8 continuam pendentes de seus próprios aceites.

- [x] Lidos REVIEW-R2.1-DOC, handoff e este roteiro no pacote R2.1 do servidor.
- [x] Tupla conferida com o manifesto Claude v2: tenant
  `492fa4a4-08ba-4363-90c0-08f7501f769a`, device
  `a1278daf-b553-45d6-a4a2-4c68227ff180`, binding
  `dfbf8ba6-58d1-475a-936e-eb6581baa6f1`, generation `1`, hardware
  `08d1f96b6bb0`; endpoints/trust_ref/PEM conferem.
- [x] Backup histórico de 4 MiB e recortes conferidos offline; tabela oficial
  analisada. `app0` antiga ocupa 0x10000–0x30FFFF; o futuro easyled tem
  126741 bytes não FF. Não é elegível ao guard R2.
- [x] [Transição, comandos sujeitos a autorização e recuperação](M0-FIRST-BOOT-LAYOUT-TRANSITION.md)
  preparados: preservar NVS antiga 0x9000–0xDFFF, tratar antigo otadata
  0xE000/0x2000 e futuro easyled 0x190000/0x20000 somente após backup novo e
  aprovação explícita. Manter GPIO0 baixo/download do início até o readback;
  não permitir boot intermediário que escreva na NVS compartilhada.
- [x] [Build sintético completo](M0-FIRST-BOOT-BUILD-REPORT.md) em fonte isolada
  e diretório com ACL privada: `m0-syn-8187c33-1127`, ESP-IDF 6.0.2,
  1135504 bytes, SHA-256
  `11b464086efcb37ae2ee6fa7aa46dda39a107f2caeea6f71ced74f062dab52a9`.
  Datas TLS habilitadas no config gerado; PEM GTS Root R4 e trust_ref
  presentes no binário; ESP32/4 MiB/sem PSRAM e perfil preservados. **Nunca
  gravar esse sintético na placa.**
- [x] Dez testes novos da ferramenta offline de mapa/readback/preservação
  passaram no Windows e no servidor Linux, sem skips. Código de firmware e
  geradores R2 inalterados. Sintaxe dos seis blocos PowerShell e da captura
  Python conferida sem execução de comandos físicos.
- [x] [Gates da prova conjunta e correlação](M0-FIRST-BOOT-JOINT-PROOF.md)
  preparados com sinais que o código realmente emite.
- [ ] Reunir SSID, arquivo de senha Wi-Fi e entrega/uso privado autorizado do
  pacote Claude; perfil v2 ainda tem SSID/versão nulos e senha ausente.
- [ ] Gerar perfil e compilar operacional privado, registrando versão/hash/mapa.
- [ ] Backend confirmar estado efetivo/ingestão e autorizar a janela de emissão
  MQTT, mantendo publicador OFF. O override preparado não prova implantação.
- [ ] Autorizar acesso/backup novo e, depois de conferir seu conteúdo, os
  intervalos destrutivos específicos. Nenhuma operação física foi autorizada
  por esta entrega preparatória.

Evidências públicas desta preparação:
`C:\Users\Familia\.codex\artifacts\m0-firstboot-prep-20261127`.
Pacote novo versionado no servidor: consultar `ENTREGA.txt` dessa preparação;
R2/R2.1 e backups anteriores permanecem preservados. Header/binários/builds/
dumps não são incluídos no pacote de revisão público.

## G0 — nova unidade de bancada ✅

- [x] Repositório correto: `easyled-firmware`.
- [x] Na validação original, `main` e `origin/main` alinhados; implementação
  funcional inclui `380d210`. O checkpoint da retomada está registrado em G1.
- [x] Porta: `COM6`, CP210x operacional.
- [x] Chip: ESP32-D0WDQ6-V3, revisão 3.1, flash de 4 MB.
- [x] MAC eFuse confirmada três vezes e por CRC: `08:d1:f9:6b:6b:b0`.
- [x] `hardware_id`: `08d1f96b6bb0`.
- [x] Secure boot e flash encryption desativados; UART download habilitado.
- [x] Backup integral anterior à primeira gravação preservado e verificado.
- [x] Firmware encontrado: `esp32-arduino-lib-builder`, compilado em
  2020-12-04, sem identidade EasyLED.
- [x] Saída física confirmada: GPIO16, 372 pixels GRB, matriz 31×12 em
  serpentina por colunas; nenhuma outra GPIO de pixels conectada.
- [x] Smoke visual isolado confirmou vermelho, verde, azul, uma coluna branca
  varrendo fundo vermelho e o padrão azul/verde em todos os 372 pixels.
- [x] Firmware de produto restaurado após o smoke; segundo boot confirmou
  estado durável vazio, rede desabilitada e matriz apagada.
- [x] Build do produto aprovado; validações: bootstrap 164, contrato 468,
  credenciais MQTT 298 e sessão MQTT 98, todas `ALL_PASS`.

A unidade anterior `hardware_id=142b2fdcfa5c` foi retirada do M0 em
2026-10-31 por dano físico. Seu backup permanece preservado separadamente e
nenhuma identidade, segredo ou binding será reutilizado na unidade nova.

### Evidência do smoke visual e da restauração

O smoke foi compilado fora do repositório e gravado somente na aplicação em
`0x10000`. A tabela de partições e as partições NVS não foram substituídas. A
firmware de produto foi regravada no mesmo endereço imediatamente após a
confirmação visual.

| Evidência | SHA-256 |
|---|---|
| `easyled_matrix_smoke.bin` | `705b5784fc8eb48f80ed8de0875d3ea27061fa160fabf05ce09893b37d3d4fd2` |
| `matrix-smoke-serial.txt` | `1442fd342d183e352bfcbe850ed8dc1882287200b59101e828e6559c46399dbf` |
| `easyled_firmware.bin` restaurado | `82f54c7859969fb4abdd0348910ac8f42a3e859963966670d3b7e1135ece2434` |
| `product-restored-serial.txt` | `1b1d8443425c63059c835c42c71847531b5d0ac99ca0f5ab883686a87dfb57a1` |

Artefatos locais:
`C:\Users\Familia\.codex\artifacts\easyled-matrix-smoke-20261031`.

**Estado da placa em 2026-11-26.** A leitura da MAC na COM6 confirmou a unidade
`08d1f96b6bb0`. O firmware EasyLED `68f3a9e` está gravado na partição da
aplicação. A serial confirmou inicialização da GPIO16, estado de pixels
durável vazio e rede desabilitada na ausência de perfil local. O log
`easyled-product-boot-20261126.log` está nos artefatos do ensaio G6 e tem
o mesmo SHA-256 de `product-restored-serial.txt` na tabela acima.

## G1 — pacote obrigatório do backend ⏳

### Revisão restrita R2 do guard NVS — 2026-11-27

A revisão independente do pacote R1 no servidor demonstrou que o parser
ESP-IDF 6.0.2 em modo `minimal` também retorna lista vazia para dumps 00/55,
FF com resíduos e NVS inicializada sem valores. Isso invalidou a inferência
de partição apagada usada pelo gerador; o pacote R1 fica preservado para
auditoria, sem aceite para gerar uma imagem operacional.

R2 exige leitura direta de exatamente 0x20000 bytes, integralmente 0xFF.
Qualquer outro conteúdo é recusado antes de ler o segredo ou gerar a imagem.
`--confirm-fresh-partition` é rejeitado; a falta de dump não tem fallback.
Região com bytes da aplicação antiga, NVS inicializada/corrompida ou dados
exige procedimento separado. Não apagar como consequência automática da recusa.

Escopo desta rodada: ferramenta, documentação e testes sintéticos. Contrato
TLS, PEM, layout do blob e perfil físico foram preservados. Não há autorização
de placa, geração com segredos operacionais, reemissão ou mudanças de serviços.
O [relatório R2](M0-NVS-GUARD-R2.md) contém o delta e a reprodução completa;
G1 e os demais gates físicos não recebem aceite por esses testes locais.
Resultado: 22 testes passaram no Windows e no servidor Linux, sem skips;
imagem sintética FF idêntica à R1. O novo pacote inclui fixture pública e
dependências exatas do gerador para repetir os testes sem checkout completo.

### Atualização informada em 2026-11-27

Rodrigo informou que API, WSS e backend MQTT passaram pela primeira janela
operacional, com origem `https://easyled-api.easysmart.com.br` e URI
`wss://easyled-mqtt.easysmart.com.br/mqtt`. A placa acessará a borda pública
Cloudflare; a CA privada entre backend/túnel e broker não é sua âncora TLS.
Essa informação atualiza o relato histórico de serviços desativados abaixo.
A primeira preparação foi offline. A checagem externa TLS/HTTP/WebSocket
mais recente está registrada abaixo; a placa não foi acessada.

**Atualização mais recente da plataforma, informada por Rodrigo:**
`08d1f96b6bb0` já foi cadastrada e reivindicada, e a primeira credencial HTTPS
foi emitida. Bootstrap e bearer estão em arquivos protegidos. Reutilizar os
arquivos existentes; não repetir cadastro, claim nem emissão HTTPS.
G1 ainda precisa reunir no laboratório a tupla real e os caminhos privados
corretos, conferir formato/hash do bootstrap e política/tópicos emitidos e
combinar a janela da placa. Isso não foi marcado como prova de
bootstrap/telemetria desta placa ou de liberação do primeiro comando real.

O literal proposto `easysmart-edge-webpki-v1` (24 bytes) é compatível com o
resolver atual mediante perfil/recompilação, sem alteração C++. O template
agora contém esse nome e o pacote público
`tools/trust/easysmart-edge-webpki-v1.pem` contém a raiz GTS Root R4 oficial:
765 bytes, SHA-256
`7e8b80d078d3dd77d3ed2108dd2b33412c12d7d72cb0965741c70708691776a2`.
Essa raiz está no bundle completo do ESP-IDF 6.0.2. O teste externo validou
TLS 1.2/hostname/datas dos dois endpoints usando somente essa raiz e confirmou
upgrade WebSocket `/mqtt` com HTTP 101/subprotocolo mqtt. A API respondeu
HTTP 404 no HEAD da raiz; isso não é teste de saúde da API.
Não foi usado segredo, não houve MQTT CONNECT ou emissão de credencial.
Evidência: `C:\Users\Familia\.codex\artifacts\m0-tls-20261127\edge-check\tls-http-wss-report.json`.
O teste foi no computador; TLS e heap na placa continuam pendentes.

O [contrato e roteiro de provisionamento](M0-PROVISIONING-HANDOFF.md) registra
o código conferido em `8187c33`, o build preservado `68f3a9e`, o layout NVS
exato e as ferramentas preparadas: perfil local a partir de arquivos privados
e gerador de identidade com `--secret-file`. Só o bootstrap é provisionado em
NVS; bearer, tupla, endpoints e PEM são campos compilados. WSS exige PEM
explícito mesmo para a borda pública. Foi constatado
`MBEDTLS_HAVE_TIME_DATE=false` no build preservado e ausência dessa ativação
nos defaults atuais; o fragmento opt-in `tools/m0-tls.sdkconfig.defaults` prepara
a ativação para o novo build. Não houve mudança do `sdkconfig` atual.

As verificações locais de geração/perfil usaram apenas fixtures públicas existentes. Nenhum
valor operacional foi inventado, nenhum perfil real foi instalado e nenhuma
NVS/flash foi escrita ou apagada. G0 e smoke visual não foram repetidos.
G2–G8 continuam sem aceite; G7 e G8 permanecem pendentes de seus próprios
critérios. A próxima gravação deverá reconfirmar MAC, backup e tabela vigente.

### Correspondência de perfil de laboratório — 2026-11-27

Rodrigo informou que o tenant de laboratório foi criado, a plataforma está
pronta para cadastrar a unidade e o SKU disponível é `EL-ES32-2C-R1`, com
`fw_target=es32_2c`, perfil `ESP32-WROOM-32` sem PSRAM e slots 0 digital,
1 dimmer e 2 expansão.

**Correspondência funcional conferida: esse SKU pode representar a bancada
M0 `08d1f96b6bb0`, com somente o slot 0 habilitado.** Este registro é restrito
ao laboratório e não atesta que a placa seja uma PCB comercial ES32-2C.
Não exige alteração de catálogo, código do firmware ou NVS.

| Campo/slot | Correspondência para este laboratório |
|---|---|
| SKU / alvo da plataforma | `EL-ES32-2C-R1` / `es32_2c`, identificação lógica fornecida pela plataforma; o firmware não compara esses campos em runtime |
| Build de referência da unidade | `68f3a9e`, `build-m0-lab-20261031/easyled_firmware.bin`; SHA-256 `82f54c7859969fb4abdd0348910ac8f42a3e859963966670d3b7e1135ece2434` |
| Configuração desse build | ESP-IDF 6.0.2; `IDF_TARGET=esp32`, `SPIRAM=false`, flash 4 MiB (`config/sdkconfig.json`) |
| Slot 0 — `digital_out` | Habilitado; binding local GPIO16; `strip_type=WS2812B`, `pixel_count=372`, `color_order=GRB`, `reversed=false` |
| Slot 1 — `dimmer_out` | Desativado na plataforma e omitido do payload. Não usar o binding compilado de pixels GPIO17 como se implementasse o dimmer do catálogo |
| Slot 2 — `expansion` | Desativado na plataforma e omitido do payload; `inputs=[]` |
| Canvas/ledmap | 31×12 em serpentina por colunas; mesma topologia de `validation/fixtures/m0-physical-matrix-31x12.json`, já exercitada no parser/ativação física; a plataforma deve criar a versão para o dispositivo real |

Evidência de código: `main/main.cpp` associa slot 0 à GPIO16, com safe blank
de 372 GRB; o safe count de GPIO17 é zero.
`TransactionalPixelActivationTarget::resolveOutputs` resolve apenas as saídas
pedidas no payload. `pixels_payload::parseOutputs` aceita `digital_out`, até
2048 pixels por saída, e não consome `enabled`: acrescentar um dimmer com
`enabled:false` ao JSON não o torna aceitável. O payload M0 deve conter
**somente a saída 0**, sem slots 1/2 e sem entradas.

No backend consultado em modo leitura, `fetchEnabledSlots`, em
`api/go-api/handlers/device_config_versions.go` (revisão `b36c88ffad1f`),
seleciona `WHERE device_id = $1 AND enabled = true` e exclui `expansion` do
payload. Assim, manter os demais slots desativados é compatível com a montagem
canônica documentada no código; não é prova de que a unidade já foi cadastrada.

Os arquivos `main/`, `components/`, `sdkconfig.defaults` e
`partitions_network.csv` não têm diferenças entre `68f3a9e` e o HEAD
`8187c33`. A fixture de referência tem 2578 bytes e SHA-256
`c20724464952fab3d52a197c82870685265dda07346dc6f779c5c1395225281f`.
Seu UUID sintético não deve ser usado no cadastro/configuração reais.
Cadastro, claim e tupla definitiva continuam a cargo da plataforma. Nenhuma
gravação, novo smoke ou `apply_config` foi realizado nesta conferência.

Registro local verificável desta correspondência:
`C:\Users\Familia\.codex\artifacts\m0-tls-20261127\profile-mapping-evidence.txt`.
SHA-256: `e16d9918799c5768156f6bc85489a9a25835dc38e8fe36d78f3079891d96c3c7`.

### Histórico reportado em 2026-11-26

**Status reportado pela equipe de plataforma em 2026-11-26.** A versão
`b36c88ffad1f` está implantada e a API foi reportada saudável. O procedimento
assistido passou em laboratório com a API real. Emissão de credenciais MQTT,
backend MQTT e publicador continuam desativados, e as rotas públicas EasyLED
estavam indisponíveis nas verificações. A preparação de rede/TLS segue em
revisão. O cadastro da unidade `08d1f96b6bb0` ainda precisa ser conferido no
banco. A equipe pode combinar o canal privado agora e entregará as credenciais
depois de confirmar cadastro, claim, tupla ativa e ambiente operacional.
A janela do primeiro `apply_config` segue pendente dessas confirmações.

### Retomada de G1 em 2026-11-26

Conferência local, sem novo ensaio de bancada:

- Diretório de trabalho: `C:\Users\Familia\Desktop\Projects\easyled-firmware`.
  Branch `main`, HEAD `8187c338ee57cda790fe7c8a3472f78d913913cf`; árvore limpa
  antes desta atualização. `git rev-list --left-right --count origin/main...HEAD`
  retornou `0 4`, em relação à referência remota **local**, sem fetch/pull.
- `git status`, `git log` e `git worktree list --porcelain` confirmaram cinco
  worktrees: este checkout e os de bootstrap, credenciais MQTT, integração de
  sessão MQTT e compatibilidade P1. Branches, HEADs e caminhos completos estão
  no registro local abaixo; commits, branches e cadastros de worktree preservados.
- O checkout vizinho de `easyled-platform` está limpo em
  `ceb30b1988991a3b252859f1679b5dfd87c3e2bf`, dois commits atrás de seu
  `origin/main` local. O contrato e os dois procedimentos foram consultados
  somente por leitura com `git show b36c88ffad1f:<caminho>`, na revisão
  `b36c88ffad1fc2bf819e1e841d52676a2cdc9df7`.
- A fixture continua com 2578 bytes e SHA-256
  `c20724464952fab3d52a197c82870685265dda07346dc6f779c5c1395225281f`.
  O log existente `matrix-boot.log`, linha 60, contém
  `M0_MATRIX_RENDER_GATE_OK`; seu SHA-256 é
  `c18ec55811ccfd9125fa5866547d28927c06a587e4e278c08e82d057a87e12ac`.
  Os hashes do binário `68f3a9e` e do log de restauração também coincidem com
  G0. Essa leitura preserva a evidência anterior; não é novo aceite visual.

**Decisão: G1 continua pendente.** Não foi fornecida nesta retomada nova
liberação da equipe nem evidência atual do ambiente implantado. O último
status operacional disponível é o relato da equipe acima; os commits locais
não comprovam implantação, saúde atual ou ativação de MQTT/publicador.

**Primeiro bloqueio:** falta confirmar no ambiente o cadastro, o claim e o
vínculo ativo de `hardware_id=08d1f96b6bb0`, com a tupla definitiva
`device_id`/`hardware_binding_id`/`generation`. A equipe de backend/plataforma
resolve essa confirmação; o proprietário participa se o claim ainda estiver
pendente. `m0-provision-board --verify` consistente comprova o cadastro e os
arquivos por hash, mas não comprova claim, binding ativo ou placa online.
O procedimento dessa CLI não abre claimability nem emite credenciais: a
abertura assistida aceita para o M0 é uma operação separada da plataforma.
Depois dessa confirmação, ainda é obrigatório completar o pacote G1 e
comprovar a liberação operacional dos serviços antes de iniciar G2.

Registro verificável dos comandos, resultados, Git blobs dos documentos
consultados e hashes dos artefatos existentes:
`C:\Users\Familia\.codex\artifacts\easyled-m0-resume-20261126\checkpoint-8187c33.txt`.
SHA-256: `876f6a1788ee67d6322e2da3946af84d66d659d6034cff5aab7b7aea330cc255`.
O registro foi capturado antes desta edição do roteiro. Não houve acesso à
placa, alteração de perfil/NVS/flash ou escrita no backend. G2–G8 continuam
pendentes, incluindo inspeção visual dos quatro cantos e o ACK do mesmo
`command_id`; G7 e G8 aguardam seus próprios aceites.

Não iniciar apagamento ou provisionamento da NVS até este pacote estar
completo. A plataforma deve entregar por canal apropriado:

### Bloqueio de sequência identificado em 2026-10-18

A sequência proposta pela plataforma contém duas operações que o firmware
atual ainda não implementa:

- abrir `claimability` e executar o claim pela rede;
- obter e persistir o bearer HTTPS por
  `POST /api/v1/device-bootstrap/{hardware_id}/https-credential`.

Além disso, o boot provisionado falha fechado antes de iniciar a rede quando
`device_id`, `hardware_binding_id` ou `generation` estão ausentes, e a resposta
da emissão MQTT é aceita somente quando repete exatamente essa mesma tupla.
Portanto, a placa não consegue criar pela rede os identificadores que ela já
precisa possuir para começar o bootstrap.

Para fechar o M0 de uma unidade sem ampliar o produto durante a janela de
bancada, a coreografia proposta é:

1. `m0-provision-board` cadastra a unidade, gera e guarda os dois segredos;
   a plataforma abre claimability em uma operação assistida separada, sem
   exigir que a placa esteja online;
2. o proprietário conclui o claim;
3. a plataforma entrega por canal protegido a tupla não secreta
   `device_id`/`hardware_binding_id`/`generation`, o segredo bootstrap e,
   somente para este ensaio M0, o bearer HTTPS;
4. o laboratório grava o segredo bootstrap na NVS e monta o perfil local
   ignorado pelo Git com a tupla, bearer, origens e material TLS;
5. a placa inicia, obtém a credencial MQTT pelo endpoint real e continua o
   fluxo de telemetria, `apply_config` e ACK terminal.

Se os passos 1 e 2 não forem possíveis sem a placa online, G1 permanece
bloqueado e será necessário implementar primeiro os clientes de claimability,
claim e credencial HTTPS. Essa é uma frente de produto maior e não deve ser
improvisada durante o ensaio.

**Decisão da plataforma em 2026-10-18:** a exceção assistida acima foi aceita
como procedimento técnico do M0. Não será necessário ampliar agora o firmware
com clientes de claimability ou de emissão HTTPS. Isso ainda não é uma
liberação operacional: a plataforma documentará e ensaiará a exceção, e a
execução real dependerá da autorização de Rodrigo e da confirmação do
ambiente. Até essa liberação, não gravar o segredo operacional nem iniciar G2.

- [x] Cadastro e claim de `hardware_id=08d1f96b6bb0` confirmados por Rodrigo
  em 2026-11-27; os valores definitivos da tupla são um item separado abaixo.
- [x] `device_id`, `hardware_binding_id` e `generation` definitivos conferidos
  em 27/11/2026 com o manifesto Claude v2 e a tupla da atualização vigente.
- [ ] Um segredo de bootstrap operacional exclusivo, 32 bytes aleatórios,
  entregue fora do Git e fora deste documento.
- [ ] Confirmação de que o backend armazenou SHA-256 dos **43 caracteres ASCII
  base64url sem padding**, e não dos 32 bytes binários.
- [x] Origem HTTPS informada por Rodrigo em 2026-11-27:
  `https://easyled-api.easysmart.com.br`, sem o sufixo da rota. O firmware
  acrescenta `/api/v1/device-bootstrap/{hardware_id}/mqtt-credential`.
  A resposta para esta unidade continua sendo um item separado abaixo.
- [ ] Confirmação de que essa rota está implantada e responde para esta unidade.
- [x] `trust_ref=easysmart-edge-webpki-v1` acordado no pacote v2. A resposta
  efetiva da rota será conferida no primeiro bootstrap da placa.
- [x] PEM público associado ao perfil proposto `easysmart-edge-webpki-v1`
  preparado e validado externamente: GTS Root R4, arquivo/hash acima.
  **O resolver atual exige PEM não nulo.** Selecionar o bundle público no WSS
  sem PEM explícito ainda exigiria alteração de código; não é o caminho deste pacote.
- [ ] URI `wss://` e política/tópicos que serão emitidos na credencial MQTT.
- [x] Primeira credencial HTTPS emitida e preservada em arquivo protegido,
  conforme informado por Rodrigo. Reutilizar o bearer existente; não reemitir.
- [ ] Backend implantado com ingestão de `state` e `capability_reported`
  confirmada para a janela de primeiro boot; publicador OFF, sem comandos.
- [ ] Persistência/publicação de `apply_config`, ACKs e reconciliação terminal:
  aceite separado da janela seguinte, não pré-condição para habilitar publicador
  nesta primeira prova (ele deve permanecer OFF).

### Mensagem curta para a equipe de backend

> Cadastro, claim e primeira credencial HTTPS recebidos como concluídos.
> Reutilizaremos os arquivos protegidos de bootstrap/bearer. O firmware pode
> usar `easysmart-edge-webpki-v1`, com o PEM público GTS Root R4 de 765 bytes
> entregue no pacote; a resposta MQTT precisa repetir exatamente esse literal.
> O novo perfil será recompilado com datas TLS ativadas. Para a janela da
> placa, reunir tupla ativa e caminhos dos arquivos pelo canal privado, conferir
> tópicos/política e manter ausência de comando pendente. O payload M0 permanece
> somente slot 0/GPIO16/372 GRB, `reversed=false`, ledmap 31×12 por colunas,
> `inputs=[]`. Não é necessário emitir novamente bootstrap ou bearer HTTPS.

## G2 — montar o perfil provisionado local

Somente depois de G1:

- [ ] Criar `main/network_credentials.hpp` local, que já é ignorado pelo Git.
- [ ] Preencher Wi-Fi da bancada.
- [ ] Preencher `device_id`, `hardware_binding_id`, `generation` e versão do
  firmware.
- [ ] Preencher origem do bootstrap, `trust_ref` e PEM da CA.
- [ ] Preencher token HTTPS de configuração e CA correspondente quando usado.
- [ ] Definir `mqtt_provisioning_enabled=true`.
- [ ] Confirmar que nenhum segredo aparece em `git status`, diff, log de build
  ou saída serial.
- [ ] Compilar o produto e registrar tamanho/heap estático.

**Gate:** perfil completo compila; perfil incompleto falha fechado e não usa
as credenciais MQTT de laboratório.

## G3 — backup e provisionamento físico da identidade

O `easyled` é uma partição NVS compartilhada. O gerador produz uma imagem
completa e exige dump real de 0x20000 bytes integralmente 0xFF. Estado `Empty`
ou ausência de valores reconhecidos pelo parser não prova apagamento.

1. [x] Fazer backup integral dos 4 MB da flash anterior à primeira gravação.
2. [x] Guardar e reconferir o SHA-256 do backup sem publicar seu conteúdo.
3. [x] Inspecionar o dump: a unidade traz uma tabela antiga com `app0` de 3 MB;
   portanto, o futuro intervalo `easyled` em `0x190000` ainda contém bytes da
   aplicação antiga e não pode ser tratado como NVS vazia.
4. [ ] Na futura janela autorizada, conferir a tabela vigente e os intervalos.
   Se o dump de `easyled` não for integralmente FF, preservar e parar: decidir
   um procedimento separado, sem apagar automaticamente em resposta ao guard.
   Executar somente o plano específico preparado em
   [M0-FIRST-BOOT-LAYOUT-TRANSITION.md](M0-FIRST-BOOT-LAYOUT-TRANSITION.md), após
   backup novo e autorização dos intervalos. Esta preparação não autoriza
   apagar/gravar a região.
5. [ ] Gerar a imagem com `tools/provision_bootstrap_identity.py`, usando
   `--secret-file` protegido e `--existing-dump` real elegível, conforme o novo
   plano de transição. Nunca passar o segredo na linha de comando.
6. [ ] Gravar exatamente 128 KiB em `0x190000`.
7. [ ] Ler a partição de volta e comparar o hash da imagem gravada.
8. [ ] Reiniciar com o perfil completo e correlacionar identidade/readback,
   sinais seriais e bootstrap no backend conforme o handoff. O código atual
   não imprime um log de sucesso `Valid`; não inventar essa evidência.
   O segredo nunca deve aparecer.

**Gate:** percurso segredo textual → NVS binária → reboot → autorização
base64url funciona sem expor o segredo.

Evidência local preservada fora do repositório:

| Arquivo | SHA-256 |
|---|---|
| `flash-full-before.bin` | `f5594450ed04d4020e3f7a2edd603453c072243cffd7d54e798bf6d191d88147` |
| `partition-table-before.bin` | `cae3add663467fc75d0457948ecc8496e4ec19745802f3d589f052617d281a89` |
| `bootloader-before.bin` | `a03f141f4a2708053a951df6054ca29dbbc27b0117160915bea9574b9a02f883` |
| `app0-before.bin` | `bfbd54281b7f6add07ce15aa4a106a27b90bc8ba95583a1b90271e1c4e5c1055` |

Diretório local:
`C:\Users\Familia\.codex\artifacts\easyled-m0-lab-20261031-08d1f96b6bb0`.

## G4 — primeiro boot provisionado e bootstrap HTTPS

- [x] Confirmar que bootloader/tabela/app e identidade já passaram pelo
  readback na mesma sessão de download, sem boot intermediário, conforme o
  plano de transição. Não repetir gravações entre esse gate e o primeiro boot.
- [x] Capturar boot antes de o relógio estar confiável: Wi-Fi pode subir, mas
  TLS/MQTT não deve iniciar antes de `2024-01-01` no relógio do sistema.
- [x] Confirmar sincronização NTP.
- [x] Confirmar POST HTTPS para a rota de bootstrap com validação de hostname e
  certificado ativa.
- [x] Confirmar HTTP 200 e validação de `device_id`, binding e geração.
- [x] Confirmar credencial recebida primeiro como `PendingUnused` e persistida
  antes do primeiro uso.
- [x] Confirmar conexão WSS, CONNACK e SUBACK.
- [x] Confirmar promoção durável para `CurrentConfirmed`.
- [x] Reiniciar a placa e provar reconexão com a credencial durável.

**Gate concluído em 30/11/2026** (ver "Evidência de execução — 30/11/2026"
abaixo): nenhuma credencial estática de laboratório foi usada e não houve
fallback silencioso.

## G5 — telemetria observável no backend

- [x] `state` recebido com `device_id`, `hardware_binding_id`, `generation`,
  `boot_counter`, `state_sequence`, versão e configuração ativa.
- [x] `capability_reported` recebido com o mesmo binding/geração e catálogo
  (confirmado pelo backend como "não vazio"; `max_payload_bytes=8192`
  especificamente não foi um campo discriminado na confirmação recebida).
- [ ] PUBACK correlacionado quando disponível no broker/captura; o firmware
  usa o ack internamente, mas não imprime um log próprio de sucesso.
- [x] Persistência/ingestão confirmada separadamente no backend (leitura
  independente de banco/broker/logs, `w2-gate-ingestao.py` rc 0); PUBACK
  sozinho não encerra este gate e não foi o método usado aqui.
- [x] Desconectar/reconectar uma vez e confirmar reenvio consistente.

## G6 — primeiro comando real de configuração

Usar um payload M0 específico da matriz física, com 372 pixels e ledmap por
**colunas**. Os vetores P1 `bench-31x12-config-v1/v2` usam outra orientação e
não devem ser enviados à matriz real como se descrevessem sua fiação.

A [cena de referência da bancada](../validation/fixtures/m0-physical-matrix-31x12.json)
usa apenas Solid (ID 0), slot 0, ordem GRB e brilho global 100/255. Com a
origem do canvas no canto superior esquerdo, espera-se vermelho acima à
esquerda, verde acima à direita, azul abaixo à esquerda e laranja abaixo à
direita, com o restante apagado. Os índices físicos nesses cantos são
respectivamente 11, 371, 0 e 360.

O JSON de bancada tem 2578 bytes, sem newline final. SHA-256:
`c20724464952fab3d52a197c82870685265dda07346dc6f779c5c1395225281f`.
O UUID no arquivo é sintético. Para o ensaio integrado, autorar a mesma
topologia e cena para o dispositivo real na plataforma, criar a versão de
configuração e usar o checksum dos bytes canônicos produzidos pela API.

Em 2026-11-26, a unidade `08d1f96b6bb0` rodou um app de bancada isolado
que usou o verificador SHA-256 e o caminho real do produto de parse,
montagem do ledmap, ativação no frame boundary e saída RMT na GPIO16.
A serial registrou `M0_MATRIX_RENDER_GATE_OK` para os 2578 bytes acima.
O ensaio não abriu rede nem gravou NVS. A inspeção visual dos quatro
cantos e o ciclo de persistência e ACK com o backend continuam no G6.
O firmware EasyLED foi restaurado depois dos ensaios temporários. Os logs locais
`matrix-boot.log` e `tetris-restore-boot.log` estão em
`C:\Users\Familia\.codex\artifacts\easyled-m0-matrix-scene`.

- [ ] Criar/persistir `apply_config` no backend.
- [ ] Publicar automaticamente no tópico desta unidade, QoS 1 e sem retain.
- [ ] Observar `command_received`.
- [ ] Observar `command_accepted`.
- [ ] Baixar os bytes canônicos por HTTPS e conferir SHA-256 antes de parsear.
- [ ] Aplicar uma cena visual inequívoca na matriz 31×12.
- [ ] Persistir e ativar no frame boundary.
- [ ] Observar `command_applied` somente após persistência e ativação.
- [ ] Confirmar a mesma configuração no `state` reconciliado pelo backend.

## G7 — recuperação e comportamento terminal

- [x] Reboot: credencial MQTT e identidade continuam válidas (comprovado em
  30/11/2026 via L6; não há `apply_config` ainda, então "configuração" em
  si não foi exercida por este reboot).
- [ ] Duplicata do mesmo `command_id`: republica o resultado terminal sem
  baixar, gravar ou reaplicar.
- [ ] Checksum incorreto: `command_rejected`, cena anterior preservada.
- [ ] Falha simulada de download: cena anterior preservada.
- [ ] Perda de conexão antes do PUBACK: reenvio sem criar novo resultado ou
  novo `state_sequence` para o mesmo relatório pendente.
- [ ] Dez minutos ocioso através do caminho WSS/Cloudflare, com keepalive e
  reconexão registrados.
- [ ] Registrar heap livre antes do TLS, após HTTPS, após WSS e durante apply.
- [ ] Verificar visualmente ausência de flicker durante persistência em flash.

## G8 — critério de encerramento

O M0 está fechado quando existe um pacote único contendo:

- [ ] SHAs exatos do firmware e da plataforma implantada.
- [ ] Identidade da unidade e perfil físico, sem segredos.
- [ ] Logs redigidos do boot, bootstrap, WSS e reboot.
- [ ] Evidência backend de `state`, capacidade e ciclo completo do comando.
- [ ] Evidência visual do payload aplicado e recuperado após reboot.
- [ ] Resultado dos casos de duplicata, checksum inválido e reconexão.
- [ ] Medidas de heap, tempo e estabilidade do ensaio.
- [ ] Lista explícita do que continua fora do M0: rebind/revogação completa,
  OTA de produto, segurança irreversível de fabricação e experiência final do
  cliente.

## Regra operacional

Executar um gate por vez. Se um gate falhar, preservar a configuração ativa,
registrar a evidência e corrigir a causa antes de avançar. Não compensar uma
falha do backend com fixture embarcada nem trocar silenciosamente para o modo
laboratório.

## Evidência de execução — 29/11/2026, primeiro boot P1

- Operação transferida ao Codex Firmware, operador único da COM6; reset automático
  CP2102 autorizado por Rodrigo. MAC `08d1f96b6bb0`, ESP32 rev3.1, flash4MiB.
- API liberada pelo Backendv4 (`API-PRONTA.md`):
  recibo de **19:54:41Z**, emissãoON/consumidorON/publicadorOFF, zero comandos.
  Imagem backend `b3b346dd4c4d3a4f5bc2040d46f57c31460c0ef35bcb410ee44ec43bb1d3197a`.
- Dois backups novos idênticos na sessão final: SHA256
  `14c78507cba23fae4b7e2ea1835c6d5ac9d6e93dbe57fa8388fe95fd06cc8e28`.
  Tabela real WLED: app0/app1 de0x180000, app1 em0x190000. Backups anteriores
  preservados; checkpoints renovados após reset/desconexão informados.
- Transição autorizada executada somente nos intervalos revisados: bootloader,
  tabela,0xe000+0x2000, aplicação e0x190000+0x20000. GeradorR2 recebeu leitura
  **física** de128KiB integralmenteFF. Sem override, erase total ou eFuses.
- Readback integral anterior ao primeiro boot aprovado: bootloader/PT/app/identidade
  idênticos e preservação byte a byte fora dos setores autorizados. SHA256
  da imagem integral staged `9ed7a860580ae784e48d88614627ec7192548a2633c0d5e06e355ef03d3e8b8e`.
  Uma única conexão serial do checkpoint ao readback; sem boot intermediário.
- Primeiro boot iniciado **20:14:06Z**. Serial: versão
  `0.1.0-m0.8187c33.1129.p1`, estado pixel vazio e modo provisioned(HTTPS),
  seguido de **stack overflow na tarefa main**, antes de Wi-Fi/MQTT.
  Ciclo interrompido por retorno ao carregador; nenhuma NVS regenerada na recuperação.
- Causa medida no ELF exato: frame de `MqttCredentialStore::load()`8144B,
  maior que a tarefa configurada6144B; app_main480B/init32B adicionais.
  P2 em árvore isolada prepara stack24576B e medições de margem/heap; aguarda
  build/readback/boot e correlação real. O contrato TLS/NVS/perfil é preservado.
- Backendv4 confirmou após a falha: zero credenciais MQTT persistidas, sem sessão,
  state ou capacidade correlacionados. G4/G5 não atingidos; não há baseline de reboot.
  G6/apply_config fora desta janela; G7/G8 permanecem pendentes.

Evidências públicas no i5:
`/home/rodrigo/.codex/artifacts/easyled-controle-operacional-20261129/`:
`FIRSTBOOT-READBACK-OK-2911.md`, `FIRSTBOOT-FALHA-STACK-2911.md`,
`FIRSTBOOT-CORRELACAO-BACKEND-2911.md` e `FIRSTBOOT-P2-EM-PREPARACAO.md`.
Backups, NVS, binários específicos e captura bruta permanecem privados em
Windows AppData/Local/EasyLED/FIRSTBOOT-AUTO2-20261129; não distribuir.

## Evidência de execução — 30/11/2026, retomada P2, correção e G4/G5 concluídos

- Operação transferida ao Claude, operador único da COM6, conforme
  `docs/HANDOFF-CLAUDE-FIRSTBOOT-P2-20261129.md`. Codex encerrou sua operação
  física após o `FatalError` da tentativa P2 registrada na seção anterior.
- Readback integral confirmou que a tentativa de Codex não transferiu nenhum
  byte de aplicação (bootloader/tabela/app idênticos ao checkpoint anterior).
  A partição `easyled` mostrou só realocação/compactação normal entre
  capturas da NVS (mesma contagem de entradas escritas em todas as fotos,
  CRC32 válido em 100% das páginas, zero entradas inválidas) — sem indício de
  perda ou corrupção de identidade.
- Correção de pilha confirmada em hardware real: `main_stack_free_min_bytes`
  entre 15 e 20 KiB (de 24576 alocados) em toda execução desta janela; sem
  stack overflow, sem reset inesperado.
- **Dois defeitos reais identificados e corrigidos, nenhum deles relacionado à
  pilha:**
  1. `esp_http_client_set_post_field(client, nullptr, 0)` no POST vazio do
     bootstrap: no IDF 6.0.2 essa chamada tenta remover um `Content-Type` que
     nunca foi definido, retorna `ESP_ERR_NOT_FOUND`, e o código só chamava
     `esp_http_client_perform()` quando a chamada anterior retornava
     `ESP_OK` — a requisição HTTPS nunca era de fato emitida (zero I/O de
     rede). Corrigido removendo essa chamada (não necessária para corpo
     vazio) e logando o erro de transporte.
  2. Depois de corrigido (1), o `perform()` passou a rodar de verdade e
     falhava com `MBEDTLS_ERR_X509_FATAL_ERROR`
     (`esp-x509-crt-bundle: No matching trusted root certificate found`): o
     bundle de certificados genérico do ESP-IDF não cobre a cadeia real da
     API (Google Trust Services, atrás do Cloudflare). Corrigido fixando o
     bootstrap HTTPS na mesma CA já aprovada para o `trust_ref` do MQTT
     (`easysmart-edge-webpki-v1`, GTS Root R4) em vez do bundle genérico —
     mesma infraestrutura/borda, mesma raiz. Nenhuma das duas correções toca
     identidade, NVS ou Wi-Fi.
- Build final: versão `0.1.0-m0.8187c33.1130.p4`, app 1.135.856 bytes,
  SHA-256 `76881d8e00f0949eb4f8d0e375bdebd792b5ee5156fb3297566ef6fdbf4307e0`.
  Gravação só em `0x10000`–`0x125fff` (app); nada fora disso.
- Primeiro boot real completo (primeira vez nesta unidade): Wi-Fi conectado →
  `trusted_time` → bootstrap HTTPS 200 (03:27:23 BRT) → credencial MQTT obtida
  → sessão WSS conectada e inscrita no próprio `cmd` (03:27:27) → `state`/
  `capability_reported` recebidos (03:27:29). Margens de pilha e heap
  saudáveis, sem erro.
- **Confirmação independente do backend (L0–L5, PASS, `w2-gate-ingestao.py`
  rc 0):** uma única credencial MQTT ativa ligada ao vínculo correto, nenhuma
  pendente; cliente com client ID/username iguais ao UUID do device,
  assinando exatamente seu `cmd`; `state`/capacidades não vazios recebidos
  para o vínculo ativo, firmware `0.1.0-m0.8187c33.1130.p4` em ambos;
  `boot_counter=19996`, `state_sequence=1`; zero comandos/outbox/config;
  publicador OFF (`PUBLIC_API_BASE_URL` vazio). Houve um HTTP 401 isolado às
  02:49:26, antes da correção e fora da janela de sucesso; não determina
  autor nem causa específica.
- **Reboot único coordenado (~03:35 BRT)**, reset normal na mesma aplicação
  já gravada, sem gravação/erase/eFuse. Serial local: reconectou direto para
  `command subscription ready`/`mqtt_subscribed` sem nenhuma chamada de
  bootstrap (nenhum POST) — reutilizou a credencial já armazenada.
- **Confirmação independente do backend para L6 (PASS):** mesma credencial
  ativa (sem nova emissão); nova sessão MQTT (`connected_at` avançou,
  ~03:35:24 BRT), inscrita exclusivamente no próprio `cmd`; `boot_counter`
  19996→19997; `state`/capacidades recebidos de novo (03:35:25), firmware
  `0.1.0-m0.8187c33.1130.p4`; zero comandos/outbox/config; publicador OFF.
- G4 e G5 estão concluídos por esta evidência (ver tabela acima e checklists
  dos próprios gates). G6 (`apply_config`) e o restante de G7 (duplicata,
  checksum inválido, falha de download, desconexão antes do PUBACK, 10 min
  ocioso, flicker visual) continuam pendentes; G8 permanece pendente de seu
  próprio aceite. Publicador permanece OFF; nenhum comando foi enviado nesta
  janela.

Evidências públicas no i5, mesmo diretório:
`RECIBO-FIRSTBOOT-P2-SUCESSO-20261130.md`, `REBOOT-COORDENADO-L6-20261130.md`,
`CONFIRMACAO-BACKEND-FIRSTBOOT-P2-20261130.md` e
`CONFIRMACAO-BACKEND-L6-20261130.md`. Backups, NVS e captura bruta permanecem
privados em Windows AppData/Local/EasyLED/FIRSTBOOT-CLAUDE-TAKEOVER-20261129;
não distribuir.

## RTC1 e estado preservado — 05/12/2026

Consolidação documental de evidências já aceitas; não foi uma nova janela
física. Os gates G1–G3 foram utilizados no primeiro boot provisionado de
30/11 (G4/G5), cujos recibos e a evidência L0–L6 permanecem no i5 no pacote
`easyled-controle-operacional-20261129`. Não repetir cadastro, claim ou
emissão de credenciais como consequência desta atualização.

G6: a configuração 10/Plasma foi confirmada pelo backend com
`command_applied` do comando `a11c903a-bd6b-47a3-9f1f-314519fc40dc`, versão
reportada 10, e aceite visual de Rodrigo, conforme a coordenação registrada.
A restauração da cena e o transporte SPI/DMA foram tratados nas rodadas
seguintes; a última imagem operacional registrada é spidma2, SHA-256
`ed16e9b592187ddc9f8bed6659018dafd46d6e4ba042b31dc909bbe311797747`.
A gravação só da app e os dois boots dessa imagem são evidência informada
pelo executor Claude; o binário e o config TLS foram conferidos em software
por Codex. Não houve nova consulta à placa ou ao ambiente implantado em 05/12.

RTC1: código reconciliado em `7e7123e`, sobre `7ada4de`, na
[PR #11](https://github.com/rodrigo-s-lange/easyled-firmware/pull/11).
Os logs da árvore integrada contêm 228/0 checks runtime e 468/0 legado,
conferidos sem repetir a bateria nesta atualização documental. Parecer
favorável às duas correções revisadas; a PR continua draft e não foi
mergeada nem gravada na M0. A capability runtime v2 ainda não é capacidade
operacional da imagem atualmente instalada.

A pendência de comando em trânsito durante reconfiguração no mesmo boot
está em [RUNTIME-CONTROL-OPEN-QUESTIONS.md](RUNTIME-CONTROL-OPEN-QUESTIONS.md).
Manter topologia fixa na preparação da primeira prova set_runtime; publicar
somente na janela coordenada com backend/Rodrigo. **G7 e G8 permanecem
pendentes dos seus próprios aceites; M0 não foi declarado concluído.**

## Preparação da primeira prova set_runtime — 05/12/2026 (pós-merge #9/#10)

Trabalho de bancada ainda não realizado nesta atualização; preparação
independente da placa. [PR #9](https://github.com/rodrigo-s-lange/easyled-firmware/pull/9)
e [PR #10](https://github.com/rodrigo-s-lange/easyled-firmware/pull/10)
foram mergeadas em `main` nesta ordem (`81f9b8a`, `059e57e`); a
[PR #11](https://github.com/rodrigo-s-lange/easyled-firmware/pull/11) teve a
base atualizada para `main` e permanece **draft**, sem merge. Detalhe da
imagem preparada a partir dessa árvore integrada (config, hash, tamanho,
mapa, QEMU): [M0-OPERATIONAL-IMAGE-20261205.md](M0-OPERATIONAL-IMAGE-20261205.md).

### Roteiro concreto para a janela física coordenada (ainda não autorizada)

Nenhum destes passos foi executado. Fica registrado para quando Rodrigo e o
backend abrirem a janela.

1. **Exclusividade da COM6.** Confirmar que nenhum monitor serial/terminal
   detém a porta antes de qualquer comando; um único operador por sessão,
   como nas janelas anteriores. Reconfirmar MAC `08:d1:f9:6b:6b:b0`
   (`hardware_id=08d1f96b6bb0`) por leitura direta antes de gravar.
2. **Backup recuperável antes de qualquer escrita.** Backup integral dos 4
   MiB da flash, hash conferido, igual ao padrão já usado em 03/12 e nas
   janelas anteriores. Sem backup novo e íntegro, não prosseguir.
3. **Gravação só da partição `factory` (app), em `0x10000`.** Não tocar
   `nvs` (`0x9000`), `phy_init` (`0xf000`), `easyled` (`0x190000`,
   configuração 10/Plasma durável) nem `coredump`. Readback da partição app
   e comparação de hash **antes do primeiro boot** com a imagem nova.
4. **Capability v2 e runtime inicial aceitos pelo backend.** No primeiro
   boot com a imagem nova, confirmar que `capability_reported` é ingerido
   com a capacidade `set_runtime`/runtime v2 e que o primeiro `state.runtime`
   reportado (cores do baseline, `color_count` 1..3, revisão inicial) é
   aceito sem `state_invalid` nem `runtime_revision_ahead`.
5. **Um ajuste de brilho e um liga/desliga, com a configuração 10 fixa.**
   Não trocar preset nem disparar `apply_config` nesta prova. Cada ajuste é
   um `set_runtime` isolado, sem reconfiguração intercalada.
6. **Correlação ponta a ponta de cada comando.** Para cada `set_runtime`
   publicado pelo backend: mesmo `command_id` no comando e no ACK; mesma
   `runtime_revision` no ACK e no `state` reportado em seguida; efeito visual
   correspondente na matriz 31×12 observado e registrado.
7. **Reboot.** Confirmar que a configuração durável 10/Plasma volta exatamente
   como estava (partição `easyled` intacta), que `runtime.revision` reportado
   pós-boot é `0` (semântica de `SeedReason::Boot`, não a revisão do backend
   antes do reboot) e que um novo `set_runtime` válido (brilho ou on/off) é
   aceito normalmente depois do boot.
8. **Recuperação para `spidma2` em caso de falha crítica.** Se qualquer
   passo acima falhar de forma não recuperável, restaurar a imagem anterior
   `0.1.0-m0.7ada4de.1203.spidma2` (hash a reconfirmar por leitura direta do
   backup, não copiado de registro) pela mesma via de backup/readback já
   usada em 03/12, preservando identidade e configuração durável.

### Responsabilidades e limites explícitos

- A equipe de backend publica os comandos reais e confirma a ingestão; o
  firmware/laboratório não emite `set_runtime` por conta própria, não
  inventa `command_id`, não liga o publicador e não altera serviços do
  backend.
- **Não intercalar `apply_config`/presets com `set_runtime` nesta primeira
  prova.** A lacuna de comando em trânsito durante reconfiguração no mesmo
  boot ([RUNTIME-CONTROL-OPEN-QUESTIONS.md](RUNTIME-CONTROL-OPEN-QUESTIONS.md))
  continua sem solução local; manter topologia/configuração fixas evita
  expor essa lacuna nesta prova, não a resolve.
- Esta seção não autoriza COM6, gravação, reboot físico ou publicação de
  comando. G6 (configuração 10/Plasma) já tem aceite anterior registrado;
  esta prova é sobre `set_runtime`, não sobre repetir G6. G7 e G8 continuam
  pendentes dos seus próprios aceites; M0 não está concluído.

## Dependências consolidadas e candidato canônico — 05/12/2026

esp-pixels #1 e compositor #2 foram integradas nas respectivas branches
main, preservando história. Pins do firmware atualizados em `2ce2c63`:
esp_pixels `eb58447`, compositor `ddd3d09`. Os dois CIs pós-merge passaram.
Detalhes: [DEPENDENCY-CONSOLIDATION-20261205.md](DEPENDENCY-CONSOLIDATION-20261205.md).

Candidato privado vigente: `0.1.1-m0-rtc1.2ce2c63`, 1159600 bytes, SHA-256
`8e2184a0139d09cf805eeaf298ff5b76e0a3c757d617bcf3b155cc71d75406a1`.
SPI/DMA e datas TLS estão habilitados no config gerado; perfil e descritor
reportam a mesma versão. Slot factory 0x10000/0x180000; imagem não gravada.
O [relatório](M0-OPERATIONAL-IMAGE-20261205.md) também corrige a comparação
indevida do ensaio de rede com a spidma2: são dois binários diferentes,
ambos com SHA-256 de 64 caracteres; a spidma2 tem seleção SPI habilitada.
Isso não substitui identificação e backup atuais da placa na janela.

A PR #11 permanece draft até a prova física completa de runtime v2. Na
pré-conferência de leitura do backend, a tabela de runtime existe e o
publicador continua desativado (PUBLIC_API_BASE_URL não configurado).
Nenhum serviço foi alterado. A equipe de backend habilita a emissão somente
na janela autorizada, após confirmar ausência de comandos pendentes.
Firmware opera a placa com identidade/backup/readback; backend publica e
confirma ingestão; Rodrigo confirma o efeito visível. Não intercalar
apply_config/presets. G7/G8 mantêm os respectivos aceites.
