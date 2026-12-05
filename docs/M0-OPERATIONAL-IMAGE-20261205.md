# M0 — imagem operacional privada preparada em 05/12/2026

Preparação de build, não gravação. Nenhuma COM6, flash, NVS, credencial nova
ou comando foi tocado nesta rodada. Este documento registra apenas o que foi
efetivamente conferido no computador.

## Candidato vigente — dependências consolidadas em main

Esta atualização sucede a preparação 712579d descrita como histórico abaixo.
Código/pins: `2ce2c63d45a00665867b94ad584df229a5c6d52a`, publicado na PR #11.
esp-pixels `eb58447` e compositor `ddd3d09` agora pertencem a main em seus
repositórios, ambos com CI pós-merge verde. Ver
[consolidação](DEPENDENCY-CONSOLIDATION-20261205.md).

- Versão do descritor e do perfil/telemetria, conferidas iguais:
  `0.1.1-m0-rtc1.2ce2c63`.
- Binário: **1159600 bytes**; SHA-256
  `8e2184a0139d09cf805eeaf298ff5b76e0a3c757d617bcf3b155cc71d75406a1`.
- App `0x10000`, slot `0x180000` (1572864 bytes); folga **413264 bytes**.
- Config gerado: SPI_DMA=y, HAVE_TIME=y, HAVE_TIME_DATE=y,
  ESP_MAIN_TASK_STACK_SIZE=24576, ESP_TLS_INSECURE=n, SPIRAM=n.
- Build privado concluído com rc=0. Comparação do header antes/depois
  confirma que somente firmware_version mudou; demais bytes idênticos.
- Arquivo privado no desktop:
  `C:\Users\Familia\AppData\Local\EasyLED\M0-RTC1-CANONICAL-20261205\build\easyled_firmware.bin`.
  Header, binário, ELF e logs ficam protegidos e fora do Git/Vault.

O build usa IDF 6.0.2, `SDKCONFIG` no diretório privado novo, defaults do
produto mais tools/m0-spidma.sdkconfig.defaults e PROJECT_VER explícito
igual ao firmware_version. Nenhum sdkconfig gerado foi editado à mão.
Essa imagem **não foi gravada**. A PR #11 permanece draft até a prova
comando → ACK → state → LEDs na janela coordenada, com configuração 10 fixa.

## Preparação anterior — histórico de 712579d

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

## Correção de proveniência dos artefatos de 03/12 — conferência em 05/12

O alerta anterior comparava duas imagens diferentes. A conferência de bytes
e configurações dos arquivos privados esclareceu:

| Artefato | Bytes | SHA-256 | Seleção SPI |
|---|---:|---|---|
| Ensaio `SPI-DMA-NETWORK-GATE-20261203/build` | 1146016 | `07b605953a4a55005534209a4de8ecdc932d32ef212f6c723cd1f49f2f66b4cf` | Backend SPI de ensaio ligado diretamente, anterior à seleção por Kconfig |
| Operacional `M0-SPI-DMA-INTEGRATION-20261203/build-private-v2` (`spidma2`) | 1149392 | `ed16e9b592187ddc9f8bed6659018dafd46d6e4ba042b31dc909bbe311797747` | `CONFIG_PIXELS_TRANSPORT_SPI_DMA=y` |

Ambos os hashes têm **64 caracteres hexadecimais**, recomputados por SHA-256,
e ambos os builds têm HAVE_TIME_DATE habilitado. A ausência da opção Kconfig
no primeiro não demonstra ausência do driver no ensaio; esse aplicativo
usava o adaptador SPI diretamente. O primeiro artefato não é a spidma2 e
não deve ser usado como sua identificação ou recuperação operacional.

Essa conferência é de arquivos no computador. Não identifica por si só a
imagem atualmente instalada na M0. Antes da janela física, conferir MAC,
backup atual, identificação e readback; preservar o backup independente da
imagem de recuperação preparada.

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
