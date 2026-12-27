# Validação de hardware

Placa conectada: **JC3636F118**. Este repositório só conhece K518 e K718, ambas S3.

## Lido da placa (esptool e log de boot)

| Item | Valor | Diferença da especificação |
|---|---|---|
| Chip | ESP32-S31 rev v0.0, dois núcleos + LP, RISC-V | - |
| CPU no boot | 320 MHz (o esptool lista 300 MHz) | - |
| Flash | 16 MB, QIO, 80 MHz | - |
| PSRAM | **16 MB** octal, 200 MHz | A especificação diz 8 MB |
| Rádio | Wi-Fi 6, BT 5.4, 802.15.4 | - |
| App em execução | `knobby_f118`, `e03f7bb-dirty`, ESP-IDF 6.1.1 | - |

## Pinagem (arquivos do fabricante e port S31)

| Função | GPIO |
|---|---|
| LCD ST77916 QSPI | SCK 12, CS 13, D0–D3 14/15/16/17, RST 18, BL 5, TE 19 |
| Touch CST816S (0x15) | SCL 10, SDA 11, RST 9, INT 8 |
| Encoder | A 7, B 6 |
| SD | CLK 24, CMD 25, D0–D3 20–23 |
| Áudio | PDM 39/37, I2S 53/51/52, PA 50 |
| IMU QMI8658C | 42/43 (o esquema avisa que a placa sai sem o chip montado) |
| Bateria | GPIO 55, divisor 15k/10k |
| BOOT | GPIO 61 |

## Pendências

| Item | Situação | Como validar |
|---|---|---|
| Clique do knob | Nenhum pino publicado | Confirmar no esquema; sem ele, usar toque |
| Motor de vibração | **O chip DRV2605L respondeu** (26/12/2026) no barramento do toque: SDA 11, SCL 10, endereço 0x5A, identificação 7. O [esquema](https://github.com/johnsonwust/jc3636f118-esp32-s31-knob-resources) (variante C_I_W_Y, pode diferir da placa vendida) mostra motor linear, chip sempre ligado (EN em 3,3 V) e o motor fora da placa, em dois contatos (PP1 e PP2). **O motor existe, com mau contato:** o dono só sentiu a vibração apertando a carcaça (26/12/2026). Medido como motor linear: diagnóstico falhou em 3 de 3 partidas, calibração passou em 2 de 3, frequência fixa em 161 Hz numa partida e variando de 161 a 195 Hz em outra. As medidas foram feitas sem controlar a pressão na carcaça | Corrigir o contato entre o motor e PP1/PP2. Depois, repetir o diagnóstico e Recursos → Vibração → Testar sem apertar |
| QSPI a 80 MHz | Fabricante indica; port relata riscos | Padrões de teste a 40, 50 e 80 MHz |
| TE | Pino existe, port não usa | Medir sinal e testar sincronismo |
| Bateria | **A bateria sustenta o aparelho sem o cabo** (visto na placa em 26/12/2026). O sistema leu 5,45 V no cabo e 4,45 V na bateria. O primeiro é o limite do conversor (5,44 a 5,48 V, calculado), não uma medida. O segundo é alto demais para uma célula comum (4,2 V). Sem a correção de fábrica do chip (0,92) seriam 4,09 V: hipótese, não confirmada | Medir a bateria com multímetro, sem o cabo, e comparar com a tela na mesma hora. Sem isso, não corrigir o valor nem mostrar porcentagem |
| Consumo e light sleep | Não medido | Medidor USB ou de corrente |
| IMU | **Nada respondeu na placa** (26/12/2026) entre 0x08 e 0x77, com os pinos 42 e 43 nas duas ordens. A [página do fabricante](https://www.guition.com/esp32s31-display-module-/esp32-s31-1-8-inch-knob-display) e a [CNX Software](https://www.cnx-software.com/2026/10/22/rotary-encoder-with-1-8-inch-touch-display-gets-upgrade-to-esp32-s31-soc/) não citam sensor de movimento; só o arquivo de pinos cita | Tratar como ausente. Reabrir só se o chip for visto na placa |
| Alto-falante | Funciona em 100%, segundo o dono (26/12/2026). O padrão antigo, de 40%, era baixo demais | Conferir o novo padrão de 60% e se há estalo ou distorção em 100% |
| Microfone | Driver pronto, não testado na placa. A escala do nível é estimada | Recursos → Microfone: comparar silêncio, fala e palma |
| SD | Driver pronto, não testado na placa | Recursos → Cartão SD: sem cartão, com FAT32 e com um cartão ilegível |
| Bluetooth | Pareou com um aparelho, com conexão cifrada e o Wi-Fi ligado (26/12/2026) | Volume, tocar, próxima e anterior no Mac e no iPhone; reconectar depois de reiniciar; recusar código; esquecer e parear de novo |
| Wi-Fi | Falha muito na rede de casa, mesmo com sinal forte; no Acesso Pessoal do celular funcionou bem (26/12/2026). Causa não identificada. Medidas no [plano](MIGRATION_PLAN.md#wi-fi) | Outro roteador, ajustes do roteador, calibração completa do rádio e antena |
| Revisão v0.0 do chip | Pode ter errata | Consultar a errata da Espressif |

## Restrições

- Não gravar o binário deste repositório na placa: é de outra arquitetura.
- Não ativar eFuse, Secure Boot ou Flash Encryption sem autorização e plano de recuperação.
- Fazer backup completo da Flash antes da primeira gravação de um firmware novo.
