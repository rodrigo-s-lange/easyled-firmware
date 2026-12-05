# Plano de integração — set_runtime (slice 1) sobre o firmware operacional (2026-12-04)

## Por que este documento existe

Este documento é **apenas planejamento**. Não houve merge, push, flash, COM6 ou troca da
imagem M0 nesta rodada. `feat/runtime-control-firmware-slice1` (HEAD `b2ecc09`, pai `8187c33`)
permanece intocado como histórico — nenhum commit existente foi reescrito ou teve sua origem
ocultada. O gate de integração descrito aqui é uma condição para abrir a árvore de destino,
não uma afirmação de que um merge comum reverteria as correções já feitas.

## Base e destino

| | Base atual de `feat/runtime-control-firmware-slice1` | Destino real de integração |
|---|---|---|
| Commit | `8187c33` | `7ada4de` (`feature/m0-spi-dma-transport`, imagem `spidma2` — a que roda no M0 agora) |
| Backend de pixels | RMT (`EspPixelRuntimeBackend`) incondicional | SPI+DMA (`SpiPixelRuntimeBackend`/`SpiDmaSink`) via Kconfig, com RMT como fallback |
| `esp_pixels` pinado | `5d7db6b` | `b561d31` |
| `esp_pixels_composer` pinado | `6860006` | `e9b4b16` |
| `CONFIG_ESP_MAIN_TASK_STACK_SIZE` | `6144` (ausente de ajuste explícito) | `24576` |
| `CONFIG_MBEDTLS_HAVE_TIME_DATE` | ausente | `y` (verificação de expiração de certificado TLS, P1) |
| Pins GPIO | pré-correção | revisados (fix bootstrap + pins) |

`8187c33` é também o merge-base com `7ada4de` — ou seja, tudo que `feature/m0-spi-dma-transport`
acrescentou desde então (SPI/DMA, TLS, bootstrap, pins, stack) está **ausente** da slice 1 hoje.
Buildar ou flashar a slice 1 como está substituiria a imagem operacional por uma mais antiga e
sem essas correções — por isso nenhuma bancada/flash foi feita nesta rodada.

## O que a integração precisa resolver (não apenas copiar)

1. **`main.cpp`**: `7ada4de`'s `main.cpp` já tem o `#if`/`#else` `ActivePixelRuntimeBackend`
   (SPI+DMA vs RMT) que a slice 1 nunca viu. A integração deve **portar os acréscimos de
   runtime-control** (capability manifest com `runtime_control_version`/`palette_ids`,
   `runtime_state`/`runtime_executor`, o reseed em `terminalApplied()`, o `runtime_fragment`
   estático) **para dentro** do `main.cpp` de `7ada4de`, nunca o inverso (copiar o `main.cpp`
   antigo da slice 1 por cima do novo apagaria SPI/DMA, TLS e bootstrap).
2. **Pins de dependência**: bumpar `esp_pixels`/`esp_pixels_composer` na árvore de destino para
   os mesmos commits que `7ada4de` já usa (não os da slice 1) antes de portar qualquer código —
   `pixels_runtime_control`/`pixels_firmware_contract` devem compilar contra os pins novos.
3. **sdkconfig.defaults**: adotar `CONFIG_ESP_MAIN_TASK_STACK_SIZE=24576` e
   `CONFIG_MBEDTLS_HAVE_TIME_DATE=y` do destino — **não** os defaults da slice 1. O
   orçamento de bytes desta rodada (`kTelemetryBufferBytes` ≈ 5.7 KiB, `kRuntimeObjectWorstCaseBytes`
   ≈ 5.2 KiB, ambos `static`/`.bss`, nunca na stack) foi dimensionado e comprovado sob QEMU
   assumindo exatamente esse destino; o próprio `validation/` (ver seção seguinte) mostrou que o
   mesmo buffer sem parametrização já não cabia no DRAM de um alvo QEMU mais apertado — reforça
   que o destino real precisa do orçamento de RAM maior, não o da slice 1.
4. **`MqttTelemetrySink`**: já convertido para `template <size_t BufferBytes = kMaxCapabilityBytes>`
   nesta rodada (ver `components/pixels_control_runtime/include/pixels_control_runtime.hpp`) —
   a árvore de destino deve instanciar `MqttTelemetrySink<pixels_control::kTelemetryBufferBytes>`
   no `main.cpp` que oferece `set_runtime`, exatamente como a slice 1 já faz; qualquer outro
   consumidor sem runtime-control usa o default `<>`.

## Proposta de execução (quando autorizada)

1. Criar uma árvore isolada (worktree) a partir de `7ada4de` (não de `8187c33`).
2. Cherry-pick ou reaplicar manualmente os componentes novos da slice 1
   (`pixels_runtime_control`, os acréscimos em `pixels_firmware_contract`) sobre essa árvore,
   resolvendo os pins de dependência primeiro.
3. Reconciliar `main.cpp` dos dois lados campo a campo (capability manifest, loop de comando,
   publish de state) — nunca um `git checkout` de um lado inteiro sobre o outro.
4. Rodar o harness de `validation_runtime_control` e o `validation/` legado **dentro dessa
   árvore nova**, sob QEMU, antes de qualquer PR marcado como ready.
5. Só então: PR, revisão da Codex sobre o diff real da árvore integrada, e — com aceite do
   Rodrigo — bancada física real (M0/COM6).

Nenhum destes cinco passos foi executado nesta rodada; este documento registra o plano, não a
execução.
