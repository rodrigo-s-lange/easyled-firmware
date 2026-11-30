# Handoff para Claude — primeiro boot P2

Rodrigo pediu explicitamente transferir a retomada ao Claude. Codex encerrou
sua operação física; não retomar COM6 em paralelo. Conferir processo/porta antes
de assumir. Rodrigo informou que a placa está no modo de gravação e autorizou
reset automático CP2102, sem segurar BOOT. Substituição do WLED e primeiro boot
já foram autorizados. Não escrever eFuses.

## Escopo desta retomada

Concluir o primeiro boot provisionado, bootstrap HTTPS, MQTT autenticado,
state/capability correlacionados pelo Backend v4, depois um reboot/reconexão.
Sem apply_config, comando artístico, reemissão externa, apagamento de NVS ou
alteração de serviços. Publicador continua OFF. Não declarar M0 concluído.
OTA fica em árvore separada; o assinador no i5 é exclusivo do Backend v4,
sob custódia de Rodrigo. Não gerar chave/assinar em paralelo.

## Checkout e mudanças

- Diretório: `C:\Users\Familia\Desktop\Projects\easyled-firmware-firstboot-p2`.
- Branch: `fix/m0-main-stack-20261129`; HEAD `8187c338ee57cda790fe7c8a3472f78d913913cf`.
- Alterações locais preservadas: `main/main.cpp`, `sdkconfig.defaults`,
  `docs/M0-P2-STACK.md` e este handoff. Sem commit/push nesta retomada.
- Ler AGENTS.md/README e docs/M0-P2-STACK.md. O roteiro principal do laboratório
  está no checkout main vizinho, docs/M0-LAB-CLOSURE-RUNBOOK.md; preservá-lo e
  acrescentar os fatos novos, sem apagar evidências anteriores.
- P1 tinha task main6144B, mas MqttCredentialStore::load usa frame8144B no ELF
  exato. Boot P1 entrou em stack overflow antes de Wi-Fi/MQTT; ciclo foi parado
  no carregador. P2 usa main24576B e logs de stack/heap nos gates de startup.
  SDK confirma high-water mark em **bytes**, não palavras.

## Build operacional P2 já preparado (PRIVADO)

Raiz: `C:\Users\Familia\AppData\Local\EasyLED\FIRSTBOOT-P2-20261129`.

- App: `build\easyled_firmware.bin`.
- ELF: `build\easyled_firmware.elf`.
- Versão/descritor: `0.1.0-m0.8187c33.1129.p2`.
- Bytes: **1135920**; SHA256:
  `80d0d066b01af1ad0a05d70ab64cd7a2979269b1b947faae067e3f824203a3e8`.
- `build-verification.json`: stack24576, TLSdatesON, insecureOFF,
  tabela idênticaP1 e perfil byte a byte igualP1 exceto versão.
- Fonte privada em `Source`, header protegido em
  `Source\main\network_credentials.hpp`. Nunca imprimir/copiar para pacote público.
- Build, header, binários, NVS e dumps podem conter segredos; mantê-los privados.
- SDK `C:\esp\v6.0.2\esp-idf`, Python
  `C:\Users\Familia\.espressif\python_env\idf6.0_py3.12_env\Scripts\python.exe`,
  esptool5.2.0. Dependencies apontam para checkout main/dependencies, pins preservados.
- A correção foi compilada, mas **P2 não tem primeiro boot aprovado**.

## Estado da placa e última tentativa

MAC **08d1f96b6bb0**, ESP32-D0WDQ6-V3 rev3.1, flash4MiB, COM6.
Perfil físico: somente slot0/GPIO16,372GRB,reversed=false, matriz31x12 por
colunas serpentina; GPIO17 fora do payload, inputs=[]. Não repetir G0/smoke.

P1 foi gravado com identidade inicial, após guardR2 sobre leitura REAL128KiB FF;
readback integral e preservação fora dos setores autorizados passaram antes do
boot. NVS já está provisionada: **não rodar gerador/erase de identidade novamente**.

Último checkpoint antes de tentar P2:
`C:\Users\Familia\AppData\Local\EasyLED\FIRSTBOOT-P2-FLASH-20261129`.
Dois backups4MiB idênticos `flash-before-A.bin`/`flash-before-B.bin`, SHA256
`e119447ebb3561fac6b40ed3fa0b95829af998c5452c05d9edadcf9d8d03995d`.
Antes dessa tentativa, appP1/tabela e registro bootstrap existente foram conferidos.

A tentativa P2 chegou a `write_application_only: START` e lançou **FatalError**.
`STOP.json` só registrou o tipo; o detalhe da exceção não foi preservado pelo
controlador anterior e o log `write_application_only.log` ficou vazio.
**Não assumir que P2 foi gravado ou que a aplicação permaneceu intacta**: ler e
comparar o estado real. Não usar --force para contornar a causa desconhecida.
O controlador ficou retido sem reset automático; foi solicitado fechamento
sem reset para o handoff. Na última conferência não havia processo Codex
python/esptool/monitor operando COM6. Reconfirmar antes de conectar.

Scripts privados anteriores em
`C:\Users\Familia\AppData\Local\EasyLED\FIRSTBOOT-TAKEOVER-20261129` são evidência,
não uma receita para repetir cegamente: `p2_window.py` parou com FatalError.
Preservar detalhe de exceção/traceback em log PRIVADO no novo controlador,
publicando só diagnóstico sanitizado. O controle deve manter uma única sessão
serial do checkpoint à escrita/readbacks, sem boot intermediário.

## Sequência delimitada para Claude

1. Conferir diretório/branch/HEAD/status/worktrees e ausência de outro operador.
2. Ler a coordenação no i5 (arquivos abaixo). API-PRONTA não substitui estado físico.
3. Conectar ao carregador, conferir MAC/flash4MiB e renovar backup protegido,
   tabela e app atuais. Preservar a identidade real e demais namespaces.
4. Diagnosticar FatalError (conexão/stub/revisão/limites) sem forçar nem apagar dados.
5. Verificar novamente hash/descritor/configP2; gravar **somente app em0x10000**.
   Tabela factory: nvs0x9000+0x6000,phy0xf000+0x1000,
   factory0x10000+0x180000,easyled0x190000+0x20000,coredump0x1b0000+0x10000.
   Setores da appP2: `[0x10000,0x126000)`. Sem bootloader/tabela/identity nova.
6. Readback da app exato e integral: conferir todos os bytes fora dos setores
   de app e os128KiB easyled byte a byte contra o checkpoint desta janela.
7. Captura serial privada antes de liberar reset para app. Sinais reais:
   versãoP2; modo provisioned(HTTPS); logs resources(local_ready,mqtt_store_ready,
   trusted_time,mqtt_subscribed); Wi-Fi starting with no MQTT identity yet;
   command subscription ready. Medir margem de main/heap e ausência de overflow.
8. Backend v4 comprova separadamente HTTPS/bootstrap, credencial e sessão,
   state e capability com mesma tupla. Serial/PUBACK isolados não provam ingestão.
9. Com baseline confirmado pelo backend, um reboot coordenado e reconexão
   usando credencial durável. Preservar os dois lados da evidência, sem segredos.
10. Atualizar roteiro principal e recibo de coordenação. G6/apply_config, G7/G8
    continuam pendentes até seus próprios gates. Falha: parar/preservar/diagnosticar;
    não apagar NVS ou refazer cadastro/claim para contornar problema de aplicação.

## Backend e coordenação

`192.168.0.121:/home/rodrigo/.codex/artifacts/easyled-controle-operacional-20261129/`

Ler `EXECUCAO-APROVADA-2911.md`, `COORDENACAO-BOOT.md`, `API-PRONTA.md`,
`FIRSTBOOT-CORRELACAO-BACKEND-2911.md`, `FIRSTBOOT-P2-EM-PREPARACAO.md`,
`FIRSTBOOT-P2-RETOMADA-2911.md` e este handoff. Publicar recibo de posse exclusiva
da COM6 e resultados nessa pasta; serviços/API são responsabilidade do Backendv4.
Último gate backend: API healthy/emissãoON/consumidorON/publicadorOFF,
zero credenciais MQTT/sessão/state/capability no P1. Não reabrir cadastro/claim.

Tupla para correlação (não secreta):
tenant492fa4a4-08ba-4363-90c0-08f7501f769a;
devicea1278daf-b553-45d6-a4a2-4c68227ff180;
bindingdfbf8ba6-58d1-475a-936e-eb6581baa6f1;generation1.
APIhttps://easyled-api.easysmart.com.br;
WSSwss://easyled-mqtt.easysmart.com.br/mqtt;
trust_refeasysmart-edge-webpki-v1,GTSRootR4.
