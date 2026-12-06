const assert = require("assert");
const { EventEmitter } = require("events");
const { SmartJLScriptRunner } = require("../../vscode-extension/execution/smart-runner");
const deferred = () => {
  let resolve;
  const promise = new Promise((done) => { resolve = done; });
  return { promise, resolve };
};
const tick = () => new Promise((resolve) => setImmediate(resolve));
const decision = { mode: "terminal", reason: "entrada" };
function harness(options = {}) {
  const events = new EventEmitter(), errors = [], launches = [];
  let launch = async (task) => {
    const execution = { task, stopped: 0, terminate() {
      this.stopped++;
      setImmediate(() => events.emit("end", { execution: this }));
    } };
    launches.push(execution);
    return execution;
  };
  const vscode = {
    Task: class { constructor(definition, scope, name, source, execution) { Object.assign(this, { definition, scope, name, source, execution }); } },
    ProcessExecution: class { constructor(process, args, options) { Object.assign(this, { process, args, options }); } },
    TaskScope: { Global: 1, Workspace: 2 }, TaskRevealKind: { Always: 1 }, TaskPanelKind: { Dedicated: 2 },
    workspace: { workspaceFolders: [{}] }, window: { showErrorMessage: (text) => errors.push(text) },
    tasks: {
      onDidEndTask(handler) { events.on("end", handler); return { dispose() { events.off("end", handler); } }; },
      executeTask: (task) => launch(task),
    },
  };
  const output = { clear() {}, show() {}, appendLine() {} };
  return { runner: new SmartJLScriptRunner(vscode, () => "C:\\runtime path\\jls.exe", output,
    { selectExecution: async () => decision, ...options }), events, errors, launches,
    setLaunch(fn) { launch = fn; } };
}
const doc = { fileName: "C:\\project with spaces\\input.jls" };
async function main() {
  const h = harness();
  const first = await h.runner.execute(doc);
  const second = await h.runner.execute(doc);
  assert.equal(first.task.stopped, 1);
  assert.notEqual(first.task, second.task);
  h.events.emit("end", { execution: first.task });
  assert.equal(h.runner.activeTask, second.task, "late old event must not clear the new task");
  const stops = await Promise.all([h.runner.stop(), h.runner.stop()]);
  assert.deepEqual(stops, [true, true]);
  assert.equal(second.task.stopped, 1, "concurrent stops share a single termination");
  h.runner.dispose();

  const launchPending = deferred(), pending = harness();
  let startedTask;
  pending.setLaunch((task) => { startedTask = task; return launchPending.promise; });
  const started = pending.runner.execute(doc);
  await tick();
  assert(startedTask);
  const stopping = pending.runner.stop();
  const child = { stopped: 0, terminate() {
    this.stopped++;
    setImmediate(() => pending.events.emit("end", { execution: this }));
  } };
  launchPending.resolve(child);
  assert.equal((await started).cancelled, true);
  assert.equal(await stopping, true);
  assert.equal(child.stopped, 1, "stop during task launch must not leak a late process");
  pending.runner.dispose();

  const selection = deferred();
  const analyzing = harness({ selectExecution: () => selection.promise });
  const analyzeRun = analyzing.runner.execute(doc);
  await tick();
  await analyzing.runner.stop();
  selection.resolve(decision);
  assert.equal((await analyzeRun).cancelled, true);
  assert.equal(analyzing.launches.length, 0, "cancelled analysis must never execute");
  analyzing.runner.dispose();

  const failure = harness();
  failure.setLaunch(() => { throw new Error("PTY indisponível"); });
  const result = await failure.runner.execute(doc);
  assert.equal(result.failed, true);
  assert(failure.errors[0].includes("PTY indisponível"));
  failure.runner.dispose();

  const standalone = harness();
  standalone.runner.vscode.workspace.workspaceFolders = [];
  let closeTerminal;
  standalone.runner.vscode.window.createTerminal = (options) => {
    const terminal = { options, show() {}, dispose() {
      closeTerminal(terminal);
    } };
    return terminal;
  };
  // Test ownership/disposal using the same public close event as VS Code.
  standalone.runner.vscode.window.onDidCloseTerminal = (handler) => {
    closeTerminal = handler; return { dispose() {} };
  };
  standalone.runner.dispose();
  const shellRunner = new SmartJLScriptRunner(standalone.runner.vscode,
    () => "C:\\runtime's path\\jls.exe", { clear() {}, appendLine() {} }, { selectExecution: async () => decision });
  const shell = await shellRunner.execute({ fileName: "C:\\project's path\\input $(literal).jls" });
  assert.equal(shell.mode, "terminal");
  assert(shell.terminal);
  assert.equal(shell.terminal.options.env.JLS_EDITOR_INPUT_TOKEN, "");
  if (process.platform === "win32") {
    assert(shell.terminal.options.shellArgs.includes("-NoExit"));
    const command = Buffer.from(shell.terminal.options.shellArgs.at(-1), "base64").toString("utf16le");
    assert(command.includes("runtime''s path"));
    assert(command.includes("'C:\\project''s path\\input $(literal).jls'"));
    assert(!command.includes(" ai "));
  }
  assert.equal(await shellRunner.stop(), true);
  shellRunner.dispose();
  console.log("smart-runner: rerun, late events, concurrent stop, pending launch, cancelled analysis and PTY launch error PASS");
}
main().catch((error) => { console.error(error); process.exitCode = 1; });
