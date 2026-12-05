# Dependências consolidadas — 05/12/2026

Rodrigo delegou a decisão de integrar as dependências e pediu que a PR #11
só saia de draft depois da prova física completa. Esta rodada executa a
consolidação de Git/build; não executa a janela física ou de publicação.

| Repositório | PR integrada | Commit em main | CI pós-merge |
|---|---|---|---|
| esp-pixels | [#1](https://github.com/rodrigo-s-lange/esp-pixels/pull/1) | `eb58447b13fd7e8f168d041d5a7c1bf54f838bcf` | [47492788926 — success](https://github.com/rodrigo-s-lange/esp-pixels/actions/runs/47492788926) |
| esp-pixels-composer | [#2](https://github.com/rodrigo-s-lange/esp-pixels-composer/pull/2) | `ddd3d09a91d2c06b4aace63c34a871fbff878348` | [47492882975 — success](https://github.com/rodrigo-s-lange/esp-pixels-composer/actions/runs/47492882975) |

O merge preserva os commits originais. A #2 foi retargetada de
feature/at-scene-persistence para main: essa base já era consumida pelo
firmware em 6860006/e9b4b16. main era ancestral do head aprovado. Sua árvore
final é a mesma do head 7524501 cujo CI já passava; a diferença em relação
ao pin de produto e9b4b16 está somente em workflow/harness CI, sem fonte de
produção novo. esp-pixels tem árvore idêntica a b561d31.

Os pins do firmware foram atualizados e publicados na PR #11 pelo commit
`2ce2c63d45a00665867b94ad584df229a5c6d52a`. A PR continua draft e sem merge.
Não foram criadas branches remotas adicionais nem removidas histórias
locais. Os seis commits locais anteriores do main do firmware e os
checkouts com alterações preexistentes continuam preservados; não foram
resetados para esconder divergência.

## Validação proporcional

Os fontes de produção ligados pelos dois pins são os já validados. As
evidências QEMU 228/0 e 468/0 permanecem válidas para esses fontes; não foi
repetida a bateria intacta por trocar somente o commit canônico dos pins.
O consumidor operacional é recompilado com os pins novos e seu relatório
fica em [M0-OPERATIONAL-IMAGE-20261205.md](M0-OPERATIONAL-IMAGE-20261205.md).
CI é prova de build do harness, sem execução física dos testes.

A preparação anterior da imagem 712579d é histórica. A imagem para uma nova
janela deve corresponder aos pins atuais, com seu próprio hash, config,
versão e mapa conferidos. O relatório também corrige a comparação indevida
entre o ensaio de rede e a imagem operacional spidma2 de 03/12.

## Gate restante da PR #11

Manter draft até: imagem com runtime v2 instalada na M0, publicador
habilitado pela equipe de backend na janela autorizada e correlação real
comando → ACK → state → LEDs. Manter configuração 10 fixa nessa prova.

Pré-conferência de leitura do backend nesta rodada: contêiner da API em
execução, MQTT_BACKEND_ENABLED=true, PUBLIC_API_BASE_URL não configurado
e tabela device_runtime_control existente. Isso não autoriza alteração de
serviços nem comprova o fluxo runtime completo. A telemetria armazenada
ainda identifica o firmware como P10/config 10, o que não prova o binário
presente na placa; conferir identidade, backup e identificação na janela.

A equipe de backend mantém a responsabilidade pelo ambiente implantado e
pelo envio dos comandos. Nenhuma COM6, leitura física, gravação, NVS,
credencial nova ou serviço foi tocado. G7/G8 mantêm seus aceites; M0 não
foi declarado concluído.
