# Estado atual

Auditoria de 26/12/2026, commit `5a3948a`. Só leitura: nenhum firmware foi alterado nem gravado.

> **Atualização, mesmo dia:** R-01, R-06, R-09 e R-18 foram corrigidos no código, sem teste em um S3 real. A CI agora reprova um binário com os dois drivers I2C. R-02 tem um port em `idf/jc3636f118`, que compila e ainda não rodou na placa. O texto abaixo descreve o commit auditado.

Legenda de evidência: **medido** (executado), **estático** (lido no código ou no binário), **calculado**, **inferido**.

## Resposta curta

O projeto **não está pronto** para ser a base do ArrudeiaOS:

1. Este firmware é para ESP32-**S3**. A placa conectada é ESP32-**S31**, outra arquitetura. O binário não roda nela.
2. Mesmo em um S3, o binário atual deve abortar no boot, por conflito de drivers I2C (R-01).
3. O port que roda na placa está em outra pasta, com 87 entradas sem commit (R-03).

O que está bom: compila, CI verde, simulador funcional, protocolo de mesa bem pensado, código em C organizado por assunto.

## Achados

| ID | Prio. | Problema | Evidência | Impacto | Arquivos |
|---|---|---|---|---|---|
| R-01 | P0 | Dois drivers I2C incompatíveis no mesmo binário | Estático, detalhado abaixo | `abort()` antes do `setup()`; reinício contínuo esperado | `arrudeia/board_detect.c` |
| R-02 | P0 | Firmware não corresponde à placa | esptool: ESP32-S31; Makefile: `esp32s3` | Não roda no aparelho | `Makefile`, `board_pins.c` |
| R-03 | P0 | Port S31 sem commit | 87 entradas em `~/project/knobby-mtg-life-counter`; HEAD igual ao remoto | Perda do trabalho | outro repositório |
| R-04 | P0 | Nome de jogador em broadcast aberto | `arrudeia_net.cpp:153`, `encrypt = false` | LGPD: leitura e falsificação por perto | `arrudeia_net.cpp`, `src/net_sync.h` |
| R-05 | P0 | Licença GPL-3.0 herdada | `LICENSE` | Distribuir o binário obriga a oferecer o código-fonte | todo o repositório |
| R-06 | P1 | Placa desconhecida vira K518 | `board_detect.c` | Pinos errados acionados em silêncio | `board_detect.c` |
| R-07 | P1 | Limite de 40 FPS | `lv_conf.h:153`, período de 25 ms | Meta de 60 FPS impossível | `lv_conf.h` |
| R-08 | P1 | Boot acima de 3 s | Calculado: intro termina em cerca de 4,0 s | Fora da meta | `src/intro.c` |
| R-09 | P1 | Erros de `nvs_set_*` ignorados | `storage.c:262-284` | Ajuste perdido e marcado como salvo | `src/storage.c` |
| R-10 | P1 | Partida não é salva | Sem persistência em `storage.c` | Desligar perde o jogo | `src/storage.c`, `src/game.c` |
| R-11 | P1 | Sem testes automáticos | CI só compila | R-01 passou com CI verde | `.github/workflows/ci.yml` |
| R-12 | P1 | Partições para OTA, sem código de OTA | Busca por `esp_ota`: nada | Sem atualização segura | `partitions.csv` |
| R-13 | P2 | Regras, UI, timers e rede misturados | `game.c`, `knob.c` | Difícil testar e criar apps | `src/game.c`, `knob.c` |
| R-14 | P2 | Driver inteiro dentro de um header | 580 linhas | Acoplamento | `scr_st77916.h` |
| R-15 | P2 | Falha de alocação trava para sempre | `scr_st77916.h:542` | Tela morta sem recuperação | `scr_st77916.h` |
| R-16 | P2 | Bateria é curva estimada | `hw.c`; README: "guesstimate" | Conflita com a regra de não exibir valor fictício | `src/hw.c` |
| R-17 | P2 | Fila do encoder descarta passos | `knob.c`, 32 posições | Giro rápido pode perder contagem | `knob.c` |
| R-18 | P2 | `firmware-deps` não atualiza o índice de bibliotecas | Medido: `lvgl@9.6.1` não encontrado | Primeira instalação pode falhar | `Makefile` |
| R-19 | P3 | Binários versionados e `emsdk` sem `.gitmodules` | `git ls-files` | Repositório pesado, clone confuso | `sim/`, `emsdk` |
| R-20 | P3 | LEDC iniciado duas vezes | `hw.c:176`, `scr_st77916.h:478` | Redundância | os dois |

### R-01 em detalhe

- `board_detect.c:4,61-62` usa o driver antigo (`driver/i2c.h`).
- `ESP32_Display_Panel` 2.0.0 usa o novo. A 1.0.0 usava o antigo. A troca entrou no PR #2.
- O ELF contém `i2c_driver_install`, `i2c_new_master_bus` e `i2c_acquire_bus_handle`.
- `check_i2c_driver_conflict` está na tabela de construtores: ponteiro em `0x3c161d70`, tabela de `0x3c161cd4` a `0x3c161d98`.
- No ESP-IDF 6.1.1 (`driver/i2c/i2c.c:1702-1710`), essa função chama `abort()` quando o driver novo está presente.

Não executado em um S3, porque não há um disponível. Não há release publicada. **Não criar tag antes de corrigir**: `release.yml` publicaria este binário.

Correção sugerida: migrar a sondagem para `driver/i2c_master.h` e liberar o barramento antes de iniciar o display.

## Layout

- Tela redonda 360×360, menu em quadrantes, modos 1 jogador e multijogador, ajustes em páginas giradas pelo knob.
- Oito telas renderizadas no simulador (medido). Não houve comparação com a placa.
- Todas as telas são criadas no boot (`knob_gui()`), e a navegação é uma cadeia de `if/else`.
- Existem três layouts candidatos: este, o do port S31 (`dial_ui`, `ui_mtg_*`) e o do Brookesia. **O dono precisa dizer qual é o "layout atual".**

## Memória e Flash

| Item | S3, este repositório | S31, port vizinho |
|---|---|---|
| Imagem | 1.555.989 B | 2.867.250 B |
| RAM interna estática | 186.988 B (57%) | 213.906 de 503.744 B (42,5%) |
| Slot de app | 6.553.600 B | 6.553.600 B |

Medido no build. No S3, 131.072 B da RAM são o pool do LVGL (`lv_conf.h:59`). Heap livre em execução: não medido.

## Classificação

| Componente | Decisão | Motivo |
|---|---|---|
| Layout e fontes (`ui_*.c`, `src/fonts`) | KEEP | Identidade visual; sujeito a R-05 |
| Simulador (`sim/`) | KEEP | Permite testar sem placa |
| Fila RX e versões (`net_sync.h`) | KEEP | Boa base; falta autenticação |
| `game.c`, `knob.c`, `storage.c`, `hw.c` | REFACTOR | Separar regra, UI e hardware |
| `scr_st77916.h`, `bidi_switch_knob.c` | REFACTOR | Virar drivers isolados |
| `board_detect.c` | REPLACE | R-01 e R-06 |
| Broadcast aberto | REPLACE | R-04 |
| Binários em `sim/`, link `emsdk` | REMOVE | Só com aprovação |
| Testes, métricas, OTA, registro de apps, estado da partida | CREATE | Não existem |
