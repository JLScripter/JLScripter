const assert = require("assert");
const { EventEmitter } = require("events");
const { JLScriptRunner } = require("../../vscode-extension/execution/jls-runner");

function childProcess() {
  const child = new EventEmitter();
  child.stdout = new EventEmitter();
  child.stderr = new EventEmitter();
  child.exitCode = null;
  child.killed = false;
  child.kill = function () {
    this.killed = true;
    this.exitCode = 1;
    process.nextTick(() => this.emit("close", 1));
    return true;
  };
  return child;
}

async function main() {
  const children = [];
  const output = {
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
  };
  const runner = new JLScriptRunner(
    { window: { showErrorMessage() {} } },
    () => "jls.exe",
    output,
    {
      spawnProcess() {
        const child = childProcess();
        children.push(child);
        return child;
      },
    },
  );
  const document = { fileName: "C:\\workspace\\timer.jls" };

  const first = runner.execute(document);
  children[0].stdout.emit("data", Buffer.from("tick-antigo\n"));
  const second = runner.execute(document);
  assert.equal(
    children[0].killed,
    true,
    "a execução anterior deve ser encerrada",
  );
  children[0].stdout.emit("data", Buffer.from("tick-vazado\n"));
  children[1].stdout.emit("data", Buffer.from("execucao-nova\n"));
  children[1].exitCode = 0;
  children[1].emit("close", 0);

  const [oldResult, newResult] = await Promise.all([first, second]);
  assert.equal(oldResult.cancelled, true);
  assert.equal(newResult.failed, false);
  assert(!output.text.includes("tick-vazado"));
  assert(output.text.includes("execucao-nova"));
  assert(output.text.includes("Execução concluída."));
  console.log(
    "runner-cancel: previous runtime process is isolated and terminated",
  );
}

main().catch((error) => {
  console.error(error);
  process.exitCode = 1;
});
