const assert = require("assert");
const { EventEmitter } = require("events");
const Module = require("module");
const path = require("path");
const withTools = process.env.JLS_TEST_TOOLS === "1";
const registered = new Map();
const terminals = [];
const errors = [];
const spawned = [];
const outputs = new Map();
const normalTasks = [];
const taskEvents = new EventEmitter();
let source = 'mostrar("oi")';
let closeTerminalHandler = null;
let spawnFailure = false;
let runMode;
let outputText = "oi\n";
function outputChannel(name) {
  const output = {
    name,
    text: "",
    clear() {
      this.text = "";
    },
    show() {},
    append(value) {
      this.text += value;
    },
    appendLine(value = "") {
      this.text += `${value}\n`;
    },
    dispose() {},
  };
  outputs.set(name, output);
  return output;
}
const document = {
  languageId: "jlscript",
  isUntitled: false,
  isDirty: false,
  fileName: path.resolve(__dirname, "../../vscode-extension/main.jls"),
  save: async () => true,
  getText: () => source,
};

const disposable = () => ({ dispose() {} });
const vscode = {
  Task: class {
    constructor(definition, scope, name, source, execution, problemMatchers) {
      Object.assign(this, { definition, scope, name, source, execution, problemMatchers });
    }
  },
  ProcessExecution: class {
    constructor(process, args, options) { Object.assign(this, { process, args, options }); }
  },
  TaskScope: { Global: 1, Workspace: 2 }, TaskRevealKind: { Always: 1 }, TaskPanelKind: { Dedicated: 2 },
  tasks: {
    onDidEndTask(handler) {
      taskEvents.on("end", handler);
      return { dispose() { taskEvents.off("end", handler); } };
    },
    async executeTask(task) {
      const running = { task, terminated: false, terminate() {
        this.terminated = true;
        taskEvents.emit("end", { execution: this });
      } };
      normalTasks.push(running);
      return running;
    },
  },
  commands: {
    registerCommand(id, handler) {
      assert(!registered.has(id), `command registered twice: ${id}`);
      registered.set(id, handler);
      return disposable();
    },
    executeCommand: async (id) => registered.get(id)?.(),
  },
  window: {
    activeTextEditor: { document },
    showErrorMessage(message) {
      errors.push(message);
    },
    showWarningMessage() {},
    showInformationMessage() {},
    createOutputChannel(name) {
      return outputChannel(name);
    },
    createTerminal(options) {
      const terminal = {
        options,
        sent: [],
        processId: Promise.resolve(1234),
        show() {},
        sendText(text) {
          this.sent.push(text);
        },
      };
      terminals.push(terminal);
      return terminal;
    },
    onDidCloseTerminal(handler) {
      closeTerminalHandler = handler;
      return disposable();
    },
  },
  workspace: {
    getConfiguration: () => ({ get: (key, fallback) => key === "runMode" ? (runMode ?? fallback) : key === "compilerPath" ? "jls.exe" : fallback }),
    getWorkspaceFolder: () => ({
      uri: { fsPath: path.resolve(__dirname, "../../vscode-extension") },
    }),
    onDidChangeTextDocument: () => disposable(),
    onDidCloseTextDocument: () => disposable(),
    onDidOpenTextDocument: () => disposable(),
  },
  languages: {
    getDiagnostics: () => [],
    registerCompletionItemProvider: () => disposable(),
    registerHoverProvider: () => disposable(),
    createDiagnosticCollection: () => ({ ...disposable(), set() {} }),
  },
  CompletionItemKind: {},
};

const originalLoad = Module._load;
Module._load = function (request, parent, isMain) {
  if (request === "vscode") return vscode;
  if (request === "child_process") {
    return {
      spawn(executable, args, options) {
        spawned.push({ executable, args, options });
        const child = new EventEmitter();
        child.stdout = new EventEmitter();
        child.stderr = new EventEmitter();
        process.nextTick(() => {
          if (spawnFailure) {
            child.stderr.emit(
              "data",
              Buffer.from("✗ JL701 — conexão indisponível\n"),
            );
            child.emit("close", 1);
          } else {
            child.stdout.emit("data", Buffer.from(outputText));
            child.emit("close", 0);
          }
        });
        return child;
      },
    };
  }
  return originalLoad.call(this, request, parent, isMain);
};

async function main() {
  const extension = require("../../vscode-extension/extension");
  const context = { subscriptions: [] };
  const coreApi=extension.activate(context);
  for (const name of ["ajuda", "executar", "parar", "build", "check", "preview", "previewWasm", "distWasm"])
    assert(registered.has("jls." + name));
  vscode.extensions={getExtension:()=>({activate:async()=>coreApi})};
  if (withTools) await require("../../vscode-extension-tools/extension").activate({subscriptions:[]});

  assert(registered.has("jls.executar"));
  assert.equal(registered.has("jls.executarIA"),withTools);

  await registered.get("jls.executar")();
  assert.equal(
    terminals.length,
    0,
    "normal execution must not create a terminal",
  );
  assert.deepEqual(spawned[0].args, ["--no-color", "run", document.fileName]);
  assert(outputs.get("JLScript").text.includes("[ JLScript ]"));
  assert(outputs.get("JLScript").text.includes("oi"));
  assert(outputs.get("JLScript").text.includes("Execução concluída."));

  spawnFailure = true;
  document.fileName = path.resolve(__dirname, "fixtures/device-error.jls");
  await registered.get("jls.executar")();
  assert(outputs.get("JLScript").text.includes("JL701"));
  assert(outputs.get("JLScript").text.includes("Execução finalizada com erro"));
  assert(!outputs.get("JLScript").text.includes("Execução concluída."));
  spawnFailure = false;
  document.fileName = path.resolve(__dirname, "../../vscode-extension/main.jls");

  source = 'va nome = chat("Nome: ")\nmostrar(nome)';
  const interactive = await registered.get("jls.executar")();
  assert.equal(interactive.mode, "terminal");
  assert.equal(normalTasks.length, 1);
  assert.deepEqual(normalTasks[0].task.execution.args, ["run", document.fileName]);
  assert.equal(normalTasks[0].task.presentationOptions.close, false);
  assert.equal(normalTasks[0].task.presentationOptions.focus, true);
  assert.equal(normalTasks[0].task.execution.options.env.JLS_EDITOR_INPUT_TOKEN, "");
  assert.equal(spawned.length, 2, "terminal mode must not run the program in Output too");
  source = "import #cli as commands\nlet app = commands.create(\"exemplo\")\napp.run()";
  await registered.get("jls.executar")();
  assert(normalTasks[0].terminated, "a new normal run must terminate the previous one");
  assert.equal(normalTasks.length, 2);
  await registered.get("jls.parar")();
  assert(normalTasks[1].terminated);
  source = 'import [#ui, #style]\nva app = ui.window()\napp.open()';
  const gui = await registered.get("jls.executar")();
  assert.equal(gui.mode, "terminal", "native UI must not be started with windowsHide in Output");
  assert.equal(normalTasks.length, 3);
  assert.equal(spawned.length, 2, "UI must not use the hidden Output child process");
  await registered.get("jls.parar")();
  assert(normalTasks[2].terminated);

  if (withTools) {
  if (withTools) await registered.get("jls.executarIA")();
  assert.equal(
    terminals.length,
    1,
    "JLS AI must create its persistent terminal",
  );
  assert.equal(terminals[0].options.name, "JLSAI");
  assert.equal(
    path.basename(terminals[0].options.shellPath).toLowerCase(),
    "jls.exe",
  );
  assert.deepEqual(terminals[0].options.shellArgs, [
    "ai",
    "terminal",
    document.fileName,
  ]);
  assert.equal(
    spawned.length,
    2,
    "JLS AI execution belongs to the persistent CLI process",
  );

  if (withTools) await registered.get("jls.executarIA")();
  assert.equal(terminals.length, 1, "JLS AI must reuse the same terminal");
  assert.deepEqual(terminals[0].sent, [
    `.run "${document.fileName.replace(/\\/g, "/")}"`,
  ]);

  }
  const count = terminals.length;
  document.languageId = "plaintext";
  document.fileName = path.resolve(__dirname, "fixture.txt");
  await registered.get("jls.executar")();
  if (withTools) await registered.get("jls.executarIA")();
  assert.equal(terminals.length, count);
  assert.equal(errors.length, withTools ? 2 : 1);

  source = 'mostrar("oi")';
  document.isDirty = true;
  document.languageId = "jls";
  document.fileName = path.resolve(__dirname, "../../vscode-extension/main.jls");
  document.save = async () => false;
  const before = spawned.length;
  await registered.get("jls.executar")();
  if (withTools) await registered.get("jls.executarIA")();
  assert.equal(spawned.length, before, "failed saves must not execute stale code");
  assert.equal(normalTasks.length, 3);
  document.isDirty = false;

  outputText = "JL003";
  source = 'mostrar("JL003")';
  const literal = await registered.get("jls.executar")();
  assert.equal(literal.failed, false, "an ordinary diagnostic-code string is not an error");
  assert(outputs.get("JLScript").text.includes("JL003\nExecução concluída."));
  assert.equal(spawned.at(-1).options.cwd, path.resolve(__dirname, "../../vscode-extension"));
  runMode = "terminal";
  const forced = await registered.get("jls.executar")();
  assert.equal(forced.mode, "terminal");
  assert.equal(normalTasks.at(-1).task.execution.options.cwd, path.resolve(__dirname, "../../vscode-extension"));
  await registered.get("jls.parar")();
  runMode = "auto";
  if (withTools) {
  let disposed = false;
  terminals[0].exitStatus = { code: 0 };
  terminals[0].dispose = () => { disposed = true; };
  if (withTools) await registered.get("jls.executarIA")();
  assert(disposed, "a dead AI process must not receive another .run");
  assert.equal(terminals.length, 2);

  }
  assert.equal(typeof closeTerminalHandler, "function");
  console.log(
    "run-modes: smart Output/terminal, normal stop/replacement, saved code and separate persistent JLS AI validated",
  );
}

main().catch((error) => {
  console.error(error);
  process.exitCode = 1;
});
