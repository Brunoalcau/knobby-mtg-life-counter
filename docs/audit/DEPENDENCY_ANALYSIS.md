# Dependências

## Este repositório

| Dependência | Versão | Situação |
|---|---|---|
| Arduino-ESP32 | 4.0.0 (ESP-IDF 6.1.1) | Fixada no Makefile e na CI; também traz placa ESP32-S31 |
| LVGL | 9.6.1 | Fixada |
| ESP32_Display_Panel | 2.0.0 | Fixada; causa do conflito R-01 |
| ESP32_IO_Expander | 2.0.0 | Fixada |
| esp-lib-utils | 0.2.3 | Presa abaixo de 0.3.0 pela Display_Panel |
| SDL2 | copiada em `sim/SDL2` | Só simulador |
| emsdk | gitlink sem `.gitmodules` | Clone não consegue resolver |

O build do S3 gera 127 linhas de aviso, 119 delas de API obsoleta.

`make firmware-deps` executa `core update-index`, mas não `lib update-index`. Em uma máquina com índice antigo, `lvgl@9.6.1` não foi encontrada (medido).

## Projetos concorrentes nesta máquina

| Pasta | Base | Estado |
|---|---|---|
| este repositório | Arduino, LVGL 9.6.1, S3 | Commitado, CI verde, não serve à placa |
| `~/project/knobby-mtg-life-counter` | ESP-IDF 6.1.1, LVGL 8.3.11, S31 | É o que roda na placa; sem commit |
| `~/project/brookesia-jc3636f118` | Brookesia, ESP-IDF 6.2-beta1, LVGL 9.5 | Não é repositório git; imagem de 7,8 MB, sem OTA |
| `~/project/Guition/.../jc3636f118` | Definição de placa do fabricante, MIT | Fonte de pinagem |
| `~/project/flxos-jc3636f118` | FlxOS | Só referência |

## Licenças

| Item | Licença | Consequência |
|---|---|---|
| Knobby e derivados | GPL-3.0 | Distribuir o firmware exige oferecer o código sob GPL |
| Fonte Mana | OFL 1.1 | Uso permitido com aviso |
| Símbolos de mana | Copyright Wizards of the Coast | Avaliar antes de vender |
| FlxOS | AGPL-3.0, segundo a auditoria do Brookesia | Não copiar código |
| Placa Guition | MIT | Uso permitido com aviso |

Vender é permitido sob a GPL. O que ela não permite é fechar o código derivado. Para um produto fechado, seria preciso reescrever sem copiar (clean room). Isto não é parecer jurídico.

## Recomendação

ESP-IDF 6.1.1 estável e LVGL 9 fixados por `idf_component.yml` e `dependencies.lock`. Evitar a 6.2-beta1 na fundação.
