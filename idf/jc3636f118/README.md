# Protótipo: contador de Magic na JC3636F118 (ESP32-S31)

**Isto não é o ArrudeiaOS.** É o contador atual rodando em outra placa, guardado como base de drivers e medições. Veja o [plano](../../docs/audit/MIGRATION_PLAN.md).

Port em ESP-IDF 6.1.1 e LVGL 9.6.1. Usa as mesmas telas e regras de `arrudeia/`; só a camada de hardware é própria.

**Situação: compila. Ainda não foi testado na placa.**

| Arquivo | Função |
|---|---|
| `main/port_f118.c` | Display, toque e encoder |
| `main/port_metrics.c` | Medições no log serial |
| `main/net_sync_off.c` | Table Sync desligado |
| `main/lv_conf.h` | Diferenças em relação a `arrudeia/lv_conf.h` |
| `main/st77916_f118_init.h` | Sequência do painel, igual à do S3 |

## Compilar

Com o ESP-IDF 6.1.1 ativo no terminal, na raiz do repositório:

```bash
make firmware-s31
```

## Gravar

Substitui o firmware atual da placa. Faça antes um backup completo da Flash.

```bash
make firmware-s31-flash PORT=/dev/cu.usbmodem101
```

Para voltar ao firmware anterior, grave o backup de 16 MB desde o endereço 0:

```bash
python -m esptool --chip esp32s31 -p /dev/cu.usbmodem101 -b 921600 write-flash 0 backup.bin
```

O backup pode conter dados pessoais e senhas de Wi-Fi: não o coloque no repositório.

## Medições

A cada 5 s o log mostra, com a etiqueta `metrics`:

- `boot`: primeiro quadro e tela inicial pronta (uma vez). Não inclui ROM nem bootloader.
- `frame`: do início do desenho ao fim do envio ao painel.
- `encoder to panel`: do passo detectado ao fim do quadro que o mostra. Não inclui o filtro de ruído do encoder, que soma alguns milissegundos antes.
- `dropped detents`: passos perdidos por fila cheia.
- Memória livre e folga da pilha da UI.

## Limites conhecidos

- **Table Sync desligado**: o protocolo atual transmite nomes sem proteção (R-04).
- **Bateria sem leitura**: a tela mostra "--%". O ADC está nos 5 V e não foi calibrado. O desligamento por bateria fraca também fica inativo.
- **Sem light sleep**: o consumo é maior que no S3.
- **QSPI a 50 MHz**, sem sincronismo com o pino TE: pode haver corte visível em animações.
- O sentido do encoder precisa ser conferido: duas fontes do fabricante trocam os pinos A e B.
