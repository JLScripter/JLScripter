const assert = require("assert");
const { EventEmitter } = require("events");
const path = require("path");
const fs = require("fs");
const os = require("os");
const { JLShellManager, shellLaunch } = require("../../vscode-extension-tools/execution/jlshell-manager");
const { LocalBridgeHost } = require("../../vscode-extension-tools/execution/local-bridge");
const net = require("net");
const crypto = require("crypto");

async function managerTests() {
  const events = new EventEmitter(), terminals = [], bridges = [], errors = [], warnings = [], cleared = [];
  let trusted = true;
  const vscode = {
    TerminalProfile: class { constructor(options) { this.options = options; } },
    workspace: {
      get isTrusted() { return trusted; },
      getWorkspaceFolder: (uri) => { assert(uri,"VS Code requires a URI"); return { uri: { fsPath: path.resolve(__dirname, "../../vscode-extension") } }; },
      getConfiguration: () => ({ get: () => false }),
    },
    commands: { executeCommand(name) { cleared.push(name); } },
    window: {
      onDidCloseTerminal(handler) { events.on("close", handler); return { dispose() { events.off("close", handler); } }; },
      createTerminal(options) {
        const terminal = { options, show() {}, sendText() { throw new Error("Shell injection path must never be used"); } };
        terminals.push(terminal);
        return terminal;
      },
      showInformationMessage(message) { warnings.push(message); },
      showErrorMessage(message) { errors.push(message); },
    },
  };
  class Host extends EventEmitter {
    connected = true;
    async start() { return { JLS_BRIDGE_PIPE: "local-test", JLS_BRIDGE_TOKEN: "test" }; }
    async waitConnected() {}
    async waitReady() {}
    async request(op, fields) { this.last = { op, fields }; return { ok: true }; }
    dispose() { this.closed = true; }
  }
  const shell = new JLShellManager(vscode, () => "jls.exe", { appendLine() {} }, { globalState: { get() {}, update() {} } }, {
    bridgeFactory: () => { const host = new Host(); bridges.push(host); return host; },
  });
  const document = { fileName: path.resolve(__dirname, "../../vscode-extension/a\u00e7\u00e3o com espa\u00e7o $(literal).jls"), uri: {}, isDirty: true, save: async () => true };
  const [first, second] = await Promise.all([shell.open(document), shell.open(document)]);
  assert.strictEqual(first, second);
  assert.equal(terminals.length, 1, "rapid clicks must reuse the same startup");
  assert.deepEqual(terminals[0].options.shellArgs, shellLaunch("jls.exe").shellArgs);
  const profile=await shell.profile();
  assert.deepEqual(profile.options.shellArgs, shellLaunch("jls.exe").shellArgs);
  assert(profile.options.env.JLS_BRIDGE_PIPE);
  vscode.window.activeTerminal=first.terminal;
  bridges[0].emit("clearScreen");
  assert.deepEqual(cleared,["workbench.action.terminal.clear"]);
  vscode.window.activeTerminal={name:"Outra aba"};
  bridges[0].emit("clearScreen");
  assert.equal(cleared.length,1,"background shells must not erase the active terminal");
  const profileTerminal={creationOptions:profile.options};
  vscode.window.terminals=[profileTerminal];
  vscode.window.activeTerminal=profileTerminal;
  bridges[1].emit("clearScreen");
  assert.equal(cleared.length,2,"profiles must also clear the frontend through their own bridge");
  if (process.platform === "win32") {
    assert(terminals[0].options.shellArgs.includes("-NoExit"));
    const literal = "C:\\ação $(literal)\\it's & safe\\jls.exe";
    const command = Buffer.from(shellLaunch(literal).shellArgs.at(-1), "base64").toString("utf16le");
    assert(command.startsWith("& 'C:\\ação $(literal)\\it''s & safe\\jls.exe' 'repl';"));
  }
  assert(!terminals[0].options.shellArgs.includes("--no-color"));
  const executed = await shell.run(document);
  await executed.completion;
  assert.equal(bridges[0].last.op, "runFile");
  assert.equal(bridges[0].last.fields.path, document.fileName);
  assert.equal(warnings.length, 1, "disabled scroll following produces one optional settings notice");
  first.running = true;
  assert(await shell.stop());
  assert.equal(bridges[0].last.op, "stop");
  bridges[0].emit("disconnected");
  assert(bridges[0].closed, "exited REPL retires its bridge while the terminal stays open");
  await shell.open(document);
  assert.equal(terminals.length, 2, "exited REPLs are recreated without closing the parent terminal");
  events.emit("close", terminals[0]);
  assert.equal(shell.sessions.size, 1, "closing a retired terminal must preserve the new REPL");
  trusted = false;
  await assert.rejects(shell.run(document), /workspace/i);
  assert.equal(terminals.length, 2, "untrusted workspaces cannot launch processes");
  trusted = true;
  await assert.rejects(shell.run({ ...document, save: async () => false }), /salvar/i);
  shell.dispose();
  assert(bridges.every((host) => host.closed));
  assert.equal(errors.length, 0);
}

async function bridgeTests() {
  const host = new LocalBridgeHost(path.resolve(__dirname, "../../vscode-extension"), () => true);
  await host.start();
  const socket = net.connect(host.endpoint);
  await new Promise((resolve) => socket.once("connect", resolve));
  let pending = "";
  socket.on("data", (chunk) => {
    pending += chunk.toString("utf8");
    let end;
    while ((end = pending.indexOf("\n")) !== -1) {
      const message = JSON.parse(pending.slice(0, end));
      pending = pending.slice(end + 1);
      if (message.type === "hello") socket.write(JSON.stringify({ protocolVersion: 1, type: "event", event: "connected" }) + "\n");
      if (message.type === "request") socket.write(JSON.stringify({ protocolVersion: 1, type: "response", id: message.id, ok: true }) + "\n");
    }
  });
  const connected = host.waitConnected(1000);
  const hello = JSON.stringify({ protocolVersion: 1, type: "hello", token: host.token,
    sessionId: "test-session", capabilities: ["runFile", "stop", "status"] }) + "\n";
  socket.write(hello.slice(0, 24));
  socket.write(hello.slice(24));
  await connected;
  const clear=new Promise(resolve=>host.once("clearScreen",resolve));
  socket.write(JSON.stringify({protocolVersion:1,type:"event",event:"clearScreen"})+"\n");
  await clear;
  assert((await host.request("status")).ok);
  await assert.rejects(host.request("shell"), /indisponível/);
  socket.destroy();
  host.dispose();

  const rejectHost = new LocalBridgeHost(path.resolve(__dirname, "../../vscode-extension"), () => true);
  await rejectHost.start();
  const attacker = net.connect(rejectHost.endpoint);
  await new Promise((resolve) => attacker.once("connect", resolve));
  const closed = new Promise((resolve) => attacker.once("close", resolve));
  attacker.write(JSON.stringify({ protocolVersion: 1, type: "hello", token: crypto.randomBytes(32).toString("hex"), sessionId: "bad", capabilities: ["runFile"] }) + "\n");
  await closed;
  assert(!rejectHost.connected, "wrong capability token never authenticates");
  rejectHost.dispose();
}

async function runtimeRefreshTests() {
  const directory = fs.mkdtempSync(path.join(os.tmpdir(), "jls-runtime-refresh-"));
  const executable = path.join(directory, "jls.exe");
  fs.writeFileSync(executable, "runtime-v1");
  const events = new EventEmitter(), terminals = [], hosts = [], prompts = [];
  const vscode = {
    TerminalProfile: class { constructor(options) { this.options = options; } },
    workspace: {
      isTrusted: true,
      workspaceFolders: [{ uri: { fsPath: directory } }],
      getWorkspaceFolder: () => ({ uri: { fsPath: directory } }),
      getConfiguration: () => ({ get: () => true }),
    },
    commands: { executeCommand() {} },
    window: {
      activeTerminal: null,
      createStatusBarItem: () => ({ show() {}, dispose() {} }),
      onDidCloseTerminal(handler) { events.on("close", handler); return { dispose() { events.off("close", handler); } }; },
      onDidOpenTerminal(handler) { events.on("open", handler); return { dispose() { events.off("open", handler); } }; },
      createTerminal(options) {
        const terminal = { options, show() {}, dispose() { events.emit("close", terminal); } };
        terminals.push(terminal);
        return terminal;
      },
      showWarningMessage: async (message, action) => { prompts.push({ message, action }); return action; },
      showInformationMessage: async () => undefined,
      showErrorMessage: async (message) => { throw new Error(message); },
    },
  };
  class Host extends EventEmitter {
    connected = true;
    async start() { return { JLS_BRIDGE_PIPE: `refresh-${hosts.length}`, JLS_BRIDGE_TOKEN: "test" }; }
    async waitConnected() {}
    async waitReady() {}
    async request(op, fields) { this.last = { op, fields }; return { ok: true }; }
    dispose() { this.closed = true; }
  }
  const shell = new JLShellManager(vscode, () => executable, { appendLine() {} }, {}, {
    bridgeFactory: () => { const host = new Host(); hosts.push(host); return host; },
  });
  const document = { fileName: path.join(directory, "app.jls"), uri: {}, isDirty: false, save: async () => true };
  try {
    const initialRun = await shell.run(document);
    await initialRun.completion;
    assert.equal(terminals.length, 1);
    const oldHost = hosts[0];
    const profile = await shell.profile();
    const openedProfile = { creationOptions: profile.options, dispose() { this.closed = true; events.emit("close", this); } };
    events.emit("open", openedProfile);
    fs.writeFileSync(executable, "runtime-version-two");
    await new Promise((resolve) => setTimeout(resolve, 2100));
    assert(openedProfile.closed, "an active terminal profile warns and offers a controlled close after runtime updates");
    const restarted = await shell.run(document);
    await restarted.completion;
    assert.equal(restarted.requested, true);
    assert.equal(terminals.length, 2, "updated executable prompts for and performs a controlled JLShell restart");
    assert(oldHost.closed, "the old local bridge is retired with its shell session");
    assert.equal(hosts.at(-1).last.op, "runFile", "the requested file runs in the refreshed runtime session");
    assert.equal(prompts.length, 2);
    assert(prompts.every((prompt) => /runtime.*atualizado/i.test(prompt.message)));
  } finally {
    shell.dispose();
    fs.rmSync(directory, { recursive: true, force: true });
  }
}

(async () => {
  await managerTests();
  await bridgeTests();
  await runtimeRefreshTests();
  console.log("JLShell manager/pipe: reuse, trust, Unicode paths, stop, update/restart lifecycle, handshake and wrong-token checks PASS");
})().catch((error) => { console.error(error); process.exitCode = 1; });
