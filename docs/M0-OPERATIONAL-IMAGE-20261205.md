# M0 — imagem operacional privada preparada em 05/12/2026

Preparação de build, não gravação. Nenhuma COM6, flash, NVS, credencial nova
ou comando foi tocado nesta rodada. Este documento registra apenas o que foi
efetivamente conferido no computador.

## Origem do código

Build a partir de `712579d`: merge local, na árvore isolada
`C:\Users\Familia\Desktop\Projects\easyled-firmware-m0-image`
(`integration/m0-operational-image-20261205`), de `origin/main` pós-merge das
[PR #9](https://github.com/rodrigo-s-lange/easyled-firmware/pull/9) e
[PR #10](https://github.com/rodrigo-s-lange/easyled-firmware/pull/10)
(`main` em `059e57e`) com `feat/runtime-control-firmware-slice1`
(`02329cc`, PR #11 — permanece draft, sem merge). Sem reset destrutivo;
histórico de ambos os lados preservado.

## Perfil privado

Reutilizado sem reemissão o header já recebido em
`C:\Users\Familia\AppData\Local\EasyLED\SPI-DMA-NETWORK-GATE-20261203\Source\main\network_credentials.hpp`
(sessão real de gravação de 03/12/2026), copiado para `main/network_credentials.hpp`
desta árvore (gitignored, nunca commitado). Nenhum campo de identidade,
Wi-Fi, bearer HTTPS ou CA MQTT foi lido por mim nem alterado.

Único campo alterado: `firmware_version`, de `"0.1.1-spi-netgate.b561d31"`
(string antiga, referente ao pin do submódulo esp_pixels, não ao commit do
firmware) para `"0.1.1-m0-rtc1.712579d"` (reflete o código real desta
imagem). Troca feita por substituição literal de bytes, sem reescrever ou
exibir qualquer outro campo do arquivo.

## Config gerado (conferido via `sdkconfig` resolvido)

| Flag | Valor |
|---|---|
| `CONFIG_PIXELS_TRANSPORT_SPI_DMA` | `y` |
| `CONFIG_ESP_MAIN_TASK_STACK_SIZE` | `24576` |
| `CONFIG_MBEDTLS_HAVE_TIME` | `y` |
| `CONFIG_MBEDTLS_HAVE_TIME_DATE` | `y` |

Obtido via `idf.py -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;tools/m0-spidma.sdkconfig.defaults" reconfigure`.
O fragmento novo `tools/m0-spidma.sdkconfig.defaults` liga
`CONFIG_PIXELS_TRANSPORT_SPI_DMA` só para este build de perfil M0; o default
do repositório para qualquer outro perfil continua `n` (RMT), sem alterar
`sdkconfig.defaults`. `HAVE_TIME`/`HAVE_TIME_DATE` já vêm habilitados no
`sdkconfig.defaults` do próprio repositório (fruto da PR #10); não foi
necessário um fragmento próprio para isso nesta rodada.

Executor normal (`apply_config`) e `set_runtime` (`RuntimeCompositorAdapter`,
`main/main.cpp`) estão ambos ligados sem flag adicional.

## Binário gerado

- Build: `idf.py build` (ESP-IDF v6.0.2, target `esp32`).
- `build/easyled_firmware.bin`: **1.159.600 bytes** (`0x11b1b0`).
- SHA-256: `8669e4f19ab08dc0dff0e131784b6c61b4826754cf6a73e5f68bcc02d19993e8`
  (computado localmente com `sha256sum`, não copiado de registro anterior).
- `firmware_version` embutida: `0.1.1-m0-rtc1.712579d`.

## Mapa de partições (conferido em `partitions_network.csv`)

| Partição | Tipo | Offset | Tamanho |
|---|---|---|---|
| `nvs` | data/nvs | `0x9000` | `0x6000` |
| `phy_init` | data/phy | `0xf000` | `0x1000` |
| `factory` | app | `0x10000` | `0x180000` |
| `easyled` | data/nvs | `0x190000` | `0x20000` |
| `coredump` | data/coredump | `0x1b0000` | `0x10000` |

App em `0x10000`, tamanho `0x180000`, como esperado antes da futura escrita.
Imagem gerada ocupa `0x11b1b0` de `0x180000`: **26% livre**
(`idf.py build`/`check_sizes.py`, conferido pela ferramenta, não estimado).

## Discrepância encontrada (registrada, não corrigida retroativamente)

O `sdkconfig` resolvido da sessão física de 03/12/2026
(`SPI-DMA-NETWORK-GATE-20261203/build/sdkconfig`) **não contém nenhuma linha**
para `CONFIG_PIXELS_TRANSPORT_SPI_DMA` -- nem `=y` nem comentada como
"is not set". A opção de Kconfig provavelmente ainda não existia nessa árvore
de origem no momento daquele build, apesar do nome/tag `spidma2`. O SHA-256
do binário real daquela sessão, recomputado agora
(`07b605953a4a55005534209a4de8ecdc932d32ef212f6c723cd1f49f2f66b4cf`,
`build/easyled_firmware.bin`, 1.146.016 bytes), também não corresponde ao
valor citado em `M0-LAB-CLOSURE-RUNBOOK.md`/`RUNTIME-CONTROL-REVIEW-20261205.md`
(`ed16e9b592187ddc9f8bed6659018dafd46d6e4ba042b31dc909bbe311797747`, que tem
65 caracteres hexadecimais -- comprimento inválido para SHA-256). Não alterei
esses documentos anteriores; registro aqui para decisão de quem os mantém.

## Evidência QEMU re-executada nesta árvore

Re-executado porque a integração mudou `dependencies.lock` e trouxe um novo
commit de merge; não é repetição de ensaio intacto.

```text
RUNTIME_CONTROL_VALIDATION checks=228 failures=0 RESULT=ALL_PASS
NETWORK_CONTRACT_VALIDATION checks=468 failures=0 RESULT=ALL_PASS
```

Orçamento (igual ao relatado antes, não é medição de heap/stack físico):
runtime de 32 segmentos 4309/5184 bytes; documento state 4651/5696 bytes.

## O que isto não prova

Software em QEMU e build local, nada mais. Não prova publicação real de
`set_runtime`, aceite do backend, comportamento em hardware ou que a M0 já
recebeu esta imagem. G7 e G8 continuam pendentes dos seus próprios aceites;
M0 não está concluído.
