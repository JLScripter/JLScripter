const path = require("path");
const { randomBytes } = require("crypto");
const { processResult } = require("./process-result");
const { EditorInput } = require("./editor-input");
const { executionDirectory } = require("./execution-policy");

class JLScriptRunner {
  constructor(vscode, executableResolver, output, options = {}) {
    this.vscode = vscode;
    this.executableResolver = executableResolver;
    this.output = output;
    this.spawnProcess = options.spawnProcess;
    this.activeChild = null;
    this.editorInput = null;
    this.runSerial = 0;
  }

  stopActiveRun() {
    this.editorInput?.dispose();
    this.editorInput = null;
    const child = this.activeChild;
    this.activeChild = null;
    if (!child || child.exitCode !== null || child.killed) return;
    if (typeof child.kill === "function") child.kill();
  }

  dispose() {
    this.runSerial += 1;
    this.stopActiveRun();
  }

  async execute(document) {
    this.stopActiveRun();
    const runId = ++this.runSerial;
    const executable = this.executableResolver();
    const args = ["--no-color", "run", document.fileName];
    const inputToken = randomBytes(16).toString("hex");
    let editorInput = null;
    this.output.clear();
    this.output.show(true);
    this.output.appendLine("[ JLScript ]");
    this.output.appendLine("");
    this.output.appendLine(`Executando ${path.basename(document.fileName)}...`);
    this.output.appendLine("");

    const result = await processResult(
      executable,
      args,
      {
        cwd: executionDirectory(this.vscode, document),
        windowsHide: true,
        env: { ...process.env, JLS_EDITOR_INPUT_TOKEN: inputToken },
      },
      (text) => {
        if (runId === this.runSerial) this.output.append(text);
      },
      this.spawnProcess,
      (child) => {
        if (runId === this.runSerial) {
          this.activeChild = child;
          this.editorInput = editorInput = new EditorInput(
            this.vscode,
            child,
            inputToken,
            this.output,
            () => runId === this.runSerial,
          );
        } else if (typeof child.kill === "function") child.kill();
      },
      (text, stderr) => (editorInput ? editorInput.filter(text, stderr) : text),
    );
    if (runId !== this.runSerial) return { ...result, cancelled: true };
    this.activeChild = null;
    editorInput?.dispose();
    this.editorInput = null;
    if (result.error) {
      this.output.appendLine(
        `Falha ao iniciar o runtime JLScript: ${result.error.message}`,
      );
      this.output.appendLine(`Executável procurado: ${executable}`);
      this.vscode.window.showErrorMessage(
        `Não foi possível executar JLScript: ${result.error.message}`,
      );
      return { ...result, failed: true };
    }

    const combined = `${result.stdout}${result.stderr}`;
    const failed = result.exitCode !== 0;
    const diagnosticCodes = failed ? [...new Set(combined.match(/JL\d{3}/g) || [])] : [];
    if (combined && !combined.endsWith("\n")) this.output.appendLine("");
    this.output.appendLine(
      failed
        ? `Execução finalizada com erro${diagnosticCodes.length ? `: ${diagnosticCodes.join(", ")}` : ` (código ${result.exitCode})`}.`
        : "Execução concluída.",
    );
    return { ...result, failed, diagnosticCodes };
  }
}

module.exports = { JLScriptRunner };
