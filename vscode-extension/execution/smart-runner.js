const path = require("path");
const { JLScriptRunner } = require("./jls-runner");
const { selectExecution, executionDirectory } = require("./execution-policy");

class SmartJLScriptRunner {
  constructor(vscode, executableResolver, output, options = {}) {
    this.vscode = vscode;
    this.executableResolver = executableResolver;
    this.output = output;
    this.outputRunner = new JLScriptRunner(
      vscode,
      executableResolver,
      output,
      options,
    );
    this.selectExecution = options.selectExecution || selectExecution;
    this.activeTask = null;
    this.serial = 0;
    this.endedTasks = new WeakSet();
    this.waiters = new Map();
    this.stoppingTasks = new WeakMap();
    this.pendingTask = null;
    this.standaloneExecution = null;
    this.taskEndSubscription = vscode.tasks.onDidEndTask(({ execution }) => {
      this.endedTasks.add(execution);
      if (this.activeTask === execution) this.activeTask = null;
      this.waiters.get(execution)?.();
    });
    this.terminalCloseSubscription = vscode.window.onDidCloseTerminal?.(
      (terminal) => {
        const execution = this.standaloneExecution;
        if (execution?.terminal !== terminal) return;
        this.endedTasks.add(execution);
        if (this.activeTask === execution) this.activeTask = null;
        this.standaloneExecution = null;
        this.waiters.get(execution)?.();
      },
    );
  }

  stopTask(execution) {
    if (!execution || this.endedTasks.has(execution))
      return Promise.resolve(true);
    if (this.stoppingTasks.has(execution))
      return this.stoppingTasks.get(execution);
    let completed = false;
    const stopped = new Promise((resolve) => {
      const finish = (ended) => {
        completed = true;
        clearTimeout(timeout);
        this.waiters.delete(execution);
        this.stoppingTasks.delete(execution);
        resolve(ended);
      };
      const timeout = setTimeout(() => finish(false), 5000);
      this.waiters.set(execution, () => finish(true));
      try {
        execution.terminate();
      } catch (_) {
        finish(false);
      }
    });
    if (!completed) this.stoppingTasks.set(execution, stopped);
    return stopped;
  }

  stop() {
    this.serial++;
    this.outputRunner.dispose();
    // Keep the reference until VS Code confirms termination. A rapid rerun
    // must not overlap servers or interactive processes in the same terminal.
    const pending = this.pendingTask;
    return Promise.all([
      this.stopTask(this.activeTask),
      pending
        ? pending.then(
            (running) => this.stopTask(running),
            () => true,
          )
        : true,
    ]).then((results) => results.every(Boolean));
  }

  isRunning() {
    return Boolean(this.activeTask || this.pendingTask || this.outputRunner.activeChild);
  }

  dispose() {
    this.stop().finally(() => {
      this.taskEndSubscription.dispose();
      this.terminalCloseSubscription?.dispose();
    });
  }

  executeStandalone(document, decision, executable) {
    // ProcessExecution tasks cannot run in an empty window. A real integrated
    // shell provides stdin/TTY here and remains open after the runtime exits.
    // Escape only literal arguments, never interpolate source as a shell script.
    const quote = (value) =>
      "'" +
      value.replace(/'/g, process.platform === "win32" ? "''" : "'\\''") +
      "'";
    const command = `${process.platform === "win32" ? "& " : ""}${quote(executable)} 'run' ${quote(document.fileName)}`;
    const shell =
      process.platform === "win32"
        ? {
            shellPath: path.join(
              process.env.SystemRoot || "C:\\Windows",
              "System32",
              "WindowsPowerShell",
              "v1.0",
              "powershell.exe",
            ),
            shellArgs: [
              "-NoLogo",
              "-NoProfile",
              "-NoExit",
              "-EncodedCommand",
              Buffer.from(command, "utf16le").toString("base64"),
            ],
          }
        : {
            shellPath: "/bin/sh",
            shellArgs: ["-c", `${command}; exec /bin/sh -i`],
          };
    const terminal = this.vscode.window.createTerminal({
      name: "JLScript",
      cwd: executionDirectory(this.vscode, document),
      env: { JLS_EDITOR_INPUT_TOKEN: "" },
      ...shell,
    });
    const execution = {
      terminal,
      terminate() {
        terminal.dispose();
      },
    };
    this.standaloneExecution = this.activeTask = execution;
    terminal.show(false);
    return { ...decision, started: true, terminal };
  }

  async execute(document, options = {}) {
    const stopped = this.stop();
    const serial = this.serial;
    if (!(await stopped)) {
      this.vscode.window.showErrorMessage(
        "A execução JLS anterior ainda não encerrou. Pare-a no terminal antes de executar novamente.",
      );
      return { cancelled: true };
    }
    const decision = options.forceTerminal
      ? { mode: "terminal", reason: "terminal selecionado nas configurações", file: document.fileName }
      : await this.selectExecution(document);
    if (serial !== this.serial) return { ...decision, cancelled: true };
    if (decision.mode === "output") {
      const result = await this.outputRunner.execute(document);
      return { ...decision, ...result };
    }

    const vscode = this.vscode;
    const executable = this.executableResolver();
    this.output.clear();
    this.output.appendLine(`[ JLScript ] Terminal — ${decision.reason}`);
    if (
      !vscode.workspace.workspaceFolders?.length &&
      !vscode.workspace.getWorkspaceFolder?.(document.uri)
    ) {
      try {
        return this.executeStandalone(document, decision, executable);
      } catch (error) {
        vscode.window.showErrorMessage(
          `Não foi possível abrir o terminal JLScript: ${error.message}`,
        );
        return { ...decision, failed: true, error };
      }
    }
    // VS Code owns the real PTY and process lifecycle. No shell string, no
    // PowerShell quoting/injection, no transient popup, and no AI in this task.
    const execution = new vscode.ProcessExecution(
      executable,
      ["run", document.fileName],
      {
        cwd: executionDirectory(vscode, document),
        env: { JLS_EDITOR_INPUT_TOKEN: "" },
      },
    );
    const scope =
      vscode.workspace.getWorkspaceFolder?.(document.uri) ||
      vscode.TaskScope.Workspace;
    const task = new vscode.Task(
      { type: "process" },
      scope,
      "Executar JLS",
      "JLScript",
      execution,
      [],
    );
    task.detail = `${path.basename(document.fileName)} — ${decision.reason}`;
    task.presentationOptions = {
      reveal: vscode.TaskRevealKind.Always,
      panel: vscode.TaskPanelKind.Dedicated,
      focus: true,
      clear: true,
      echo: true,
      close: false,
      showReuseMessage: false,
    };
    const pending = (this.pendingTask = Promise.resolve().then(() =>
      vscode.tasks.executeTask(task),
    ));
    try {
      const running = await pending;
      if (serial !== this.serial) {
        await this.stopTask(running);
        return { ...decision, cancelled: true };
      }
      if (!this.endedTasks.has(running)) this.activeTask = running;
      return { ...decision, started: true, task: running };
    } catch (error) {
      this.output.appendLine(
        `Falha ao abrir a execução no terminal: ${error.message}`,
      );
      this.output.show(true);
      vscode.window.showErrorMessage(
        `Não foi possível executar JLScript no terminal: ${error.message}`,
      );
      return { ...decision, failed: true, error };
    } finally {
      if (this.pendingTask === pending) this.pendingTask = null;
    }
  }
}

module.exports = { SmartJLScriptRunner };
