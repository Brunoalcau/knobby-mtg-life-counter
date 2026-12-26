# ArrudeiaOS

Plataforma para aparelhos redondos com toque e encoder. O sistema não conhece nenhum app: ele mostra os que estiverem registrados.

**Situação: primeira entrega.** Testada no simulador. Inicia na JC3636F118 (ESP32-S31); falta conferir nela a imagem, o toque e o sentido do giro. Fases e critérios: [plano](../docs/audit/MIGRATION_PLAN.md).

## Usar no computador

Precisa de CMake e, para a janela, SDL2 (`brew install cmake sdl2`). Na raiz do repositório:

```bash
make os-sim     # abre o simulador
make os-test    # roda os testes
make os-shots   # salva uma imagem por tela em firmware/build-sim/shots
```

Para ver a Home cheia, com apps de mentira: `firmware/build-sim/arrudeia_studio --full`.

No simulador, o mouse é o dedo, e a roda do mouse ou as setas são o encoder.

| Gesto | Efeito |
|---|---|
| Girar | Escolhe, ou muda o valor. Na Home, mostra o nome do app |
| Tocar | Abre o ícone, ou o nome escolhido |
| Deslizar para a direita | Volta |
| Deslizar para baixo | Abre o brilho, até por cima de um app |

Sem uso, a tela escurece e apaga depois de 1 minuto. O primeiro toque ou giro só acende. O tempo muda em **Ajustes → Descanso**.

Depois de 3 travamentos seguidos, o aparelho inicia em **modo seguro**: sem apps e sem ligar o Wi-Fi. Desligar e ligar volta ao normal. Para ver a tela: `firmware/build-sim/arrudeia_studio --safe`.

## Compilar para a placa

Com o ESP-IDF 6.1.1 ativo:

```bash
make os-firmware
make os-flash PORT=/dev/cu.usbmodem101
```

No Cursor ou no VS Code: painel **Run and Debug**, escolha **Gravar na placa** e clique em ▶. O script [deploy_board.sh](../scripts/deploy_board.sh) ativa o ESP-IDF e acha a porta sozinho.

Gravar substitui o firmware da placa. Faça antes um backup completo da Flash.

No Cursor, o botão **Gravar na placa** aparece no canto superior direito do editor e na barra de status. Ele pede confirmação, confere se o chip é ESP32-S31 e chama `scripts/flash-arrudeia-os.sh`. Instalação da extensão: [tools/vscode-gravar](../tools/vscode-gravar/README.md).

## Partes

| Pasta | Função | Pode usar |
|---|---|---|
| `components/arrudeia_hal` | O que uma placa precisa oferecer | - |
| `components/arrudeia_core` | Eventos e gravação de ajustes | hal |
| `components/arrudeia_navigation` | Pilha de telas | LVGL |
| `components/arrudeia_ui` | Cores, fontes e componentes redondos | navigation |
| `components/arrudeia_sdk` | Registro e ciclo de vida dos apps | ui, core |
| `components/arrudeia_shell` | Abertura, Home em colmeia e Ajustes (Wi-Fi, Brilho, Descanso e Sistema) | todos acima |
| `apps/` | Os apps | **só o sdk** |
| `boards/jc3636f118` | Tela, toque, encoder, brilho, gravação e Wi-Fi | hal, core |
| `simulator/` | A "placa" do computador | hal |

As dependências estão no `CMakeLists.txt` de cada parte.

## Criar um app

1. Copie `apps/demo` para `apps/<nome>` e troque o manifesto. O `id` é permanente: os dados salvos dependem dele.
2. Inclua o app na lista de `main/apps.c` e nas dependências de `main/CMakeLists.txt` e `simulator/CMakeLists.txt`.

O sistema não muda. A API está em [ar_app.h](components/arrudeia_sdk/include/ar_app.h). As permissões são um acordo verificado pelo SDK; não há isolamento de memória entre apps.

## Limites conhecidos

- O sentido do encoder precisa ser conferido na placa: dois arquivos do fabricante trocam os pinos.
- Sem clique no knob, porque nenhum pino está documentado. Girar escolhe, e o toque abre.
- A Home comporta até 18 apps, além de Ajustes.
- Apps não são instalados separadamente: entram junto com o firmware.
- Wi-Fi: conecta na placa, mas às vezes só depois de várias tentativas; a causa ainda não é conhecida. Guarda uma rede; não mostra redes ocultas, de empresa (usuário e senha), WEP ou WPA antigo. Nenhum app usa a conexão ainda. A senha pode ser digitada na roda ou no teclado, e o ícone do olho mostra o que foi digitado.
- A senha do Wi-Fi fica na Flash sem cifra, porque Flash Encryption não está ativa. "Esquecer" apaga o registro, mas restos podem ficar na Flash até o espaço ser reutilizado.
- Sem Bluetooth, conexão entre aparelhos, OTA, bateria e economia de energia além de apagar a tela. São as próximas fases.
- Um corte de energia pode perder os últimos 2 segundos de ajustes.

## Origem do código

Escrito para este projeto, sem copiar código de `arrudeia/` (GPL-3.0). Exceções:

- `components/arrudeia_ui/fonts`: Montserrat e ícones Font Awesome Free 5, licença OFL.
- `boards/jc3636f118/panel_init.h`: Espressif, Apache-2.0.

A licença do ArrudeiaOS ainda não foi escolhida (D3 no plano). A abertura segue a ideia do contador atual; isso precisa entrar na avaliação caso o produto seja fechado.
