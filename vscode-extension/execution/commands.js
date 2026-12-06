const fs = require("fs");
const path = require("path");
const { SmartJLScriptRunner } = require("./smart-runner");
const { executionDirectory } = require("./execution-policy");

function trustedWorkspace(vscode) {
  if (vscode.workspace.isTrusted !== false) return true;
  vscode.window.showWarningMessage("Autorize este workspace no VS Code para executar JLScript.");
  return false;
}

async function prepareDocument(vscode, resolveInterpreter) {
  if (!trustedWorkspace(vscode)) return null;
  const document = vscode.window.activeTextEditor?.document;
  if (!document) {
    vscode.window.showErrorMessage("Abra um arquivo .jls para executar.");
    return null;
  }
  if (!["jls", "jlscript"].includes(document.languageId) && path.extname(document.fileName).toLowerCase() !== ".jls") {
    vscode.window.showErrorMessage("Este comando só executa arquivos .jls.");
    return null;
  }
  if (document.isUntitled) {
    vscode.window.showErrorMessage("Salve o arquivo antes de executar.");
    return null;
  }
  if (document.isDirty && !await document.save()) {
    vscode.window.showErrorMessage("Não foi possível salvar o arquivo antes da execução.");
    return null;
  }
  const executable = resolveInterpreter();
  if (path.isAbsolute(executable) && !fs.existsSync(executable)) {
    vscode.window.showErrorMessage(`Interpretador não encontrado: ${executable}`);
    return null;
  }
  return document;
}

const projectCommands = {
  "jls.preview": ["Preview Studio", ["preview"], true],
  "jls.previewWasm": ["Preview da distribuição WASM", ["preview", "--wasm"], false],
  "jls.build": ["Compilar JLScript", ["build"], true],
  "jls.dist": ["Gerar distribuição web", ["dist"], true],
  "jls.distWasm": ["Gerar distribuição WASM", ["dist"], true, ["--target", "wasm"]],
  "jls.distPwa": ["Gerar distribuição WASM / PWA", ["dist"], true, ["--target", "wasm", "--pwa"]],
  "jls.disc": ["Empacotar aplicativo Windows", ["disc"], true, ["--target", "windows-x64"]],
  "jls.test": ["Executar testes do projeto", ["test"], false],
  "jls.dependencies": ["Listar dependências instaladas", ["list"], false],
  "jls.check": ["Verificar arquivo", ["check"], true],
};

function projectTask(vscode, resolveInterpreter, document, title, args, type = "jls-project") {
  const folder = vscode.workspace.getWorkspaceFolder?.(document.uri);
  const cwd = executionDirectory(vscode, document, folder);
  const execution = new vscode.ProcessExecution(resolveInterpreter(), args, { cwd });
  const task = new vscode.Task({ type }, folder || vscode.TaskScope.Global, title, "JLScript", execution);
  return vscode.tasks.executeTask(task);
}

function register(vscode, context, resolveInterpreter) {
  const output = vscode.window.createOutputChannel("JLScript");
  const runner = new SmartJLScriptRunner(vscode, resolveInterpreter, output);
  context.subscriptions.push(output, runner);
  for (const [id, [title, args, takesFile, flags = []]] of Object.entries(projectCommands)) {
    context.subscriptions.push(vscode.commands.registerCommand(id, async () => {
      try {
        const document = await prepareDocument(vscode, resolveInterpreter);
        if (!document || document.uri.scheme !== "file") return;
        return await projectTask(vscode, resolveInterpreter, document, title,
          takesFile ? [...args, document.uri.fsPath, ...flags] : args);
      } catch (error) {
        vscode.window.showErrorMessage(error.message);
      }
    }));
  }
  context.subscriptions.push(vscode.commands.registerCommand("jls.executar", async () => {
    try {
      const document = await prepareDocument(vscode, resolveInterpreter);
      if (!document) return;
      const mode = vscode.workspace.getConfiguration("jlscript").get("runMode", "auto");
      return await runner.execute(document, { forceTerminal: mode === "terminal" });
    } catch (error) {
      vscode.window.showErrorMessage(error.message);
      return { failed: true };
    }
  }));
  context.subscriptions.push(vscode.commands.registerCommand("jls.parar", async () => {
    let runnerStopped = false;
    let shellStopped = false;
    const tasks = (vscode.tasks?.taskExecutions || []).filter(execution =>
      ["jls-project", "jlb"].includes(execution.task.definition.type));
    for (const execution of tasks) execution.terminate();

    try {
      runnerStopped = (await runner.stop()) === true;
    } catch (error) {
      output.appendLine(`[Runner] ${error.message}`);
    }

    try {
      const tools = vscode.extensions.getExtension("eohlczin.jlscript-tools");

      if (tools?.isActive) {
        const commands = await vscode.commands.getCommands(true);

        if (commands.includes("jls.tools.parar")) {
          shellStopped = (
            await vscode.commands.executeCommand("jls.tools.parar")
          ) === true;
        }
      }
    } catch (error) {
      output.appendLine(`[JLShell] ${error.message}`);
    }

    const stopped = runnerStopped || shellStopped || Boolean(tasks.length);

    output.appendLine(
      stopped
        ? "Solicitacao de parada enviada."
        : "Nenhuma execucao confirmou a solicitacao de parada."
    );

    return stopped;
  }));
  context.subscriptions.push(vscode.commands.registerCommand("jls.ajuda", () =>
    vscode.commands.executeCommand("markdown.showPreview", vscode.Uri.file(path.join(context.extensionPath || path.dirname(__dirname), "README.md")))
  ));
}

module.exports = { register, prepareDocument, trustedWorkspace, projectTask };
