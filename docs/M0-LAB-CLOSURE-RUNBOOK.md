# M0 — roteiro de fechamento em bancada

Data de preparação: 2026-10-18; unidade substituída em 2026-10-31
Firmware funcional de referência: `easyled-firmware/main` contém `380d210`
Unidade M0 atual: `hardware_id=08d1f96b6bb0`, porta local `COM6`

Este arquivo é o checklist operacional para fechar o M0 com uma unidade real.
Ele não contém e nunca deve receber senhas, tokens, segredos ou certificados
privados. Marque um gate somente quando sua evidência estiver registrada.

```mermaid
flowchart LR
    G0["✅ G0<br/>Bancada validada"] --> G1["⏳ G1<br/>Pacote do backend"]
    G1 --> G2["G2<br/>Perfil local"]
    G2 --> G3["G3<br/>Identidade na NVS"]
    G3 --> G4["G4<br/>Boot provisionado"]
    G4 --> G5["G5<br/>MQTT + telemetria"]
    G5 --> G6["G6<br/>Comando real"]
    G6 --> G7["G7<br/>Falhas e reboot"]
    G7 --> G8["G8<br/>M0 encerrado"]
```

## Estado resumido

| Gate | Estado | Responsável principal | Resultado exigido |
|---|---|---|---|
| G0 — bancada | ✅ concluído | Firmware/lab | Unidade, boot seguro e matriz GPIO16/372 GRB validados |
| G1 — pacote do backend | ⏳ aguardando liberação | Plataforma | Confirmar cadastro/claim da unidade, TLS e fluxo operacional de comandos |
| G2 — perfil local | ⬜ pendente | Firmware/lab | Build provisionado sem segredo no Git |
| G3 — identidade NVS | ⬜ pendente | Firmware/lab | Segredo real persistido e recuperado após reboot |
| G4 — bootstrap | ⬜ pendente | Conjunto | HTTPS 200, credencial MQTT durável, WSS conectado |
| G5 — telemetria | ⬜ pendente | Conjunto | `state` e `capability_reported` ingeridos e correlacionados |
| G6 — comando real | ⬜ pendente | Conjunto | `apply_config` chega e termina em `command_applied` |
| G7 — recuperação | ⬜ pendente | Conjunto | Reboot, duplicata e falha preservam o estado correto |
| G8 — aceite | ⬜ pendente | Rodrigo | Pacote de evidências revisado e M0 declarado concluído |

## G0 — nova unidade de bancada ✅

- [x] Repositório correto: `easyled-firmware`.
- [x] `main` e `origin/main` alinhados; implementação funcional inclui `380d210`.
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

**Status reportado pela equipe de plataforma em 2026-11-26.** A versão
`b36c88ffad1f` está implantada e a API foi reportada saudável. O procedimento
assistido passou em laboratório com a API real. Emissão de credenciais MQTT,
backend MQTT e publicador continuam desativados, e as rotas públicas EasyLED
estavam indisponíveis nas verificações. A preparação de rede/TLS segue em
revisão. O cadastro da unidade `08d1f96b6bb0` ainda precisa ser conferido no
banco. A equipe pode combinar o canal privado agora e entregará as credenciais
depois de confirmar cadastro, claim, tupla ativa e ambiente operacional.
A janela do primeiro `apply_config` segue pendente dessas confirmações.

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

1. `m0-provision-board` cadastra a unidade, gera e guarda os dois segredos e
   deixa a unidade claimable sem exigir que a placa esteja online;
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

- [ ] Confirmação de que `hardware_id=08d1f96b6bb0` foi cadastrado na linha de
  fabricação/binding correto.
- [ ] `device_id`, `hardware_binding_id` e `generation` definitivos para esta
  unidade.
- [ ] Um segredo de bootstrap operacional exclusivo, 32 bytes aleatórios,
  entregue fora do Git e fora deste documento.
- [ ] Confirmação de que o backend armazenou SHA-256 dos **43 caracteres ASCII
  base64url sem padding**, e não dos 32 bytes binários.
- [ ] Origem HTTPS implantada para o bootstrap, sem o sufixo da rota. O firmware
  acrescenta `/api/v1/device-bootstrap/{hardware_id}/mqtt-credential`.
- [ ] Confirmação de que essa rota está implantada e responde para esta unidade.
- [ ] `trust_ref` definitivo devolvido pela rota.
- [ ] PEM da CA associado ao `trust_ref`. **O resolver atual do firmware exige
  PEM não nulo inclusive quando o certificado do WSS tem raiz pública.** Se a
  plataforma quiser selecionar diretamente o bundle público do ESP-IDF, será
  necessária uma pequena mudança de contrato/firmware antes do ensaio.
- [ ] URI `wss://` e política/tópicos que serão emitidos na credencial MQTT.
- [ ] Credencial HTTPS do dispositivo para baixar configurações, entregue fora
  do Git, ou uma decisão explícita de que o primeiro M0 não exercerá download
  remoto de `apply_config`.
- [ ] Backend implantado com ingestão de `state`, `capability_reported` e ACKs,
  além de persistência/publicação de `apply_config` e reconciliação terminal.

### Mensagem curta para a equipe de backend

> A unidade física do M0 mudou. A anterior `hardware_id=142b2fdcfa5c` foi
> retirada por dano e a nova unidade é `hardware_id=08d1f96b6bb0`, ESP32
> revisão 3.1 com flash de 4 MB. Não reutilizem cadastro, segredo, claim ou
> binding da unidade anterior. Mantemos o procedimento assistido já aceito:
> executem e ensaiem `m0-provision-board` para a nova identidade e, quando o
> ambiente estiver operacionalmente liberado, entreguem por canal protegido o
> pacote correspondente à nova unidade. Continuamos aguardando a tupla
> `device_id`/`hardware_binding_id`/`generation`, origem implantada, URI WSS,
> `trust_ref`, PEM e SHA-256, bearer HTTPS temporário do M0 e confirmação dos
> pipelines reais. Nenhum segredo deve ser enviado por chat ou registrado no
> repositório.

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

O `easyled` é uma partição NVS compartilhada. O gerador de identidade produz
uma imagem completa dessa partição e só aceita uma partição totalmente vazia.

1. [x] Fazer backup integral dos 4 MB da flash anterior à primeira gravação.
2. [x] Guardar e reconferir o SHA-256 do backup sem publicar seu conteúdo.
3. [x] Inspecionar o dump: a unidade traz uma tabela antiga com `app0` de 3 MB;
   portanto, o futuro intervalo `easyled` em `0x190000` ainda contém bytes da
   aplicação antiga e não pode ser tratado como NVS vazia.
4. [ ] Na janela autorizada, gravar bootloader/tabela/app EasyLED e preparar
   somente os 128 KiB de `easyled` em `0x190000`. Não usar `erase-flash`.
5. [ ] Gerar a imagem com
   `tools/provision_bootstrap_identity.py`, usando entrada oculta ou variável
   temporária. Nunca passar o segredo na linha de comando.
6. [ ] Gravar exatamente 128 KiB em `0x190000`.
7. [ ] Ler a partição de volta e comparar o hash da imagem gravada.
8. [ ] Reiniciar e confirmar por serial apenas `hardware_id` e estado `Valid`;
   o segredo nunca deve aparecer.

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

- [ ] Gravar bootloader/tabela/app sem apagar a partição `easyled`.
- [ ] Capturar boot antes de o relógio estar confiável: Wi-Fi pode subir, mas
  TLS/MQTT não deve iniciar antes de `2024-01-01` no relógio do sistema.
- [ ] Confirmar sincronização NTP.
- [ ] Confirmar POST HTTPS para a rota de bootstrap com validação de hostname e
  certificado ativa.
- [ ] Confirmar HTTP 200 e validação de `device_id`, binding e geração.
- [ ] Confirmar credencial recebida primeiro como `PendingUnused` e persistida
  antes do primeiro uso.
- [ ] Confirmar conexão WSS, CONNACK e SUBACK.
- [ ] Confirmar promoção durável para `CurrentConfirmed`.
- [ ] Reiniciar a placa e provar reconexão com a credencial durável.

**Gate:** nenhuma credencial estática de laboratório foi usada e não houve
fallback silencioso.

## G5 — telemetria observável no backend

- [ ] `state` recebido com `device_id`, `hardware_binding_id`, `generation`,
  `boot_counter`, `state_sequence`, versão e configuração ativa.
- [ ] `capability_reported` recebido com o mesmo binding/geração, catálogo e
  `max_payload_bytes=8192`.
- [ ] PUBACK observado no firmware.
- [ ] Persistência/ingestão confirmada separadamente no backend; PUBACK sozinho
  não encerra este gate.
- [ ] Desconectar/reconectar uma vez e confirmar reenvio consistente.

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

- [ ] Reboot: configuração, credencial MQTT e identidade continuam válidas.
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
