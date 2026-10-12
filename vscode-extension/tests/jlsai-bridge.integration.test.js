const assert = require("assert");
const fs = require("fs");
const os = require("os");
const path = require("path");
const { JLSAIBridge, loadJlsAiSettings } = require("../execution/jlsai-bridge");

function resolveTestExecutable() {
  const executableName = process.platform === "win32" ? "jls.exe" : "jls";
  const candidates = [
    process.env.JLS_EXECUTABLE,
    process.env.JLS_TEST_EXE,
    path.join(process.env.LOCALAPPDATA || "", "Programs", "JLScript", "bin", executableName),
    path.resolve(__dirname, "..", "..", "build", executableName),
    path.join(process.env.LOCALAPPDATA || "", "JLScript", executableName),
  ].filter(Boolean);
  const executable = candidates.find((candidate) => fs.existsSync(candidate));
  if (!executable) {
    throw new Error(`jls executable not found; checked: ${candidates.join(", ")}`);
  }
  return executable;
}

const executable = resolveTestExecutable();

function outputChannel() {
  return {
    text: "",
    clear() { this.text = ""; },
    show() {},
    append(value) { this.text += value; },
    appendLine(value = "") { this.text += `${value}\n`; },
  };
}

function editorFor(file) {
  return {
    selection: { isEmpty: true, active: { line: 0, character: 0 } },
    document: {
      fileName: file,
      languageId: "jlscript",
      uri: { fsPath: file },
      getText: () => fs.readFileSync(file, "utf8"),
    },
  };
}

const vscode = {
  workspace: {
    getWorkspaceFolder: () => ({ uri: { fsPath: path.resolve(__dirname, "..") } }),
  },
  languages: { getDiagnostics: () => [] },
  window: {
    showErrorMessage() {},
    showInformationMessage() {},
  },
};

const defaultSettings = {
  agentEnabled: true,
  watch: true,
  aiDiagnostics: true,
  nativeDiagnostics: true,
  autoExplain: false,
  suggestions: true,
  notifications: false,
  debug: false,
};

async function execute(name, overrides = {}) {
  const file = path.join(__dirname, "fixtures", name);
  const output = outputChannel();
  const bridge = new JLSAIBridge(vscode, () => executable, output, {
    settingsProvider: () => ({ ...defaultSettings, ...overrides }),
  });
  const result = await bridge.execute(editorFor(file));
  return { output: output.text, result, bridge };
}

async function main() {
  const fixture = path.resolve(__dirname, "../../artifacts/ai-settings", `node-${require("crypto").randomUUID()}`);
  fs.mkdirSync(fixture, { recursive: true });
  const globalConfig = path.join(fixture, "global.txt");
  const legacyConfig = path.join(fixture, "legacy.txt");
  fs.writeFileSync(globalConfig, "aiDebug=1\naiWatch=1\n", "utf8");
  fs.writeFileSync(legacyConfig, "aiDebug=0\n", "utf8");
  const previousGlobal = process.env.JLS_CONFIG_PATH;
  const previousLegacy = process.env.JLS_AI_SETTINGS_PATH;
  try {
    process.env.JLS_CONFIG_PATH = globalConfig;
    process.env.JLS_AI_SETTINGS_PATH = legacyConfig;
    const loaded = loadJlsAiSettings();
    assert.equal(loaded.debug, true, "native/Python/editor must choose the same global settings path");
    assert.equal(loaded.watch, false, "a legacy flag cannot create a native watcher or consent");
  } finally {
    if (previousGlobal === undefined) delete process.env.JLS_CONFIG_PATH;
    else process.env.JLS_CONFIG_PATH = previousGlobal;
    if (previousLegacy === undefined) delete process.env.JLS_AI_SETTINGS_PATH;
    else process.env.JLS_AI_SETTINGS_PATH = previousLegacy;
  }
  const hello = await execute("hello.jls");
  assert.equal(hello.result.exitCode, 0);
  assert(hello.output.includes("oi"));
  assert(hello.output.includes("Execução concluída."));
  assert.deepEqual(hello.result.events.map((event) => event.type), [
    "FILE_EXECUTION_STARTED", "FILE_EXECUTION_FINISHED",
  ]);

  const variable = await execute("variable.jls");
  assert.equal(variable.result.exitCode, 0);
  assert(variable.output.includes("Lucas"));

  const debug = await execute("hello.jls", { debug: true });
  assert(debug.output.includes("[debug] VSCode command triggered: jls.executarIA"));
  assert(debug.output.includes("[debug] resolved executable:"));
  assert(debug.output.includes("[debug] runtime result:"));

  const failure = await execute("error.jls");
  assert.equal(failure.result.failed, true);
  assert(failure.result.diagnosticCodes.includes("JL003"));
  assert(failure.result.events.some((event) => event.type === "RUNTIME_ERROR"));
  assert(failure.result.context.file.endsWith("error.jls"));
  assert(failure.output.includes("JLS AI:"));

  const nativeOnly = await execute("error.jls", { aiDiagnostics: false });
  assert(nativeOnly.output.includes("JL003"));
  assert(!nativeOnly.output.includes("\nJLS AI:\n"));

  console.log(JSON.stringify({
    executable,
    hello: hello.output,
    variable: variable.output,
    error: failure.output,
    errorEvents: failure.result.events,
  }, null, 2));
}

main().catch((error) => {
  console.error(error);
  process.exitCode = 1;
});
