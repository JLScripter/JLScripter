require("../../vscode-extension-tools/core-api").connect({version:1,...require("../../vscode-extension/execution/process-result")});
const assert = require("assert");
const fs = require("fs");
const os = require("os");
const path = require("path");
const http = require("http");
const { JLSAIBridge, loadJlsAiSettings } = require("../../vscode-extension-tools/execution/jlsai-bridge");

function resolveTestExecutable() {
  const executableName = process.platform === "win32" ? "jls.exe" : "jls";
  const candidates = [
    process.env.JLS_EXECUTABLE,
    process.env.JLS_TEST_EXE,
    path.join(process.env.LOCALAPPDATA || "", "Programs", "JLScript", "bin", executableName),
    path.resolve(__dirname, "../../build", executableName),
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
    getWorkspaceFolder: () => ({ uri: { fsPath: path.resolve(__dirname, "../../vscode-extension") } }),
  },
  languages: { getDiagnostics: () => [] },
  window: {
    showErrorMessage() {},
    showInformationMessage() {},
      async showWarningMessage() { return "Enviar"; },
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

async function isolatedMain() {
  // The bridge is real; only its HTTP upstream is controlled. Regression
  // tests must never read a personal .env or upload source to a real provider.
  const directory = fs.mkdtempSync(path.join(os.tmpdir(), "jls-bridge-test-"));
  const hook = path.join(directory, "hook");
  fs.mkdirSync(hook);
  fs.writeFileSync(path.join(hook, "sitecustomize.py"), `import os, sys
sys.path.insert(0, os.environ['JLS_BRIDGE_TEST_ROOT'])
from urllib.parse import urlsplit
from JLS_AI.providers.http_chat import HTTPChatProvider
original = HTTPChatProvider.__init__
def controlled(self, base_url, *args, **kwargs):
    original(self, base_url, *args, **kwargs)
    self.url = urlsplit(os.environ['JLS_BRIDGE_TEST_HTTP'])
HTTPChatProvider.__init__ = controlled
`, "utf8");
  const envFile = path.join(directory, ".env");
  fs.writeFileSync(envFile, "JLS_AI_PRIMARY_MODEL=fixture\nJLS_AI_PRIMARY_API_KEY=test-not-personal\nJLS_AI_SECONDARY_API_KEY=\n", "utf8");
  let requests = 0;
  const server = http.createServer((request, response) => {
    request.resume();
    request.on("end", () => {
      requests++;
      response.setHeader("content-type", "application/x-ndjson");
      response.end(JSON.stringify({ message: { role: "assistant", content: "JL003: confira as aspas do texto JLScript." }, done: true }) + "\n");
    });
  });
  await new Promise((resolve, reject) => { server.once("error", reject); server.listen(0, "127.0.0.1", resolve); });
  const root = path.resolve(__dirname, "../..");
  const overrides = {
    JLS_AI_PATH: path.join(root, "JLS_AI", "main.py"), JLS_AI_ENV_FILE: envFile,
    JLS_CONFIG_PATH: path.join(directory, "settings.txt"), OLLAMA_API_KEY: "test-not-personal",
    PYTHONPATH: hook, PYTHONDONTWRITEBYTECODE: "1", JLS_BRIDGE_TEST_ROOT: root,
    JLS_BRIDGE_TEST_HTTP: `http://127.0.0.1:${server.address().port}`,
  };
  const previous = Object.fromEntries(Object.keys(overrides).map((name) => [name, process.env[name]]));
  Object.assign(process.env, overrides);
  try { await main(); assert(requests > 0, "Real native bridge must contact the loopback fixture"); }
  finally {
    for (const [name, value] of Object.entries(previous)) {
      if (value === undefined) delete process.env[name]; else process.env[name] = value;
    }
    await new Promise((resolve) => server.close(resolve));
    const resolved = fs.realpathSync(directory);
    const temporaryRoot = fs.realpathSync(os.tmpdir());
    assert.equal(path.dirname(resolved), temporaryRoot);
    assert(path.basename(resolved).startsWith("jls-bridge-test-"));
    fs.rmSync(resolved, { recursive: true, force: true });
  }
}
isolatedMain().catch((error) => { console.error(error); process.exitCode = 1; });
