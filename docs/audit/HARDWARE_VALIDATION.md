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
| IMU QMI8658C | 42/43 |
| Bateria | GPIO 55, divisor 15k/10k |
| BOOT | GPIO 61 |

## Pendências

| Item | Situação | Como validar |
|---|---|---|
| Clique do knob | Nenhum pino publicado | Confirmar no esquema; sem ele, usar toque |
| Motor de vibração | Não listado | Assumir que não existe |
| QSPI a 80 MHz | Fabricante indica; port relata riscos | Padrões de teste a 40, 50 e 80 MHz |
| TE | Pino existe, port não usa | Medir sinal e testar sincronismo |
| Bateria | Curva não validada | Comparar com multímetro; até lá, mostrar tensão ou "não calibrado" |
| Consumo e light sleep | Não medido | Medidor USB ou de corrente |
| SD, áudio, IMU | Não testados nesta auditoria | Teste isolado por periférico |
| Revisão v0.0 do chip | Pode ter errata | Consultar a errata da Espressif |

## Restrições

- Não gravar o binário deste repositório na placa: é de outra arquitetura.
- Não ativar eFuse, Secure Boot ou Flash Encryption sem autorização e plano de recuperação.
- Fazer backup completo da Flash antes da primeira gravação de um firmware novo.
