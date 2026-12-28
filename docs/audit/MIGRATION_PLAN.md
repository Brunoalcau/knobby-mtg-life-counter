# Plano do ArrudeiaOS

Versão 2, de 26/12/2026. Substitui a versão 1, que levava o contador de Magic para a placa antes da plataforma e não previa SDK nem app Demo.

**ArrudeiaOS é uma plataforma genérica. Magic é um app, e só entra na fase 11, com aprovação explícita do dono.**

As fases abaixo usam a numeração da especificação do dono.

## Decisões tomadas pelo dono

- O projeto é este repositório. As outras pastas são só consulta.
- A plataforma vem primeiro; os apps vêm depois.
- Executar o plano (26/12/2026), a partir da primeira entrega.
- Home como a de um relógio: ícones redondos em colmeia, no lugar dos quadrantes (26/12/2026).
- Continuar o plano (26/12/2026). O Wi-Fi básico da fase 7 foi adiantado.

## Situação

| Item | Situação |
|---|---|
| Fase 0: auditoria, hardware, inventário e plano | Feita; primeira medição na placa abaixo |
| Backup da Flash | Feito e verificado, fora do repositório |
| Correções no firmware S3 (R-01, R-06, R-09, R-18) | No código; falta testar em um S3 |
| `idf/jc3636f118` | Protótipo do contador de Magic. Compila, não rodou na placa, **não será gravado como ArrudeiaOS** |
| Primeira entrega (`firmware/`) | Pronta no simulador, com testes. Compila para a placa: 690.576 B, 98.848 B de RAM interna estática. Gravada na placa em 26/12/2026 e iniciou sem erros. **O dono conferiu a fase 1 na placa (tela, toque e giro) em 26/12/2026** |
| Wi-Fi básico (parte da fase 7) | Ligar, procurar, conectar, lembrar e esquecer uma rede. Passa nos testes do simulador. Compila para a placa: 1.317.872 B. **Conectou na placa em 26/12/2026, mas às vezes precisa de várias tentativas** (ver Wi-Fi) |
| Modo seguro (parte da fase 5) | No simulador, com testes; falta testar na placa |
| Descanso da tela (parte da fase 6) | Passa nos testes do simulador. Gravado em 26/12/2026; falta conferir na placa |
| Tela de diagnóstico (parte da fase 6) | Passa nos testes do simulador. Gravada em 26/12/2026; falta conferir na placa |
| Queda de energia ao salvar (parte da fase 6) | Passa nos testes do simulador, com corte antes de cada gravação. Gravado em 26/12/2026; falta cortar a energia na placa |
| Recursos do aparelho (parte da fase 3) | Passa nos testes do simulador e compila para a placa: 1.342.848 B. Gravado em 26/12/2026; falta conferir a tela na placa |
| Movimento, som, microfone, cartão SD, tensão e Bluetooth (partes das fases 3, 6 e 7) | Telas e regras passam nos testes do simulador. Gravado em 26/12/2026: 1.838.816 B, iniciou sem travar. **Bluetooth liga, desliga e religa na placa. O sensor de movimento não respondeu.** Som, microfone, cartão e tensão: falta conferir |
| Controle de mídia por Bluetooth, com pareamento (parte da fase 7) | Passa nos testes do simulador. Gravado em 26/12/2026: 1.899.744 B. **Pareou na placa com um aparelho, com conexão cifrada.** Também reconectou sozinha depois de reiniciar. Falta conferir as teclas e testar Mac e iPhone |
| App Dados (parte da fase 9) | **Versão 0.4, a pedido do dono em 28/12/2026:** luz por ponto, bordas arredondadas, números gravados nas faces, moeda em relevo e quique. O D20 da 0.3 tinha dois lados repetidos e dois faltando; corrigido, com a ordem de números de um D20 real. Usa cerca de 1,3 MB de PSRAM (calculado). No Mac, o desenho de um quadro custa em média de 23% a 46% mais que na 0.3 (medido). Passa nos testes do simulador. Gravada pelo dono em 28/12/2026; segundo ele, rodam lisos (os quadros não foram medidos). **Versão 0.3, a pedido do dono em 26/12/2026:** sólidos 3D com os números presos nas faces (peça comum `ar_dice`), usados também no menu do Vida. Passa nos testes do simulador e foi gravada pelo dono em 26/12/2026, às 22:31. Falta confirmar os quadros do D20. **Versão 0.2, a pedido do dono em 26/12/2026:** os dados rolam dentro dos anéis da abertura (peça comum `ar_rings`). Gravada em 26/12/2026; os quadros não foram medidos. Versão 0.1: Moeda e dados de 4, 6, 8, 10, 12 e 20 lados. Usa só o SDK, que ganhou `ar_app_random`. Passa nos testes do simulador e compila: 1.917.888 B. Gravado em 26/12/2026 e iniciou sem travar. **Falta conferir o app na placa** |
| Volta automática de versão (parte da fase 8) | Lado da plataforma com testes no simulador; provas na placa em andamento (ver Atualização) |
| App Vida (início da fase 11) | O dono autorizou em 26/12/2026. Contador para 1 a 4 jogadores, só com o SDK, que ganhou `ar_app_save_data`. Passa nos testes do simulador e compila: 1.993.440 B. A primeira versão (0.1, 1.950.544 B) foi gravada pelo dono às 14:25 de 26/12/2026, com o hash conferido, e não foi testada na placa. A 0.4 teve as telas aprovadas e foi gravada pelo dono por volta das 15:50, com o hash conferido; falta testar na placa. **Versão 0.5 e app Relógio: telas aprovadas e gravados às 16:13, com o hash conferido e início sem erro novo; falta testar em uso. Versão 0.5.2 (escolha dos lugares e menu virado): gravada pelo dono em 26/12/2026, com o hash conferido; falta testar em uso. Versão 0.5.3 (segurar − ou + muda de 10 em 10): gravada pelo dono em 26/12/2026; ele usou na placa e disse que deu certo** |
| Abertura nova | A pedido do dono (26/12/2026): painel de anéis em azul neon no estilo do GIF que ele mostrou, com quatro lugares em volta e o nome no centro. O desenho é próprio (`arrudeia_ui/rings/generate.py`); o GIF, de origem não confirmada, não foi usado. Dura 2,6 s (era 1,3 s), e tocar ou girar pula. Usa cerca de 757 KB de PSRAM (calculado), devolvidos ao terminar. Passa nos testes do simulador e compila para a placa. Falta gravar, medir os quadros e o tempo até a Home, que deve passar da meta de 3 s (cerca de 4,1 s, calculado) |
| Salas entre aparelhos (parte da fase 7) | **A placa cria a sala: testado em 27/12/2026 com o Mac como convidado.** Falta testar a placa entrando na sala de outra placa, o alcance, 3 ou 4 aparelhos e uma partida inteira. Ver "Salas na placa" |
| App Ar (Home Assistant) | Pedido do dono em 26/12/2026. A plataforma ganhou HTTP no SDK, sem travar a tela. O app vê, liga, desliga, põe no gelo e muda o grau de `climate.ar_condicionado_philco_smart` e `climate.ar_quarto`. Passa nos testes do simulador. **Falta conferir as telas e gravar na placa.** O token fica na Flash sem cifra, como a senha do Wi-Fi, e fora do log |
| Fases 1 a 10 | Iniciadas só no que as entregas acima usam |

## O que acontece com o código atual

| Código | Destino |
|---|---|
| `port_f118.c`, `port_metrics.c` | Base dos drivers e do diagnóstico em `firmware/boards/jc3636f118` |
| Abertura e cores | Referência visual; o código foi escrito de novo. Os quadrantes saíram da plataforma |
| `storage.c`, `hw.c`, `knob.c` | Referência; separar o que é genérico do que é Magic |
| `game.c`, `ui_1p.c`, `ui_mp.c`, `ui_player_menu.c`, `damage_log.c`, `mana.c`, `game_mode.c`, `rename.c` | Guardados para a fase 11 |
| `dice.c`, `timer.c` | Guardados; podem virar apps próprios |
| `net_sync.h`, `arrudeia_net.cpp` | Referência para a fase 7; o broadcast aberto não será reaproveitado (R-04) |

Nada é apagado. `arrudeia/` continua compilando como está.

## Estrutura

Pasta nova `firmware/`, ao lado de `arrudeia/`. Os componentes são criados quando a fase precisar deles, sem pastas vazias.

```
firmware/
  main/                  inicialização
  boards/jc3636f118/     tela, toque, encoder, brilho e métricas
  components/
    arrudeia_hal         o que uma placa precisa oferecer
    arrudeia_core        eventos e gravação de ajustes
    arrudeia_navigation  pilha de telas e gestos
    arrudeia_ui          cores, fontes, componentes circulares
    arrudeia_sdk         registro, contexto e ciclo de vida de apps
    arrudeia_shell       abertura, Home em colmeia, Ajustes (Wi-Fi, Brilho, Descanso, Sistema, Recursos, Diagnóstico)
  apps/demo              app Demo
  simulator/             simulador
  tests/                 testes
```

Regras:
- Apps usam só o `arrudeia_sdk`. Nunca drivers, LVGL de outro app ou serviços internos.
- O sistema não conhece nenhum app pelo nome: a Home lista o que estiver registrado.
- Nenhum termo de Magic (vida, mana, comandante) fora do app Magic.
- Só a tarefa da UI chama LVGL. As outras enviam eventos por fila limitada.
- Placa desconhecida gera erro claro, nunca um palpite.
- Dado salvo tem versão de esquema.
- Apps são compilados junto ao firmware. Não há isolamento de memória entre eles.

## Primeira entrega

Uma fatia fina das fases 1 a 5 e 9, para provar a arquitetura cedo:

**abertura Arrudeia → Home → app Demo → voltar, e ajuste de brilho.** Roda no simulador e na placa.

| Critério | Resultado |
|---|---|
| Demo abre e fecha 100 vezes sem queda de heap | Medido no simulador: 0 byte de diferença |
| Segundo app aparece só com o registro | Passou, com um app que existe só nos testes |
| Nenhum código de jogo em `firmware/` | Conferido por busca |
| Dono aprova as telas | Aprovou a gravação; falta conferir na placa |
| Boot < 3 s | Atingido na versão em colmeia: Home em 2,8 s (era 3,4 s) |
| Encoder P95 < 30 ms | Atingido: até 11,5 ms |
| Quadro P95 comparado a 16,7 ms | Quadrantes: até 16,3 ms. Colmeia: 17,8 ms no início, com só 10 quadros; falta medir em uso |

### Medições na placa

26/12/2026, JC3636F118, dois boots com uso leve (cerca de 80 s de log), QSPI a 50 MHz.

| Medida | Resultado |
|---|---|
| Home pronta, pelo relógio do log | 3,4 s, incluindo o bootloader |
| Home pronta, desde o início do app | 2,4 s, dos quais 1,6 s são a abertura |
| Quadro, por período de 5 s | mediana de 1,6 a 10,0 ms; P95 de 3,7 a 16,3 ms; pior caso 16,6 ms |
| Giro até a tela, por período de 5 s | mediana de 1,9 a 11,0 ms; P95 de 2,0 a 11,5 ms; pior caso 18,2 ms |
| Eventos perdidos | 0 |
| Memória interna livre | cerca de 350 KB; mínimo 313 KB |

O giro não inclui o filtro de ruído do encoder, de cerca de 3 ms. Cada período tem poucas amostras, então o P95 é aproximado. Estes números são da primeira versão, com a Home em quadrantes.

Início corrigido em 27/12/2026, três boots. O conversor da tensão se calibra ao ser aberto e segurava o início por 1,55 s: agora abre em outra tarefa. A espera do reset do toque corre junto com o início da tela.

| Medida | Antes (um boot) | Depois |
|---|---|---|
| Primeira imagem, desde o início do app | 2,4 s | 0,64 s |
| Home pronta, desde o início do app | 5,1 s | 3,3 s, dos quais 2,6 s são a abertura |
| Home pronta, pelo relógio do log | 5,8 s | 4,1 a 4,2 s |

### Salas na placa

27/12/2026, um teste, com a placa no cabo ao lado do Mac. O programa de teste devolvia cada mensagem. A placa abre uma rede só dela, WPA3, com o código como senha; o Wi-Fi comum fica desligado enquanto a sala existe e volta depois.

| Medida | Resultado |
|---|---|
| Abrir a sala | 0,4 s |
| Código errado | recusado pela rede |
| Entrar com o código certo (Mac) | 5,9 s |
| 400 idas e voltas de 133 bytes | nenhuma errada; mediana 10 ms, P95 40 ms, pior 145 ms |
| 15 mensagens de 240 bytes de uma vez | todas certas e em ordem |
| Convidado calado | desligado em 3,6 s |
| Mensagem inválida | desligado na hora; a sala continua aceitando |
| Código no log | não apareceu |

40 mensagens de 240 bytes de uma vez passam do que a placa guarda para enviar, e a ligação é refeita. O jogo manda uma mensagem de cerca de 130 bytes por mudança.

Versão em colmeia, gravada em 26/12/2026, com o teste completo da PSRAM desligado e a abertura encurtada. Medida em um único boot, com cerca de 20 s de log e sem uso do toque ou do encoder:

| Medida | Resultado |
|---|---|
| Home pronta, pelo relógio do log | 2,8 s, incluindo o bootloader |
| Home pronta, desde o início do app | 2,1 s |
| Quadro, 10 amostras no início | mediana 7,1 ms; P95 e pior caso 17,8 ms |
| Eventos perdidos | 0 |
| Memória interna livre | cerca de 350 KB; mínimo 315 KB |

Com o app Dados, em 26/12/2026: um boot, 20 s de log, uso leve. Por período de 5 s, quadro com P95 de 3,1 a 16,5 ms e giro até a tela com P95 de 7,6 a 22,6 ms (23 passos no total). Dentro das metas, mas são poucas amostras.

**Falta medir:** uso mais longo e quadro com muitos ícones.

## Fases

| Fase | Entrega | Critério de aceite |
|---|---|---|
| 1. Hardware | HAL e suporte à JC3636F118: tela, toque, encoder, brilho | Cada item testado na placa; vibração só se o motor existir |
| 2. Gráficos | Renderização parcial, DMA, buffers comparados | Tabela com mediana, P95 e P99 na placa |
| 3. Core | Ciclo de vida, eventos, estado, memória, tarefas, recursos do aparelho | Testes na CI; evento crítico nunca some em silêncio; cada peça da placa testada nela |
| 4. UI | Tokens, componentes circulares, navegação | Dono aprova; abrir e voltar sem vazamento |
| 5. Shell | Abertura, Home, ajustes, Safe Mode | Home não espera Wi-Fi nem Bluetooth |
| 6. Serviços | Storage, energia, segurança, diagnóstico | Desligar durante a gravação não corrompe ajustes |
| 7. Connect | ESP-NOW, Wi-Fi, BLE, pareamento, sessões | Pacote falso ou repetido é rejeitado |
| 8. OTA | Atualização A/B assinada, com rollback | Atualização interrompida se recupera |
| 9. SDK | API completa e documentada; Demo como referência | App novo criado só com a documentação |
| 10. Validação | Testes, estresse, segurança, documentação | 24 h sem reinício nem queda de heap |
| **11. Magic** | Contador como app sobre o SDK | **Iniciada com autorização do dono em 26/12/2026** (ver App Vida) |
| 12. Futuro | Outros apps, celular, loja | Fora do escopo atual |

O simulador acompanha todas as fases. Cada fase é entregue em PRs pequenos. O backup da Flash permite voltar ao firmware atual da placa.

## Decisões pendentes

| # | Decisão | Recomendação | Quando |
|---|---|---|---|
| D0 | Aprovar as telas da primeira entrega na placa | - | Antes de continuar as fases |
| D1 | Base técnica no S31 | ESP-IDF 6.1.1 + LVGL 9.6.1 | Confirmar com as medições da placa |
| D2 | Qual visual preservar | O deste repositório | Na aprovação das telas |
| D3 | Licença: GPL-3.0 ou código próprio | `firmware/` foi escrito sem copiar `arrudeia/`, então as duas opções continuam possíveis | Antes de distribuir ou de copiar código |
| D4 | Manter K518 e K718 (S3) | Congelar em `arrudeia/` | Até a fase 1 |
| D5 | Loja com apps baixados um a um | **Decidido em 26/12/2026:** autorizada só a prova de viabilidade (o app Dados em WebAssembly, isolado, na placa), depois das provas da fase 8. No começo, só o dono publica. A regra de não carregar código externo continua valendo para o resto | Rever com o resultado: quadro de até 16,7 ms e app travado que possa ser fechado |

## Wi-Fi

- Começa desligado. Se ficar ligado, volta sozinho depois da Home, sem atrasar o boot.
- A senha é digitada no aparelho. Não há rede aberta de configuração nem página web.
- A rede é lembrada ao tocar em Conectar, para não redigitar a senha a cada falha. Nome e senha ficam só no aparelho e fora dos logs.
- Uma rede protegida nunca é trocada por outra aberta de mesmo nome.
- **Pendente:** a senha fica na Flash sem cifra. Cifrar exige Flash Encryption ou chave em eFuse, e as duas dependem de autorização do dono. Resolver antes de vender.
- **Medido na placa em 26/12/2026** (6 min de log, rádio ligado): sem reinício e sem eventos perdidos. Memória interna livre de cerca de 240 KB (era 350 KB), mínimo de 187 KB. Ao digitar a senha, giro até a tela com P95 de até 20,5 ms e quadro com P95 de 15,0 ms. Houve um giro isolado de 315 ms e um quadro de 39 ms, sem causa identificada.
- **Conecta na placa, mas de forma intermitente** (26/12/2026, uma rede WPA2 no canal 9, sinal de -33 a -43 dBm). Houve 14 falhas seguidas em 10 minutos. Depois, em 5 inicializações, 4 conectaram com 1 a 3 tentativas (de 12 a 35 s desde o boot) e a última falhou nas 4 tentativas do primeiro minuto. As duas conexões mais rápidas foram com o sinal mais fraco, de -43 dBm; são poucos dados para concluir.
  - Motivos vistos: 2 (sem resposta à autenticação), 4 (sem resposta à associação) e 15 (senha não confirmada a tempo). Em WPA2, 2 e 4 vêm antes de a senha ser conferida.
  - Trocar potência (20 ou 11 dBm) e modo (com ou sem 802.11ax) não explicou as falhas: três das quatro combinações conectaram ao menos uma vez e todas falharam em outras. O teste foi retirado.
  - Depois de uma falha, o driver pode ficar em "conectando" e recusar tudo. Por isso cada nova tentativa reinicia o rádio.
  - **Causa não identificada.** O dono relatou que melhora a 2 ou 3 metros do roteador, mas duas inicializações falharam 5 vezes seguidas no primeiro minuto (motivo 2), uma com sinal de -44 a -48 dBm e outra de -35 a -45 dBm. Só a distância não explica.
  - Medido depois, na rede de casa e com sinal forte: 22 a 100% de perda no ping, atrasos de 0,3 a 0,9 s e downloads parados. Conexões por potência: 20 dBm, 4 de 16; 13 dBm, 2 de 15; 8,5 dBm, 8 de 15. São poucas amostras, e nada foi mudado no código. Desligar o Bluetooth não resolveu.
  - **No celular (Acesso Pessoal)** conectou na 1ª tentativa, com 60 de 60 pings, 0,08 s em média, e baixou o arquivo de 2,1 MB em 18 a 33 s. Uma medida anterior no celular foi mais lenta (39 de 40, 0,9 s). Isso aponta para a combinação da placa com o roteador de casa, mas não prova.
  - A testar: ajustes do roteador, outro roteador, calibração completa do rádio e antena.
- Início seguinte à gravação das 9:57 de 26/12/2026: 5 falhas em 5 tentativas no primeiro minuto, com sinal de -40 a -47 dBm. Os motivos alternaram entre 2 e 15.
- Início seguinte à gravação com Bluetooth, em 26/12/2026: 3 falhas (motivos 15, 4 e 2) e conexão na 4ª tentativa, aos 53 s, com sinal de -37 dBm. O Bluetooth foi ligado aos 37 s, durante essa tentativa, e não impediu a conexão.
- **Medido com Wi-Fi e Bluetooth ligados** (75 s de log): 0 eventos perdidos. Memória interna livre de 193 KB só com Wi-Fi e 160 KB com os dois; mínimo de 125 KB. Quadro com P95 de até 8,4 ms. Giro até a tela de 86 a 203 ms: provável efeito da medida, porque a tela de Bluetooth não reage ao giro e só redesenha a cada 200 ms.
- Início com o controle de mídia, em 26/12/2026: 4 falhas (motivos 15, 4, 2 e 2) e conexão na 5ª tentativa, aos 72 s, com sinal de -35 a -39 dBm. Memória interna livre de cerca de 160 KB com Wi-Fi e Bluetooth, mínimo de 122 KB.
- **A investigar:** com o Wi-Fi ligado, uma sessão teve quadros de 22 a 41 ms e picos de giro até a tela de 408 e 441 ms.

## Recursos do aparelho

- Cada placa declara o que tem. O sistema não adivinha: um motor de vibração, por exemplo, não pode ser detectado.
- Estados: disponível, parcial, não tem e falhou. Em **Ajustes → Recursos**, as peças abaixo abrem uma tela de teste.
- JC3636F118: o clique do giro não consta da documentação. As outras 11 peças têm driver.

| Peça | O que o sistema faz | Falta |
|---|---|---|
| Movimento (QMI8658C) | Aparece como "não tem" quando nenhum chip responde | Ausente: nada respondeu na placa, e o esquema avisa que ela sai sem o chip montado |
| Vibração (DRV2605L) | Toque leve a cada passo do giro e um teste longo, só na tela dela | Vibra só com a carcaça apertada: mau contato do motor nesta unidade |
| Som | Toca tons, com volume. O amplificador só liga enquanto toca | **Funciona na placa** em 100% (26/12/2026). O padrão de 40% era baixo demais: agora é 60%, com saída mais forte, a conferir. Sem arquivos de áudio |
| Microfone | Mostra só o nível do som, com aviso na tela | Conferir o nível na placa. Sem gravação |
| Cartão SD | Verifica quando pedido e mostra o espaço. Nunca grava nem formata | Testar com um cartão FAT32. Apps ainda não leem arquivos |
| Bateria (parcial) | Mostra "No cabo" ou a tensão da bateria, sem porcentagem | A bateria sustenta o aparelho, mas a leitura parece alta (4,45 V). Comparar com multímetro |
| Bluetooth | Controle de mídia para um celular ou computador pareado | Pareou e reconectou na placa. Falta conferir as teclas |

- Os apps já podem usar movimento e som pelo SDK. O Bluetooth só pode ser usado para teclas de mídia, com a permissão `AR_PERMISSION_MEDIA`. Microfone e cartão ainda são só do sistema.
- **Privacidade:** o microfone só liga por toque e desliga ao sair da tela. O áudio não é gravado, enviado nem posto em log, e a memória usada é apagada. O Bluetooth não põe em log endereços de outros aparelhos nem códigos.
- **Pareamento:** só com a tela de Bluetooth aberta e depois de comparar o mesmo código nos dois aparelhos. Usa o pareamento padrão do Bluetooth (LE Secure Connections), sem o método antigo e sem criptografia própria. Quem conecta e não pareia é desconectado em 40 s.
- **O que fica guardado:** as chaves de até 3 aparelhos pareados e o endereço da placa, que é sorteado e só muda ao tocar em Esquecer. Enquanto o Bluetooth estiver ligado, esse endereço fixo permite reconhecer a placa por perto. **Pendente:** as chaves ficam na Flash sem cifra, como a senha do Wi-Fi.
- O Bluetooth volta ligado se foi deixado ligado, depois da Home e nunca no modo seguro.
- O padrão pede também o nível da bateria. Ele foi deixado de fora para não inventar um número. Se algum aparelho recusar por isso, avaliar com o dono.
- O aparelho se identifica com o número de fabricante da Espressif. Antes de vender, é preciso ter um próprio.
- Um app declara as peças sem as quais não funciona. Se faltar uma, o sistema avisa em vez de abrir.
- **Limite:** toque e giro aparecem como disponíveis quando o driver inicia. Isso não prova que a peça responde.

## Modo seguro

- Depois de 3 travamentos seguidos, cada um com menos de 30 s de uso, o sistema inicia sem apps e sem ligar o Wi-Fi. A Home mostra "Modo seguro" e só os Ajustes.
- Contam como travamento: erro fatal, tela congelada por 5 s e queda de tensão. Desligar e ligar não conta, e é também como sair.
- Testado no simulador. **Falta provocar travamentos na placa.**

## Queda de energia ao salvar

- Cada ajuste é gravado como um valor único. Na placa, isso depende da garantia do NVS, do ESP-IDF, de manter o valor antigo até o novo estar completo.
- **Corrigido em 26/12/2026:** a ordem dos ícones da Home era gravada em um valor por posição. Um corte no meio misturava a ordem antiga com a nova. Agora é um valor só. A ordem salva no formato anterior não é lida: a Home volta uma vez à ordem padrão.
- O teste encerra o programa antes de cada gravação e inicia outro com o que ficou salvo. Ele falhava antes da correção.
- **Falta na placa:** cortar a energia várias vezes durante a gravação. O simulador não reproduz uma gravação de Flash interrompida.
- Um app que salva vários números ligados entre si ainda não tem como gravá-los juntos. Avaliar no SDK (fase 9).

## App Vida (fase 11)

- O nome não usa a marca do jogo, e não há símbolos nem imagens da Wizards. A política de fãs dela proíbe marcas e logotipos.
- **Versão 0.4:** refeita para cobrir o que o contador antigo do dono já fazia. Mesa em fatias com 1 a 4 jogadores (um ou dois por lado), − e + no toque, ataque arrastando de um jogador a outro ou ao centro, contadores com ícones, "..." na mesa que abre o que o jogador tem, turnos, sorteio de quem começa, tempo, histórico, mana, dia e noite, nome e 18 cores por jogador.
- **Versão 0.5:** as telas de cada jogador viram para ele (dá para desligar no menu), até 8 decks com comandante e parceiro, e um resumo com o tempo total, o tempo na vez de cada um e a vida em barras. Numa tela virada, o gesto de voltar é o da pessoa que lê.
- **Versão 0.5.1:** com 4 jogadores, a pessoa escolhe em duas mesas desenhadas se fica um em cada ponta ou dois de cada lado, ao começar ou pelo menu, em Lugares.
- **Versão 0.5.3:** segurar − ou + na mesa muda 10 pontos, e mais 10 a cada 0,6 s enquanto segura. Conta como uma jogada só ao desfazer. Segurar o número continua abrindo o jogador.
- **Versão 0.10 (escolha do dono em 28/12/2026):** página Regras, no menu e em "Como vão jogar?": relógio livre, por vez ou xadrez (com limite, a partida começa pausada, avisa com som aos 10 s e no zero, e não elimina ninguém), melhor de 3 ou 5, quem começa a próxima (sorteio ou em ordem; em série de dois, quem perdeu) e regras da casa (dano de comandante e veneno que matam, dano de comandante sem tirar vida, ninguém sai sozinho). O relógio com limite não vale nas salas; as regras da casa valem. Monarca e Iniciativa ficam ao lado do nome e passam arrastando de um jogador a outro. Um toque em um contador já soma 1. O estado salvo passou para a versão 3 e lê a versão 2; as salas passaram para o protocolo 2, então os aparelhos precisam da mesma versão. Passa nos testes do simulador e compila para a placa. **Falta gravar e testar em uso.**
- **Versão 0.11 (escolha do dono em 28/12/2026):** mesa mais direta. Linha do ataque até o dedo; ataque a um jogador já com dano de comandante em partidas de 40 ou mais (Regras: "Ataca com Cmd."); − e + na página do ataque; nos 5 s depois do sorteio, tocar no nome, no número ou em "Eu começo" de outro jogador faz ele começar; segurar um contador na mesa abre só ele, com − e + grandes. Um toque durante o sorteio só o encerra. Passa nos testes do simulador e compila para a placa. Gravada na placa em 28/12/2026; o dono usou e aprovou.
- **Versão 0.12 (escolha do dono em 28/12/2026):** jogadores salvos, placar e gráfico da vida. Até 12 pessoas (nome, cor, último deck, partidas, vitórias, sequência e recorde) em uma chave de 218 bytes; vitórias por deck em outra; nomes que já estavam nos lugares viram jogadores salvos, com o placar em zero. Escolher quem já está na mesa troca os lugares. Desfazer uma partida nova e encerrar a anterior de novo corrige o resultado em vez de contar duas vezes. O gráfico guarda até 60 pontos por partida, a cada 15 s, e dobra o intervalo quando enche. Partidas em salas não contam. **LGPD:** nome opcional, só no aparelho, fora do log e das salas; apagar um jogador tira o nome das últimas partidas. Espaço no NVS: cerca de 25 entradas a mais (calculado); a placa agora escreve no log quantas usa, **falta medir**. Passa nos testes do simulador e compila para a placa. **Falta gravar e testar em uso.**
- **Versão 0.12.1 (escolha do dono em 28/12/2026):** a seta que abre o menu vai para o canto da fatia quando há marcadores ou o botão de desfazer no lugar dela, e não some mais. No canto ela só responde perto da borda, para que toques rápidos no − não abram o menu. Gravada na placa (junto com a 0.12.7) e aprovada em uso pelo dono em 29/12/2026.
- **Versão 0.12.2 (pedido do dono em 28/12/2026):** os marcadores saíram da pílula e foram para uma faixa na borda, com um pedaço por marcador, na cor dele. Cabem 3 com quatro jogadores, 2 com dois por lado e 4 com dois ou três jogadores; o resto vira "+N". Quem foi derrotado continua mostrando os marcadores. Gravada na placa (junto com a 0.12.7) e aprovada em uso pelo dono em 29/12/2026.
- **Versão 0.12.3 (escolha do dono em 28/12/2026):** o que mudou na vida ("+5", "-5"), que também desfaz, aparece por alguns segundos em um quadrado no lugar do nome. Os marcadores não somem mais nessa hora, e a seta só vai para o canto quando há marcadores. Gravada na placa (junto com a 0.12.7) e aprovada em uso pelo dono em 29/12/2026.
- **Versão 0.12.4 (pedido do dono em 29/12/2026):** na mesa com dois por lado, o número, o − e o + ficaram mais juntos e longe da borda, o nome ficou alinhado com o número, e a seta aponta para o centro como nas outras mesas. Um toque perto do − ou do + nunca abre os marcadores. Gravada na placa (junto com a 0.12.7) e aprovada em uso pelo dono em 29/12/2026.
- **Versão 0.12.5 (pedido do dono em 29/12/2026):** com dois por lado, a faixa dos marcadores vai até a seta, como nas outras mesas, e passa a mostrar 3 marcadores em vez de 2. Gravada na placa (junto com a 0.12.7) e aprovada em uso pelo dono em 29/12/2026.
- **Versão 0.12.6 (pedido do dono em 29/12/2026):** o dano de comandante diz de quem veio com duas letras do nome, em vez de "J2". Dois nomes que começam igual recebem letras diferentes (ANA é AN, ANDRE é AD); sem nome continua "J2". A fonte de ícones de 16 ganhou as letras de A a Z. Gravada na placa (junto com a 0.12.7) e aprovada em uso pelo dono em 29/12/2026.
- **Versão 0.12.7 (pedido do dono em 29/12/2026):** o centro da mesa (vez e relógio) vira para quem está na vez. Durante o sorteio ele acompanha a luz, para não mostrar o resultado antes. Gravada na placa (junto com a 0.12.7) e aprovada em uso pelo dono em 29/12/2026.
- **Versão 0.9 (pedido do dono em 28/12/2026, a partir do manual público do Soul Dial; só as ideias):** tocar na mudança que aparece na mesa desfaz a jogada; tocar na vida grande abre um teclado para escrever o valor; o ataque aceita cura (girar abaixo de zero) e dreno (tocar de novo em Vínculo, com dois ou mais alvos), e avisa quem ele mata; Monarca e Iniciativa passam para quem ataca, menos em dreno e cura; quando sobra um jogador, a tela do vencedor abre sozinha uns 5 s depois, fora das salas; o Resumo guarda as 10 últimas partidas. Passa nos testes do simulador e compila para a placa: 2.189.312 B. **Falta gravar e testar em uso.** Limite conhecido: desfazer uma nova partida e terminar de novo a anterior a registra duas vezes.
- **LGPD das partidas guardadas:** nomes, cores, vencedor, vez e tempo ficam só no aparelho, sem cifra, nas 10 últimas partidas. "Apagar" remove todas. Não vão para o log nem para as salas, e as partidas de sala não são guardadas.
- **Versão 0.8 (pedido do dono em 28/12/2026, a partir de um vídeo de outro contador; só as ideias, sem código, texto ou desenho dele):** em Lugares há dois modos desenhados, "Todos na mesa" e "Um por vez", com os pontos de vida de cada jogador. Girar o botão troca as pessoas de lugar, e o desenho gira junto. O sentido da vez e, com 4 jogadores, um ou dois por lado ficam na mesma tela, que também aparece ao começar com 2 a 4 jogadores. "Um por vez" mostra grande a vida de quem está na vez, virada para a pessoa; o centro da mesa mostra o tempo da partida; uma seta na borda abre o menu virado para cada jogador. Os lugares e a escolha de uma vida ficam lembrados no aparelho e não entram no Desfazer. Passa nos testes do simulador e compila para a placa: 2.175.888 B. Gravada pelo dono em 28/12/2026, às 10:53, com o hash conferido; a primeira tentativa parou no meio por falha na comunicação com a placa. Depois dela, o desenho dos lugares passou a rodar até o lugar novo em 0,32 s, em vez de pular (2.176.656 B): passa nos testes do simulador. A tela de "Um por vez", que é a mesma da sala, foi refeita: vida no centro com − e +, anel de vida em 27 partes, os outros jogadores em cima, contadores, menu, ataque e desfazer em volta, e Passar embaixo (2.177.536 B). Essas duas partes foram gravadas pelo dono em 28/12/2026, por volta das 11:10, com o hash conferido. Depois, a pedido dele, a nova partida começa em "Como vão jogar?" (Só eu, Todos neste, Cada um no seu), tocar em um desenho só seleciona, e "Só eu" usa a mesma tela de vida grande (2.178.864 B): passa nos testes do simulador. Também a pedido dele, a vida na mesa usa a fonte 44 em vez da 72, um toque no centro passa a vez (segurar abre o menu) e tocar no número só acende o jogador (segurar abre o jogador) (2.183.744 B). Gravada pelo dono em 28/12/2026. **Falta testar tudo em uso.**
- **Versão 0.7:** Dados no menu, virados para quem abriu. A partida continua por trás, e o resultado não muda nada nela. Pedido do dono em 26/12/2026; gravada por ele no mesmo dia.
- **Versão 0.6 (salas, etapa 1):** um aparelho por pessoa. Quem cria a sala guarda a partida e mostra um código de 8 números; os outros entram com ele, veem a vida de todos e só mudam o que é seu. Quem cai volta ao mesmo lugar, e quem chega tarde espera a próxima. A partida da mesa fica guardada e volta ao sair. Nada da sala é salvo, e os nomes dos outros são esquecidos quando ela acaba. No simulador, só funciona no mesmo computador. Na placa, a opção aparece desde 27/12/2026. Testado com um processo por aparelho (`room_tests` e `test_life_room`).
- **Versão 0.5.4:** Sair pergunta o que fazer com a partida: continuar depois ou encerrar. Encerrada, o app volta a abrir em Nova partida; nomes, cores e decks ficam. Pedido do dono em 26/12/2026; já está na placa, falta ele conferir.
- **Versão 0.5.2:** puxar o centro da mesa para um lado abre o menu virado para esse lado. Um toque simples o abre virado para quem está na vez. As telas do menu viram junto.
- **Ainda não tem, comparado com o antigo:** a hora do dia fica em um app separado.
- Os nomes de decks e comandantes são digitados pela pessoa. O app não traz lista de cartas.
- **Desfazer** devolve a jogada inteira (vida e dano de comandante juntos), até 30 jogadas, inclusive uma nova partida aberta por engano. As jogadas anteriores não ficam guardadas ao desligar.
- **Partida salva** em um valor único. Um corte de energia pode perder os últimos 2 segundos, mas não deixa a vida e o dano em desacordo.
- **LGPD:** o nome é opcional, tem até 8 letras e fica só no aparelho, sem cifra. Não vai para o log nem é transmitido. Apagar as letras apaga o nome guardado.
- **Comparação:** nenhum código, texto ou desenho do Soul Dial, do Lifetap ou do contador antigo (GPL-3.0) foi copiado.
- **Defeito do contador antigo a não repetir:** nele, desfazer um ataque só mexe na vida do último alvo.
- **Situação:** o dono aprovou as telas da 0.4 e a gravou em 26/12/2026; o uso na placa ainda não foi conferido. A 0.5 também foi aprovada e gravada no mesmo dia.
- **Falta:** conferir na placa se a mesa, as telas viradas e a rolagem delas ficam fluidas.

## App Relógio

- Mostra hora, data e segundos. Sem saber a hora, mostra "--:--": não inventa.
- A hora vem da internet quando o Wi-Fi conecta (servidores públicos `pool.ntp.org`, que veem só o endereço IP) ou é acertada à mão. O fuso é escolhido no app; o padrão é UTC-3.
- Não há bateria de relógio conhecida na placa: ao desligar, a hora se perde até a próxima conexão ou acerto.
- **Falta:** conferir a hora da internet na placa. O simulador não testa essa parte.

## Atualização (fase 8)

- **Feito:** volta automática. Uma versão instalada por atualização fica em teste por 30 s de uso. Se a placa reiniciar antes disso, por erro ou por ser desligada, o bootloader volta à versão anterior. Gravar pelo cabo não entra em teste.
- **Feito:** tela em Ajustes, Atualização: procurar, baixar com porcentagem, cancelar e reiniciar. O aparelho só procura quando a pessoa toca. Ajustes pendentes são salvos antes de reiniciar.
- **Feito:** baixar por HTTPS, recusar outro produto ou versão que não seja mais nova e conferir a assinatura antes de escolher a versão baixada.
- Sem chave e endereço configurados, a tela mostra "Não disponível". Esse é o padrão do repositório. `scripts/setup-updates.sh` liga os dois só no computador de quem publica.
- **Só chave RSA de 3072 bits.** Em 26/12/2026 uma compilação de teste com chave ECDSA terminou sem erro, mas conferindo RSA: pela documentação do ESP-IDF, o app não passaria na própria conferência e reiniciaria sem parar. Não chegou à placa. O script agora recusa outra chave.
- Quem perde a chave não publica mais atualizações: cada aparelho precisaria ser gravado pelo cabo.
- **LGPD:** o aparelho não envia nome nem identificador. O servidor vê o endereço IP, como em qualquer acesso.
- **Provas na placa em 26/12/2026**, com chave, certificado e servidor temporários:

| Prova | Resultado |
|---|---|
| Download interrompido | **Passou** (log), numa queda real do Wi-Fi: continuou na 0.1.0, sem reiniciar |
| Arquivo com outra assinatura | **Passou** 2 vezes (log): recusado com `ESP_ERR_OTA_VALIDATE_FAILED` |
| Atualização boa | **Parcial:** a 0.1.1 baixou, passou na assinatura e iniciou (log). O dono viu a 0.1.1 depois de 1 minuto. Falta ver no log a versão ser aceita |
| Versão que trava | **Falta** |

- Desligar antes dos 30 s trouxe a versão anterior de volta, segundo o dono (não visto no log). Ele entendeu isso como falha, e por isso foi criado o aviso abaixo.
- **Aviso (gravado na placa em 26/12/2026, ainda não visto em uso nela):** depois de atualizar, a tela mostra a contagem com "Terminando... Não desligue." e, no fim, "Atualizado". O dono aprovou as telas e manteve os 30 s.
- O ESP-IDF confere a assinatura do app sem Secure Boot e sem eFuse. Isso protege a atualização pela rede, mas não contra quem tem a placa e um cabo.
- **Decisões do dono:** onde hospedar os arquivos e onde guardar a chave de assinatura (nunca no repositório).

## Descanso da tela

- Sem toque nem giro, a tela escurece 10 s antes e apaga no tempo escolhido: 30 s, 1 min (padrão), 5 min ou nunca.
- Com a tela apagada, o primeiro toque ou giro só acende. Apps e Wi-Fi continuam funcionando.
- Só a luz de fundo é desligada. O processador e o painel continuam ligados: reduzir o consumo deles depende de medir a corrente na placa.
- Um app ainda não pode pedir para manter a tela acesa. Avaliar no SDK (fase 9).

## Connect e LGPD

- Nome é opcional; o padrão é "Jogador 1".
- Pareamento por código e mensagens autenticadas com recursos do ESP-IDF, sem criptografia própria.
- Contador contra repetição, por sessão.
- Nomes fora dos logs e apagados ao encerrar a sessão.
- Aviso curto na primeira ativação.

O broadcast do ESP-NOW não é cifrado pelo rádio. A proteção precisa estar no conteúdo da mensagem.

## Testes

| Nível | O que cobre | Onde |
|---|---|---|
| Unidade | Eventos, estado, navegação, ciclo de vida, storage, protocolo | CI, no computador |
| Imagem | Telas do simulador contra referência | CI |
| Binário | Conflito de I2C e limite de tamanho | CI |
| Placa | Boot, tela, toque, encoder, gravação | Manual, depois automatizado |
| Estresse | Giro rápido, queda de energia, 24 h ligado | Placa |

Compilar não é critério de conclusão. R-01 é o exemplo.

## Riscos

| Risco | Prob. | Impacto | Resposta |
|---|---|---|---|
| Magic voltar a guiar a arquitetura | Média | Alto | Regras acima, conferidas em cada PR |
| Fundação crescer sem nada utilizável | Média | Alto | Primeira entrega pequena e testável |
| Licença incompatível com a venda | Média | Alto | Decidir D3 antes de copiar código |
| Port antigo sem commit em `~/project/knobby-mtg-life-counter` | Média | Alto | Commit pelo dono; o backup guarda só o binário |
| S31 rev v0.0 e suporte recente no IDF | Média | Alto | Fixar versão e ler a errata |
| Otimizar sem medir | Média | Médio | Fase 2 começa pela medição |

## Informação que falta

- Esquema elétrico da placa e pino do clique do knob, se existir.
- Se haverá venda e com qual modelo de licença.
- Quantos aparelhos existem para testar a conexão.
