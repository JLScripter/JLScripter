const vscode = require("vscode");
const fs = require("fs");
const path = require("path");
const { JLShellManager } = require("./execution/jlshell-manager");
const { registerPowerShellClear } = require("./execution/powershell-clear");

function standaloneOptions(core, document) {
  const config = vscode.workspace.getConfiguration("jlscript", document?.uri);
  const name = process.platform === "win32" ? "jlshell.exe" : "jlshell";
  const runtime = core.resolveInterpreter();
  const configured = config.get("shellPath");
  const local = process.env.LOCALAPPDATA && path.join(process.env.LOCALAPPDATA, "Programs", "JLShell", "bin", name);
  const sibling = path.isAbsolute(runtime) && path.join(path.dirname(runtime), name);
  const shellPath = configured || [local, sibling].find(candidate => candidate && fs.existsSync(candidate)) || name;
  if (path.isAbsolute(shellPath) && !fs.existsSync(shellPath)) throw new Error("JLShell não encontrado: " + shellPath);
  const folder = document && vscode.workspace.getWorkspaceFolder?.(document.uri);
  return {
    name: "JLShell Independente",
    shellPath,
    cwd: folder?.uri.fsPath || (document?.uri.scheme === "file" ? path.dirname(document.fileName) : undefined),
    env: path.isAbsolute(runtime) && fs.existsSync(runtime) ? { JLS_EXECUTABLE: runtime } : undefined,
  };
}

async function activate(context) {
  const language = vscode.extensions.getExtension("EohLczin.jlscripter");
  if (!language) throw new Error("Instale JLScript Language para usar JLScript Tools.");
  const core = await language.activate();
  require("./core-api").connect(core);
  const copilot = require("./execution/ai-inline").register(vscode, context, core.resolveInterpreter);
  if (copilot) context.subscriptions.push(core.registerInlineAssistant(() => copilot.enabled()));

  const output = vscode.window.createOutputChannel("JLScript Tools");
  const shell = new JLShellManager(vscode, core.resolveInterpreter, output, context);
  context.subscriptions.push(output, shell, registerPowerShellClear(vscode, output));
  const shellAction = action => async () => {
    if (!core.trustedWorkspace()) return;
    try { return await action(vscode.window.activeTextEditor?.document); }
    catch (error) {
      output.appendLine("JLShell: " + error.message);
      vscode.window.showErrorMessage(error.message);
      return { failed: true, message: error.message };
    }
  };
  context.subscriptions.push(
    vscode.commands.registerCommand("jls.abrirJLShell", shellAction(document => shell.open(document))),
    vscode.commands.registerCommand("jls.abrirJLShellIndependente", shellAction(document => {
      const terminal = vscode.window.createTerminal(standaloneOptions(core, document));
      terminal.show(false);
      return terminal;
    })),
    vscode.commands.registerCommand("jls.executarNoJLShell", shellAction(document => shell.run(document))),
    vscode.commands.registerCommand("jls.tools.parar", shellAction(() => shell.stop())),
  );
  if (vscode.window.registerTerminalProfileProvider && vscode.TerminalProfile)
    context.subscriptions.push(
      vscode.window.registerTerminalProfileProvider("jls.shell", { provideTerminalProfile: () => shell.profile() }),
      vscode.window.registerTerminalProfileProvider("jls.shell.independent", {
        provideTerminalProfile: () => core.trustedWorkspace()
          ? new vscode.TerminalProfile(standaloneOptions(core, vscode.window.activeTextEditor?.document)) : undefined,
      }),
    );

  let aiTerminal;
  context.subscriptions.push(vscode.window.onDidCloseTerminal(terminal => {
    if (terminal === aiTerminal) aiTerminal = undefined;
  }));
  context.subscriptions.push(vscode.commands.registerCommand("jls.executarIA", async () => {
    const document = await core.prepareDocument();
    if (!document) return;
    if (aiTerminal?.exitStatus) { aiTerminal.dispose(); aiTerminal = undefined; }
    if (!aiTerminal) {
      aiTerminal = vscode.window.createTerminal({
        name: "JLSAI",
        cwd: vscode.workspace.getWorkspaceFolder?.(document.uri)?.uri.fsPath || path.dirname(document.fileName),
        shellPath: core.resolveInterpreter(),
        shellArgs: ["ai", "terminal", document.fileName],
      });
    } else {
      const file = document.fileName.replace(/\\/g, "/").replace(/"/g, '\\"');
      aiTerminal.sendText(`.run "${file}"`, true);
    }
    aiTerminal.show(false);
  }));
  context.subscriptions.push(vscode.commands.registerCommand("jls.acompanharIA", async () => {
    const document = await core.prepareDocument();
    if (!document) return;
    const terminal = vscode.window.createTerminal({
      name: "JLS AI ao vivo",
      cwd: vscode.workspace.getWorkspaceFolder?.(document.uri)?.uri.fsPath || path.dirname(document.fileName),
      shellPath: core.resolveInterpreter(),
      shellArgs: ["ai", "watch", document.fileName],
    });
    terminal.show(false);
  }));
}

function deactivate() {}
module.exports = { activate, deactivate };
