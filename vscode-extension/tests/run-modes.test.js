const assert = require("assert");
const { EventEmitter } = require("events");
const Module = require("module");
const path = require("path");

const registered = new Map();
const terminals = [];
const errors = [];
const spawned = [];
const outputs = new Map();
let closeTerminalHandler = null;
let spawnFailure = false;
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
  fileName: path.resolve(__dirname, "..", "main.jls"),
  save: async () => true,
};

const disposable = () => ({ dispose() {} });
const vscode = {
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
    getConfiguration: () => ({ get: () => "jls.exe" }),
    getWorkspaceFolder: () => ({
      uri: { fsPath: path.resolve(__dirname, "..") },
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
            child.stdout.emit("data", Buffer.from("oi\n"));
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
  const extension = require("../extension");
  const context = { subscriptions: [] };
  extension.activate(context);

  assert(registered.has("jls.executar"));
  assert(registered.has("jls.executarIA"));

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
  document.fileName = path.resolve(__dirname, "fixtures", "device-error.jls");
  await registered.get("jls.executar")();
  assert(outputs.get("JLScript").text.includes("JL701"));
  assert(outputs.get("JLScript").text.includes("Execução finalizada com erro"));
  assert(!outputs.get("JLScript").text.includes("Execução concluída."));
  spawnFailure = false;
  document.fileName = path.resolve(__dirname, "..", "main.jls");

  await registered.get("jls.executarIA")();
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
    "--run",
    document.fileName,
  ]);
  assert.equal(
    spawned.length,
    2,
    "JLS AI execution belongs to the persistent CLI process",
  );

  await registered.get("jls.executarIA")();
  assert.equal(terminals.length, 1, "JLS AI must reuse the same terminal");
  assert.deepEqual(terminals[0].sent, [
    `.run "${document.fileName.replace(/\\/g, "/")}"`,
  ]);

  const count = terminals.length;
  document.languageId = "plaintext";
  document.fileName = path.resolve(__dirname, "fixture.txt");
  await registered.get("jls.executar")();
  await registered.get("jls.executarIA")();
  assert.equal(terminals.length, count);
  assert.equal(errors.length, 2);

  assert.equal(typeof closeTerminalHandler, "function");
  console.log(
    "run-modes: JLScript Output and persistent JLS AI terminal validated",
  );
}

main().catch((error) => {
  console.error(error);
  process.exitCode = 1;
});
