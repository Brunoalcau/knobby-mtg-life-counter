# Botão Gravar

Extensão local do Cursor. Coloca **Gravar na placa** no canto superior direito do editor e na barra de status. Só grava o ArrudeiaOS (`firmware/`) na JC3636F118.

Instalar, na raiz do repositório:

```bash
"/Applications/Cursor.app/Contents/Resources/app/bin/cursor" --install-extension /tmp/arrudeia-gravar.vsix
```

O `.vsix` sai do empacotamento da pasta `tools/vscode-gravar`. Depois recarregue a janela. O botão pede confirmação, confere se o chip é ESP32-S31 e chama `scripts/flash-arrudeia-os.sh`.
