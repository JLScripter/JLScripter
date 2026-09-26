const path = require("path");
const { processResult } = require("./jlsai-bridge");

class JLScriptRunner {
  constructor(vscode, executableResolver, output, options = {}) {
    this.vscode = vscode;
    this.executableResolver = executableResolver;
    this.output = output;
    this.spawnProcess = options.spawnProcess;
    this.activeChild = null;
    this.runSerial = 0;
  }

  stopActiveRun() {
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
    this.output.clear();
    this.output.show(true);
    this.output.appendLine("[ JLScript ]");
    this.output.appendLine("");
    this.output.appendLine(`Executando ${path.basename(document.fileName)}...`);
    this.output.appendLine("");

    const result = await processResult(
      executable,
      args,
      { cwd: path.dirname(document.fileName), windowsHide: true },
      (text) => {
        if (runId === this.runSerial) this.output.append(text);
      },
      this.spawnProcess,
      (child) => {
        if (runId === this.runSerial) this.activeChild = child;
        else if (typeof child.kill === "function") child.kill();
      },
    );
    if (runId !== this.runSerial) return { ...result, cancelled: true };
    this.activeChild = null;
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

    const combined = `${result.stdout}\n${result.stderr}`;
    const diagnosticCodes = [...new Set(combined.match(/JL\d{3}/g) || [])];
    const failed = result.exitCode !== 0 || diagnosticCodes.length > 0;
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
