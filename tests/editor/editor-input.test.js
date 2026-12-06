const assert = require("assert");
const fs = require("fs");
const path = require("path");
const { spawn, spawnSync } = require("child_process");
const { EventEmitter } = require("events");
const { EditorInput } = require("../../vscode-extension/execution/editor-input");
const { JLScriptRunner } = require("../../vscode-extension/execution/jls-runner");
const { processResult } = require("../../vscode-extension/execution/process-result");

const token = "0123456789abcdef";
const frame = (prompt, password = false) => `\x1eJLS_INPUT ${token} ${JSON.stringify({ prompt, password })}\n`;
function output() {
  return { text: "", clear() { this.text = ""; }, show() {},
    append(text) { this.text += text; }, appendLine(text = "") { this.text += text + "\n"; } };
}
function fakeChild() {
  const child = new EventEmitter();
  child.stdout = new EventEmitter(); child.stderr = new EventEmitter();
  child.stdin = new EventEmitter(); child.stdin.writable = true;
  child.answers = []; child.stdin.write = (text) => child.answers.push(text);
  child.kill = () => { child.killed = true; }; return child;
}
async function unit() {
  const child = fakeChild(), out = output(), requests = [];
  const input = new EditorInput({ window: { async showInputBox(options) {
    requests.push(options); return requests.length === 1 ? "João 🧪" : "";
  } } }, child, token, out, () => true);
  assert.equal(input.filter(frame("not a request"), false), frame("not a request"));
  assert.equal(input.filter("erro comum\n", true), "erro comum\n");
  assert.equal(input.filter("\x1eJLS_INPUT wrong {}\n", true), "\x1eJLS_INPUT wrong {}\n");
  const raw = frame('Nome "com aspas":\n', false) + frame("Senha", true);
  let visible = "";
  for (const ch of raw) visible += input.filter(ch, true);
  await input.queue;
  assert.equal(visible, "");
  assert.deepEqual(child.answers, ["João 🧪\n", "\n"]);
  assert.equal(requests[0].prompt, 'Nome "com aspas":\n');
  assert.equal(requests[1].password, true);
  assert(requests[0].validateInput("duas\nlinhas"));
  assert(requests[0].validateInput("\0"));
  assert.equal(requests[0].validateInput(""), undefined);
  input.dispose(); input.filter(frame("late"), true); await input.queue;
  assert.equal(requests.length, 2);
  const cancelChild = fakeChild(), cancelled = output();
  const cancel = new EditorInput({ window: { async showInputBox() { return undefined; } } }, cancelChild, token, cancelled, () => true);
  cancel.filter(frame("cancel"), true); await cancel.queue;
  assert(cancelChild.killed); assert.equal(cancelChild.answers.length, 0); assert(cancelled.text.includes("cancelada"));
  const invalidChild = fakeChild();
  const invalid = new EditorInput({ window: {} }, invalidChild, token, output(), () => true);
  invalid.filter(`\x1eJLS_INPUT ${token} {invalid}\n`, true); assert(invalidChild.killed);

  const decodedChild = fakeChild();
  const result = processResult("unused", [], {}, null, () => decodedChild);
  const utf8 = Buffer.from("ação 🧪");
  for (const byte of utf8) decodedChild.stdout.emit("data", Buffer.from([byte]));
  decodedChild.emit("close", 0);
  assert.equal((await result).stdout, "ação 🧪");
  console.log("editor-input: framing, Unicode, sequential dialogs, empty response, password and cancellation PASS");
}

async function real() {
  const name = process.platform === "win32" ? "jls.exe" : "jls";
  const executable = process.env.JLS_EXECUTABLE || path.resolve(__dirname, "../../build", name);
  assert(fs.existsSync(executable), "A real runtime is required; set JLS_EXECUTABLE.");
  const fixtures = path.resolve(__dirname, "../e2e/runtime/io");
  async function run(file, answers) {
    const out = output(), requests = [];
    const runner = new JLScriptRunner({ window: {
      async showInputBox(options) { requests.push(options); return answers.shift(); },
      showErrorMessage(message) { throw new Error(message); },
    } }, () => executable, out);
    const deadline = setTimeout(() => runner.dispose(), 10000);
    try {
      const result = await runner.execute({ fileName: path.join(fixtures, file) });
      assert(!result.cancelled, "Runtime timed out waiting for input");
      assert(!out.text.includes("JLS_INPUT"));
      return { out: out.text.replace(/\r\n/g, "\n"), result, requests };
    } finally { clearTimeout(deadline); runner.dispose(); }
  }
  const cached = await run("chat_cached_test.jls", ["João 🧪"]);
  assert.equal(cached.result.failed, false);
  assert.equal(cached.requests.length, 1);
  assert(cached.out.indexOf("Qual é seu nome") < cached.out.indexOf("ANTES_DA_ENTRADA"));
  assert.equal((cached.out.match(/João 🧪/g) || []).length, 3);
  assert(cached.out.includes("RESPOSTA=João 🧪"));
  const returned = await run("chat_return_value_test.jls", ["João 🧪"]);
  assert.equal(returned.result.failed, false);
  assert.equal(returned.requests.length, 1);
  assert(returned.out.includes("true\n"), "chat returned by a function must behave as a string");
  assert(returned.out.includes("RETORNO=João 🧪"));
  const unused = await run("chat_store_test.jls", ["stored"]);
  assert.equal(unused.result.failed, false); assert.equal(unused.requests.length, 1);
  const sequence = await run("input_sequence_test.jls", ["ação", "", "segredo-teste"]);
  assert.equal(sequence.result.failed, false); assert.equal(sequence.requests.length, 3);
  assert.equal(sequence.requests[2].password, true);
  assert(sequence.requests[0].prompt.includes('"nome"'));
  assert(sequence.out.includes("PRIMEIRO=ação")); assert(sequence.out.includes("SEGUNDO=\n"));
  const cancelled = await run("chat_cached_test.jls", [undefined]);
  assert(cancelled.result.failed); assert(cancelled.out.includes("Entrada cancelada"));

  // Terminal/pipe input remains usable without the editor protocol.
  const env = { ...process.env }; delete env.JLS_EDITOR_INPUT_TOKEN;
  const terminal = spawnSync(executable, ["--no-color", "run", path.join(fixtures, "chat_cached_test.jls")],
    { env, input: "Lucas\n", encoding: "utf8", timeout: 10000, windowsHide: true });
  assert.equal(terminal.status, 0); assert(terminal.stdout.includes("RESPOSTA=Lucas"));
  assert(!terminal.stderr.includes("JLS_INPUT"));
  const eof = spawnSync(executable, ["--no-color", "run", path.join(fixtures, "chat_cached_test.jls")],
    { env, input: "", encoding: "utf8", timeout: 10000, windowsHide: true });
  assert.notEqual(eof.status, 0); assert((eof.stdout + eof.stderr).includes("InputError"));
  console.log("editor-input: REAL jls.exe + runner, cached chat, Unicode, ler, password, cancel, stdin and EOF PASS");
}

unit().then(real).catch((error) => { console.error(error); process.exitCode = 1; });
