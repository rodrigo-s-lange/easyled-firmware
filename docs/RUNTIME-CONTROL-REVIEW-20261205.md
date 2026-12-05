# RTC1 — parecer e estado da integração — 05/12/2026

**Parecer favorável às correções revisadas e à reconciliação de código.** A
[PR #11](https://github.com/rodrigo-s-lange/easyled-firmware/pull/11) permanece
em draft, sem merge ou liberação física nesta rodada. A lacuna contratual
abaixo permanece aberta; não foi declarada resolvida.

## Revisão delimitada

- Código integrado revisado: `7e7123ea15ce30c5bf1ca11d474f0ef428a03b4a`.
- `b2ecc09`, os commits de ajustes e a história operacional foram preservados;
  o merge contém `7ada4de2c9b0554c2098b5c0fd677852e3d5045d` como ancestral.
- `de9dbc8`: cores do baseline sempre reportadas, com `color_override`
  separado da origem de cores; ajuste apenas de brilho preserva PALETTE.
  ConfigChanged preserva a revisão emitida pelo backend, sem incremento
  local nem reset. `9980ce9` acrescenta os checks correspondentes.
- Pins confirmados no Git: esp_pixels
  `b561d313b8a15ef331af07f47c107d5c9f10c89a`; compositor
  `e9b4b16ff9111adac3ed42740674067d875bfb9b`.
- Seleção SPI/DMA por perfil, stack principal 24576, defaults de datas TLS e
  gate de compilação HAVE_TIME_DATE preservados. RMT continua default para
  builds que não optarem pelo perfil SPI.
- `git diff --check` sem erros. Mudanças locais preexistentes nos checkouts
  de submódulos não fazem parte deste registro.

## Evidência e seus limites

Logs existentes da árvore `easyled-firmware-rtc1-integration`, conferidos por
Codex nesta rodada:

```text
RUNTIME_CONTROL_VALIDATION checks=228 failures=0 RESULT=ALL_PASS
NETWORK_CONTRACT_VALIDATION checks=468 failures=0 RESULT=ALL_PASS
```

O executor Claude registrou build do produto e do harness sobre a árvore
integrada. Não foram repetidos ensaios intactos apenas para esta atualização
documental. O build de produto conferido é de desenvolvimento: uma imagem
operacional para M0 ainda exige perfil privado, seleção SPI efetiva e
conferência de versão/hash/mapa antes da sua janela de gravação.

Orçamento medido no harness: runtime de 32 segmentos 4309/5184 bytes;
documento state 4651/5696 bytes. Os buffers grandes são estáticos; esses
resultados não são medição de heap/stack sob TLS na placa física.

Os 228/468 checks são evidência de software em QEMU. Não comprovam publicação
real de set_runtime, adoção visível, ingestão pelo backend ou persistência
de presets/playlists. Não é necessário executar um squash separado quando
a árvore final não muda; conflitos resolvidos ou mudanças novas exigem
validação proporcional.

## Estado físico preservado

Última imagem operacional registrada da M0 `08d1f96b6bb0`:
`0.1.0-m0.7ada4de.1203.spidma2`, SHA-256
`ed16e9b592187ddc9f8bed6659018dafd46d6e4ba042b31dc909bbe311797747`.
O aceite informado pelo executor registra SPI/DMA, configuração 10/Plasma,
MQTT autenticado e executor normal em dois boots. O binário e HAVE_TIME_DATE
foram conferidos na revisão anterior. A M0 ainda não recebeu esta slice.

Não houve acesso à COM6, novo dump, reset, flash, NVS, emissão de credenciais,
publicação de comando ou alteração de serviço nesta revisão. Backups,
binários operacionais, perfis e segredos continuam fora do Git e do Vault.
G7 e G8 continuam dependentes dos seus próprios aceites.

## Pendência de contrato e próxima prova

Ver [pergunta aberta](RUNTIME-CONTROL-OPEN-QUESTIONS.md). Um comando em
trânsito pode sobreviver à reconfiguração no mesmo boot, pois boot/vínculo
não mudam e a revisão não pode ser inventada pelo firmware. O TTL do
backend limita o ciclo de envio/retry; não cancela um PUBLISH já entregue
ao transporte nem impõe expiração no receptor.

Solicitação curta para Rodrigo encaminhar ao backend:

> Como o contrato deve barrar um set_runtime emitido antes de apply_config
> ou preset, mas entregue depois da reconfiguração no mesmo boot? Existe
> mecanismo já definido ou precisamos formalizar a barreira? O firmware
> preserva a revisão emitida pelo servidor; não criou campo novo.

A próxima prova coordenada pode ser preparada com configuração 10 fixa,
sem intercalar reconfiguração/preset e set_runtime: confirmar capability v2
e runtime inicial, publicar um comando real pelo backend e correlacionar
command_id, runtime_revision, ACK, state efetivo e LEDs. Incluir reboot e
recusa de comando de boot anterior no roteiro autorizado. A pendência
residual precisa de decisão explícita antes de qualificar concorrência
com reconfiguração; esta nota não autoriza a janela física nem o envio.

Evidências anteriores preservadas no i5:
`/home/rodrigo/.codex/artifacts/easyled-runtime-control-review-20261204/`.
Esta revisão documental é registrada na PR #11; não redefine o contrato
de produto de presets, playlists, OTA ou o perfil 31×12/GPIO16/372 GRB.
