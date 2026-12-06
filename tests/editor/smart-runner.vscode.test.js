// Run via --extensionTestsPath in an isolated real VS Code Extension Host.
// No mock terminal: tasks and JLSAI execute the installed native jls.exe.
const assert = require("assert");
const fs = require("fs");
const path = require("path");
const { spawnSync } = require("child_process");
const vscode = require("vscode");

async function until(check, label, timeout = 15000) {
  const deadline = Date.now() + timeout;
  while (Date.now() < deadline) {
    const value = check();
    if (value) return value;
    await new Promise((resolve) => setTimeout(resolve, 50));
  }
  throw new Error(`Timeout: ${label}`);
}
async function run() {
  const root = process.env.JLS_TEST_PROJECT || vscode.workspace.workspaceFolders[0].uri.fsPath;
  const repository = path.resolve(__dirname, "../..");
  const executable = process.env.JLS_EXECUTABLE || path.join(process.env.LOCALAPPDATA, "Programs/JLScript/bin/jls.exe");
  const config = process.env.JLS_CONFIG_PATH || path.join(path.dirname(root), "config.txt");
  const evidence = [];
  const record = (text) => { evidence.push(text); console.log(text); };
  fs.writeFileSync(path.join(root, "jls.project"), "# Isolated intelligent runner verification.\n", "utf8");
  const files = ["smart-output", "smart-input", "smart-cli", "smart-stop", "smart-ai", "smart-ui"];
  for (const name of files)
    fs.copyFileSync(path.join(__dirname, "fixtures", `${name}.jls`), path.join(root, `${name}.jls`));
  process.env.JLS_CONFIG_PATH = config;
  process.env.JLS_AI_SESSION_DIR = path.join(path.dirname(root), "sessions");
  process.env.JLS_NO_UPDATE_CHECK = "1";
  // Only this test-owned profile receives permissions, never the user's config.
  const settings = spawnSync(process.env.JLS_TEST_PYTHON || "python", ["-c",
    "from pathlib import Path; import sys; from JLS_AI.core.settings import SettingsManager; s=SettingsManager(Path(sys.argv[1]),workspace_root=Path(sys.argv[2])); s.set('read_file','allow',confirmed=True); s.set('execute','allow',confirmed=True)",
    config, root], { cwd: repository, encoding: "utf8", windowsHide: true, timeout: 15000 });
  assert.equal(settings.status, 0, settings.stdout + settings.stderr);
  await vscode.workspace.getConfiguration("jlscript").update("compilerPath", executable,
    vscode.workspace.workspaceFolders?.length ? vscode.ConfigurationTarget.Workspace : vscode.ConfigurationTarget.Global);
  assert.equal(vscode.workspace.getConfiguration("jlscript").get("runMode"), "auto",
    "the installed default must use the intelligent runner without a test-only override");
  const extension = vscode.extensions.getExtension("EohLczin.jlscripter");
  assert(extension, "Development extension must be loaded");
  await extension.activate();
  async function open(name) {
    const doc = await vscode.workspace.openTextDocument(path.join(root, `${name}.jls`));
    await vscode.window.showTextDocument(doc);
    assert.equal(doc.languageId, "jls");
    return doc;
  }
  const ends = [];
  const endSubscription = vscode.tasks.onDidEndTaskProcess((event) => ends.push(event));
  try {
    await open("smart-output");
    const normal = await vscode.commands.executeCommand("jls.executar");
    record(`Normal result: ${JSON.stringify(normal)}`);
    assert.equal(normal.mode, "output");
    assert.equal(normal.failed, false, normal.stdout + normal.stderr + (normal.error?.message || ""));
    assert.equal(normal.stdout.trim(), "20");
    assert.equal(vscode.tasks.taskExecutions.length, 0);
    record("PASS: real normal command -> Output, return = 20, no terminal task");
    fs.mkdirSync(path.join(root, "nested"), { recursive: true });
    fs.writeFileSync(path.join(root, "root-data.txt"), "WORKSPACE_ROOT", "utf8");
    const relativeAsset = vscode.workspace.workspaceFolders?.length ? "root-data.txt" : "../root-data.txt";
    fs.writeFileSync(path.join(root, "nested", "path.jls"), `mostrar(file.read("${relativeAsset}"))`, "utf8");
    const nestedDoc = await vscode.workspace.openTextDocument(path.join(root, "nested", "path.jls"));
    await vscode.window.showTextDocument(nestedDoc);
    const nestedResult = await vscode.commands.executeCommand("jls.executar");
    assert.equal(nestedResult.mode, "output");
    assert.equal(nestedResult.failed, false, nestedResult.stderr);
    assert.equal(nestedResult.stdout.trim(), "WORKSPACE_ROOT");
    record("PASS: nested file resolves project-relative assets from the workspace root");

    const inputDocument = await open("smart-input");
    const input = await vscode.commands.executeCommand("jls.executar");
    assert.equal(input.mode, "terminal");
    if (input.task) assert.deepEqual(input.task.task.execution.args, ["run", inputDocument.fileName]);
    await until(() => fs.existsSync(path.join(root, "smart-input-ready.txt")), "normal input ready");
    const terminal = input.terminal || await until(() => vscode.window.terminals.find((t) => t.name.includes("Executar JLS")), "normal task terminal");
    terminal.sendText("João ação 🧪", true);
    await until(() => fs.existsSync(path.join(root, "smart-input-result.txt")), "real chat answer");
    assert.equal(fs.readFileSync(path.join(root, "smart-input-result.txt"), "utf8"), "João ação 🧪");
    if (input.task) await until(() => ends.some((e) => e.execution === input.task && e.exitCode === 0), "normal task exit");
    assert(vscode.window.terminals.includes(terminal), "normal terminal must remain visible after exit");
    record("PASS: real normal command -> PTY, chat accepts Unicode and terminal stays open");

    await open("smart-cli");
    const cli = await vscode.commands.executeCommand("jls.executar");
    assert.equal(cli.mode, "terminal");
    await until(() => fs.existsSync(path.join(root, "smart-cli-result.txt")), "real #cli");
    assert.equal(fs.readFileSync(path.join(root, "smart-cli-result.txt"), "utf8"), "CLI_REAL_OK");
    if (cli.task) await until(() => ends.some((e) => e.execution === cli.task && e.exitCode === 0), "CLI task exit");
    record("PASS: #cli alias -> terminal, real app.run() completes");

    if (process.env.JLS_TEST_UI === "1") {
      await open("smart-ui");
      const ui = await vscode.commands.executeCommand("jls.executar");
      assert.equal(ui.mode, "terminal");
      await until(() => fs.existsSync(path.join(root, "smart-ui-ready.txt")), "real UI startup");
      record("WAIT: close the visible JLScript SMART UI Regression window to finish the real UI case");
      await until(() => fs.existsSync(path.join(root, "smart-ui-result.txt")), "native UI close", 120000);
      assert.equal(fs.readFileSync(path.join(root, "smart-ui-result.txt"), "utf8"), "UI_REAL_CLOSED");
      if (ui.task) await until(() => ends.some((e) => e.execution === ui.task && e.exitCode === 0), "UI task exit");
      record("PASS: #ui/#style aliases -> real visible native window, closed normally and runtime continued");
    }

    await open("smart-stop");
    const stopped = await vscode.commands.executeCommand("jls.executar");
    await until(() => fs.existsSync(path.join(root, "smart-stop-ready.txt")), "waiting input");
    await vscode.commands.executeCommand("jls.parar");
    if (stopped.task) await until(() => ends.some((e) => e.execution === stopped.task), "normal termination");
    else await until(() => !vscode.window.terminals.includes(stopped.terminal), "standalone terminal termination");
    assert(!fs.existsSync(path.join(root, "smart-stop-result.txt")));
    record("PASS: Parar execução JLS terminates real waiting terminal process");

    const aiDocument = await open("smart-ai");
    await vscode.commands.executeCommand("jls.executarIA");
    const ai = await until(() => vscode.window.terminals.find((t) => t.name === "JLSAI"), "AI terminal");
    const creation = ai.creationOptions;
    assert.equal(creation.shellPath, executable);
    assert.deepEqual(creation.shellArgs, ["ai", "terminal", aiDocument.fileName]);
    await until(() => fs.existsSync(path.join(root, "smart-ai-ready.txt")), "AI input ready", 20000);
    ai.sendText("Lucas AI", true);
    await until(() => fs.existsSync(path.join(root, "smart-ai-result.txt")), "AI real input");
    const aiResult = JSON.parse(fs.readFileSync(path.join(root, "smart-ai-result.txt"), "utf8"));
    assert.equal(aiResult.exitCode, 0, aiResult.stdout + aiResult.stderr);
    assert(aiResult.stdout.includes("SMART_AI_RESULT=Lucas AI"), aiResult.stdout);
    assert.equal(fs.readFileSync(path.join(root, "smart-ai-native-files.txt"), "utf8"), "REAL_NATIVE_FILE");
    record("PASS: JLS AI runs installed native agent in separate real terminal and accepts input");
    await vscode.commands.executeCommand("jls.parar");
    assert(vscode.window.terminals.includes(ai), "normal stop must not close AI");
    await open("smart-output");
    const again = await vscode.commands.executeCommand("jls.executar");
    assert.equal(again.mode, "output");
    assert.equal(again.stdout.trim(), "20");
    record("PASS: switches back to Output; AI session remains separate");
    ai.dispose();
  } catch (error) {
    record(`FAIL: ${error.message}`);
    throw error;
  } finally {
    fs.writeFileSync(path.join(root, "verification.txt"), evidence.join("\n") + "\n", "utf8");
    endSubscription.dispose();
    for (const terminal of vscode.window.terminals) terminal.dispose();
  }
}
module.exports = { run };
