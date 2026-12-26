# Gargalos de desempenho

FPS, tempo de quadro e latência de entrada **ainda não foram medidos**. A ordem abaixo é hipótese até existir instrumentação.

| # | Gargalo | Evidência | Tipo | Ação proposta |
|---|---|---|---|---|
| 1 | Período de 25 ms limita a 40 FPS | `lv_conf.h:153`; o port S31 usa o mesmo valor | estático | Testar 16 ms, medindo |
| 2 | Envio síncrono de linhas inteiras na última banda | `scr_st77916.h` | estático | DMA assíncrono e área menor |
| 3 | Um único buffer de desenho | `scr_st77916.h:554` | estático | Dois buffers |
| 4 | Quadro inteiro ocupa o QSPI por cerca de 10,4 ms a 50 MHz | 360×360×16 bits / 200 Mbit/s | calculado | Reduzir área suja; não subir o clock sem teste |
| 5 | UI, rede e entrada em um só `loop()` | `arrudeia.ino` | estático | Tarefa própria da UI, demais por fila |
| 6 | CPU a 160 MHz no S3 | `src/hw.h:22` | estático | Comparar com 240 MHz, medindo consumo |
| 7 | Todas as telas criadas no boot | `knob_gui()` | estático | Criar sob demanda |
| 8 | Intro de cerca de 4,0 s | `src/intro.c` | calculado | Encurtar ou permitir pular |
| 9 | Build de depuração no S31 (`-Og`, tick de 100 Hz) | `sdkconfig` e 1.584 comandos com `-Og` | estático | Perfil de release com `-O2` e 1.000 Hz |
| 10 | Leitura da bateria ocupa a UI por cerca de 4 ms | `arrudeia.ino:35`, 16 × 250 µs | calculado | Mover para tarefa de baixa prioridade |

O port S31 relata riscos verticais a 80 MHz e por isso usa 50 MHz. O arquivo do fabricante indica 80 MHz. Tratar como pendência de validação elétrica.

## Boot no S31 (uma amostra do port vizinho)

| Marco | Tempo |
|---|---|
| `app_main` | 1,45 s |
| Log de bateria, depois de `knob_gui()` | 4,87 s |

A meta é menos de 3 s. Uma amostra não basta para concluir.

## Estratégia de benchmark

Regras: build de release, mesma placa, mesma cena, 10 boots ou 60 s por cena, registrar commit e configuração. Publicar mediana, P95 e pior caso. Nunca misturar valor estimado com medido.

| Métrica | Como medir | Meta |
|---|---|---|
| Boot até interativo | `esp_timer` no primeiro giro aceito | < 3 s |
| Latência do encoder | Do evento ao fim do envio do quadro | P95 < 30 ms |
| Quadro | Início do render ao fim do DMA | P95 < 16,7 ms para 60 FPS |
| Passos perdidos | Contador de descarte da fila | 0 em giro rápido |
| Memória | Mínimo livre e maior bloco, interna e PSRAM | Sem queda em 8 h |
| Stack | `uxTaskGetStackHighWaterMark` | Folga > 20% |
| Rede | Perda e tempo de convergência com 2 a 6 aparelhos | Definir após a primeira medição |

Cenas: tela parada, giro rápido de vida, troca de tela, intro e mesa sincronizada.
