import test from "node:test";
import assert from "node:assert/strict";
import { PassThrough } from "node:stream";
import {
  mkdtemp,
  writeFile,
  readFile,
  rm,
  symlink,
  mkdir,
} from "node:fs/promises";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import { once } from "node:events";
import { spawn } from "node:child_process";
import { randomUUID } from "node:crypto";
import { TerminalUI, ExitCLI, clean, textWidth } from "../../jls-registrer/cli/terminal.mjs";
import { RegistryCache } from "../../jls-registrer/cli/cache.mjs";
import { RegistryCLI } from "../../jls-registrer/cli/application.mjs";
import { sourceFile } from "../../jls-registrer/cli/source.mjs";
import { helpLines } from "../../jls-registrer/cli/presentation.mjs";
import { parseArguments } from "../../jls-registrer/cli/arguments.mjs";
import { createApplication } from "../../jls-registrer/server/app.mjs";

function terminal() {
  const input = new PassThrough(),
    output = new PassThrough();
  Object.assign(input, {
    isTTY: true,
    isRaw: false,
    setRawMode(value) {
      this.isRaw = value;
      return this;
    },
    unref() {},
  });
  Object.assign(output, { isTTY: true, columns: 80, rows: 28 });
  let text = "";
  output.on("data", (data) => (text += data));
  const ui = new TerminalUI({
    input,
    output,
    env: { TERM: "xterm-256color", NO_COLOR: "1" },
  });
  return { input, output, ui, text: () => text };
}
test("TUI: setas e Enter selecionam; Esc volta; Q/Ctrl+C saem e restauram raw/cursor", async () => {
  const { input, output, ui, text } = terminal();
  const options = [
    { label: "Entrar", value: "login" },
    { label: "Configurações", value: "settings" },
  ];
  let result = ui.choose("JLS Registry", [], options);
  input.emit("keypress", "", { name: "down" });
  input.emit("keypress", "", { name: "return" });
  assert.equal(await result, "settings");
  assert.equal(input.isRaw, false);
  assert.equal(input.listenerCount("keypress"), 0);
  assert.equal(output.listenerCount("resize"), 0);
  assert.match(text(), /> Configurações/);
  assert.match(text(), /\x1b\[\?25h/);
  result = ui.choose("Voltar", [], options);
  input.emit("keypress", "", { name: "escape" });
  assert.equal(await result, null);
  result = ui.choose("Sair", [], options);
  input.emit("keypress", "q", { name: "q" });
  await assert.rejects(result, ExitCLI);
  assert.equal(input.isRaw, false);
  result = ui.choose("Interromper", [], options);
  input.emit("keypress", "c", { name: "c", ctrl: true });
  await assert.rejects(result, ExitCLI);
  assert.equal(input.listenerCount("keypress"), 0);
  input.destroy();
  output.destroy();
});
test("TUI: cancelamento durante login remove listeners e restaura terminal", async () => {
  const { ui, input, output } = terminal();
  const pending = ui.cancellable(
    (signal) =>
      new Promise((_, reject) =>
        signal.addEventListener("abort", () => reject(new Error("abort")), {
          once: true,
        }),
      ),
  );
  input.emit("keypress", "", { name: "escape" });
  assert.deepEqual(await pending, { cancelled: true });
  assert.equal(input.isRaw, false);
  assert.equal(input.listenerCount("keypress"), 0);
  input.destroy();
  output.destroy();
});
test("TUI: entrada de texto recebe nome exato e Ctrl+C cancela o formulário", async () => {
  const { ui, input, output } = terminal();
  let answer = ui.ask("Nome");
  input.write("server\r");
  assert.equal(await answer, "server");
  answer = ui.ask("Editar", { initial: "descrição" });
  input.write("\r");
  assert.equal(await answer, "descrição");
  answer = ui.ask("Cancelar");
  input.write("\u0003");
  await assert.rejects(answer, ExitCLI);
  input.destroy();
  output.destroy();
});
test("Apresentação: sem ANSI de cor com NO_COLOR e sem injeção de escape em dados", () => {
  const { ui, input, output } = terminal();
  assert.equal(ui.paint("Olá"), "Olá");
  assert.equal(
    clean("x\x1b[31mred\x1b[0m\x1b]52;c;malicious\x07\nend"),
    "xred end",
  );
  assert.equal(textWidth("Configurações"), 13);
  assert.match(ui.frame("JLS Registry"), /JLS Registry/);
  input.destroy();
  output.destroy();
});
test("CLI: todos os comandos e aliases solicitados são reconhecidos na sintaxe", () => {
  for (const command of ["jlsr", "jls-registry"])
    assert.equal(parseArguments([]).command, "home", command);
  for (const name of [
    "login",
    "logout",
    "whoami",
    "send",
    "ls",
    "list",
    "-l",
    "setting",
    "security",
    "cache",
    "update",
    "-up",
    "--version",
    "-v",
    "help",
    "decrypt",
  ])
    assert.equal(parseArguments([name]).command, name);
  for (const topic of ["api", "lib", "send"])
    assert.ok(
      helpLines(topic).some(
        (line) => line.includes("--" + topic) || line.startsWith("jlsr send"),
      ),
    );
  for (const action of [
    "check",
    "port",
    "start",
    "stop",
    "restart",
    "enable",
    "disable",
    "status",
    "logs",
    "setting",
    "share",
    "delete",
  ]) {
    const args = parseArguments(["server", "--api", action]);
    assert.equal(args.positional[0], action);
    assert.equal(args.flags.api, true);
  }
  assert.equal(parseArguments(["cache", "clear", "--yes"]).flags.yes, true);
});
test("Cache: limpeza remove apenas arquivos gerenciados e nunca sessão/fonte do usuário", async () => {
  const dir = await mkdtemp(join(tmpdir(), "jlsr-cache-"));
  try {
    const cache = new RegistryCache(join(dir, "cache"));
    await cache.put("release", "metadata", { version: "0.2.0" });
    await cache.put("public-lib", "downloads", { code: "mostrar(1)" });
    const stats = await cache.stats();
    assert.equal(stats.files, 2);
    assert.ok(stats.total > 0);
    await writeFile(join(dir, "cache", "connection.json"), "PRIVATE-TOKEN");
    await writeFile(join(dir, "cache", "source.jls"), 'mostrar("preservar")');
    const first = await cache.clear("metadata");
    assert.equal(first.files, 1);
    const rest = await cache.clear();
    assert.equal(rest.files, 1);
    assert.equal((await cache.stats()).files, 0);
    assert.equal(
      await readFile(join(dir, "cache", "connection.json"), "utf8"),
      "PRIVATE-TOKEN",
    );
    assert.equal(
      await readFile(join(dir, "cache", "source.jls"), "utf8"),
      'mostrar("preservar")',
    );
  } finally {
    await rm(dir, { recursive: true, force: true });
  }
});
test("Cache: junction/symlink de diretório não é seguido para limpeza", async () => {
  const dir = await mkdtemp(join(tmpdir(), "jlsr-cache-link-"));
  try {
    await mkdir(join(dir, "target"));
    const cache = new RegistryCache(join(dir, "target"));
    await cache.put("safe", "metadata", { value: 1 });
    await symlink(
      join(dir, "target"),
      join(dir, "linked"),
      process.platform === "win32" ? "junction" : "dir",
    );
    await assert.rejects(
      new RegistryCache(join(dir, "linked")).clear(),
      /link/,
    );
    assert.equal((await cache.stats()).files, 1);
  } finally {
    await rm(dir, { recursive: true, force: true });
  }
});
test("Envio: lint do JLScript real rejeita código inválido antes do upload e preserva arquivo", async (t) => {
  const dir = await mkdtemp(join(tmpdir(), "jlsr-lint-"));
  try {
    const path = join(dir, "bad.jls");
    await writeFile(path, "func broken( {");
    const candidate = resolve(import.meta.dirname, "../../bin/jls.exe");
    try {
      await readFile(candidate);
    } catch {
      t.skip("Runtime Windows do checkout não está instalado neste host.");
      return;
    }
    await assert.rejects(
      sourceFile(path, { env: { JLS_REG_JLS_PATH: candidate } }),
      /análise sintática/,
    );
    assert.equal(await readFile(path, "utf8"), "func broken( {");
    const good = await sourceFile(
      new URL("../../jls-registrer/examples/api.jls", import.meta.url).pathname.replace(
        /^\/([A-Z]:)/,
        "$1",
      ),
      { env: { JLS_REG_JLS_PATH: candidate } },
    );
    assert.match(good.validation, /validada/);
    assert.match(good.sha256, /^[a-f0-9]{64}$/);
  } finally {
    await rm(dir, { recursive: true, force: true });
  }
});
test("Confirmação forte: nome incorreto ou cancelamento não envia mutação", async () => {
  let calls = 0;
  const app = new RegistryCLI({
    env: { JLS_REG_CONFIG: join(tmpdir(), randomUUID() + ".json") },
  });
  app.flags = {};
  app.ui = {
    interactive: true,
    show() {},
    async ask() {
      return "outro-nome";
    },
    async choose() {
      calls++;
      return true;
    },
  };
  assert.equal(
    await app.confirm("Arquivar", [], { typedName: "server", double: true }),
    false,
  );
  assert.equal(calls, 0);
  app.ui.ask = async () => "server";
  app.ui.choose = async () => false;
  assert.equal(
    await app.confirm("Arquivar", [], { typedName: "server", double: true }),
    false,
  );
});
test("CLI externa: tela inicial guest, envio api.jls, comandos JSON, decrypt sem falsa criptografia", async () => {
  const dir = await mkdtemp(join(tmpdir(), "jlsr-real-cli-")),
    origin = "http://127.0.0.1:5178";
  const backend = createApplication({
    databasePath: join(dir, "db.sqlite"),
    origin,
    env: {},
  });
  backend.server.listen(0, "127.0.0.1");
  await once(backend.server, "listening");
  const server = "http://127.0.0.1:" + backend.server.address().port;
  const run = (args, token = "") =>
    new Promise((resolveRun, reject) => {
      const child = spawn(
        process.execPath,
        ["cli/index.mjs", ...args, "--server", server],
        {
          cwd: resolve(import.meta.dirname, "../../jls-registrer"),
          env: {
            ...process.env,
            JLS_REG_CONFIG: join(dir, "connection.json"),
            JLS_REG_CACHE: join(dir, "cache"),
            JLS_REG_TOKEN: token,
            NO_COLOR: "1",
          },
          windowsHide: true,
        },
      );
      let stdout = "",
        stderr = "";
      child.stdout.on("data", (x) => (stdout += x));
      child.stderr.on("data", (x) => (stderr += x));
      child.on("error", reject);
      child.on("close", (code) => resolveRun({ code, stdout, stderr }));
    });
  try {
    let result = await run([]);
    assert.equal(result.code, 0, result.stderr);
    assert.match(result.stdout, /JLS Registry/);
    assert.match(result.stdout, /> Entrar/);
    assert.ok(!result.stdout.includes("\x1b"));
    const response = await fetch(server + "/api/v1/auth/register", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({
        name: "CLI menu tester",
        email: "menu@example.test",
        password: "Only-test-Registry-48!",
      }),
    });
    const auth = await response.json();
    const tokenResponse = await fetch(server + "/api/v1/tokens", {
      method: "POST",
      headers: {
        Cookie: response.headers.get("set-cookie").split(";")[0],
        "Content-Type": "application/json",
        "X-CSRF-Token": auth.csrf,
      },
      body: '{"label":"CLI test"}',
    });
    const key = await tokenResponse.json();
    result = await run(
      ["send", "examples/api.jls", "--api", "--json"],
      key.token,
    );
    assert.equal(result.code, 0, result.stderr);
    assert.equal(JSON.parse(result.stdout).project.name, "api");
    result = await run(["api", "--api", "status", "--json"], key.token);
    assert.equal(
      JSON.parse(result.stdout).project.runtimeState,
      "NOT_CONFIGURED",
    );
    result = await run(["decrypt", "api", "--api", "--json"], key.token);
    assert.equal(result.code, 1);
    assert.equal(
      JSON.parse(result.stderr).error.code,
      "REG_CRYPTO_UNAVAILABLE",
    );
    result = await run(["api", "--api", "disable", "--json"], key.token);
    assert.equal(result.code, 1);
    assert.match(JSON.parse(result.stderr).error.message, /confirmação/);
    assert.equal(
      backend.db.prepare("SELECT status FROM projects WHERE slug='api'").get()
        .status,
      "READY",
    );
    result = await run(
      ["api", "--api", "disable", "--json", "--yes"],
      key.token,
    );
    assert.equal(result.code, 0, result.stderr);
    assert.equal(JSON.parse(result.stdout).project.status, "DISABLED");
    result = await run(["list", "--json"], key.token);
    assert.equal(JSON.parse(result.stdout).projects[0].status, "DISABLED");
    result = await run(["cache", "clear", "--yes"]);
    assert.equal(result.code, 0, result.stderr);
    assert.equal(JSON.parse(result.stdout).files, 0);
  } finally {
    await backend.close();
    await rm(dir, { recursive: true, force: true });
  }
});
