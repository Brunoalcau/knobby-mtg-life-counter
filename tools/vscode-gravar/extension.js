const vscode = require("vscode");
const fs = require("fs");
const path = require("path");

function workspaceRoot() {
  const folders = vscode.workspace.workspaceFolders;
  if (!folders || folders.length === 0) {
    return null;
  }
  for (const folder of folders) {
    const script = path.join(folder.uri.fsPath, "scripts", "flash-arrudeia-os.sh");
    if (fs.existsSync(script)) {
      return folder.uri.fsPath;
    }
  }
  return folders[0].uri.fsPath;
}

function activate(context) {
  const item = vscode.window.createStatusBarItem(vscode.StatusBarAlignment.Left, 1000);
  item.command = "arrudeia.gravar";
  item.text = "$(zap) Gravar na placa";
  item.tooltip = "Compila e grava o ArrudeiaOS na JC3636F118";
  item.show();
  context.subscriptions.push(item);

  context.subscriptions.push(
    vscode.commands.registerCommand("arrudeia.gravar", async () => {
      const root = workspaceRoot();
      if (!root) {
        vscode.window.showErrorMessage("Abra a pasta do repositório ArrudeiaOS.");
        return;
      }

      const script = path.join(root, "scripts", "flash-arrudeia-os.sh");
      if (!fs.existsSync(script)) {
        vscode.window.showErrorMessage("Não achei scripts/flash-arrudeia-os.sh neste repositório.");
        return;
      }

      const choice = await vscode.window.showWarningMessage(
        "Gravar o ArrudeiaOS na placa? Isso substitui o firmware atual da JC3636F118.",
        { modal: true },
        "Gravar"
      );
      if (choice !== "Gravar") {
        return;
      }

      const terminal = vscode.window.createTerminal({
        name: "Gravar ArrudeiaOS",
        cwd: root,
      });
      terminal.show();
      terminal.sendText(`bash "${script}" --yes`);
    })
  );
}

function deactivate() {}

module.exports = { activate, deactivate };
