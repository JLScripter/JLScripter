const assert = require("assert");
const { registerPowerShellClear } = require("../../vscode-extension-tools/execution/powershell-clear");

(async () => {
  let listener, disposed = false, enabled = true;
  const commands = [], logs = [];
  const terminal = { name: "PowerShell", creationOptions: { shellPath: "powershell.exe" } };
  const vscode = {
    workspace: { getConfiguration: () => ({ get: () => enabled }) },
    window: {
      activeTerminal: terminal,
      onDidEndTerminalShellExecution(callback) { listener = callback; return { dispose() { disposed = true; } }; },
    },
    commands: { async executeCommand(name) { commands.push(name); } },
  };
  const registration = registerPowerShellClear(vscode, { appendLine: (message) => logs.push(message) });
  const event = (value, overrides = {}) => ({ terminal, exitCode: 0,
    execution: { commandLine: { value, isTrusted: true } }, ...overrides });
  for (const command of ["clear", " CLS ", "Clear-Host;"]) await listener(event(command));
  assert.deepEqual(commands, Array(3).fill("workbench.action.terminal.clear"));
  for (const command of ["clear; echo keep", "echo clear", "clear arquivo"]) await listener(event(command));
  await listener(event("clear", { exitCode: 1 }));
  await listener(event("clear", { terminal: { name: "PowerShell" } }));
  await listener(event("clear", { execution: { commandLine: { value: "clear", isTrusted: false } } }));
  terminal.name = "JLShell"; terminal.creationOptions.shellPath = "jls.exe";
  await listener(event("clear"));
  terminal.name = "PowerShell";
  enabled = false;
  await listener(event("clear"));
  assert.equal(commands.length, 3, "Only explicit successful clears in the active PowerShell qualify");
  assert.equal(logs.length, 3);
  registration.dispose();
  assert(disposed);
  registerPowerShellClear({ window: {} }, {}).dispose();
  console.log("PowerShell clear: active terminal, explicit command, trust, opt-out and lifecycle PASS");
})().catch((error) => { console.error(error); process.exitCode = 1; });
