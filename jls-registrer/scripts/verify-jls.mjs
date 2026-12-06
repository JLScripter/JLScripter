import { readFile, writeFile, mkdtemp, rm } from "node:fs/promises";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import { spawnSync, spawn } from "node:child_process";
import { once } from "node:events";
import assert from "node:assert/strict";

const runtime = process.argv[2];
if (!runtime)
  throw new Error("Uso: node scripts/verify-jls.mjs CAMINHO_DO_JLS");
const executable = resolve(runtime),
  catalogue = JSON.parse(
    await readFile(new URL("../shared/catalog.json", import.meta.url), "utf8"),
  );
const directory = await mkdtemp(join(tmpdir(), "registrer-jls-validation-"));
try {
  for (const library of catalogue) {
    const file = join(directory, `${library.id}.jls`);
    await writeFile(file, library.code);
    const lint = spawnSync(executable, ["lint", file], {
      encoding: "utf8",
      timeout: 20000,
      windowsHide: true,
    });
    assert.equal(
      lint.status,
      0,
      `${library.name} lint: ${lint.stdout}${lint.stderr}`,
    );
    if (
      ["json", "database", "file", "math", "crypto", "xml", "cli"].includes(
        library.id,
      )
    ) {
      const run = spawnSync(executable, ["run", file], {
        cwd: directory,
        encoding: "utf8",
        timeout: 20000,
        windowsHide: true,
      });
      assert.equal(
        run.status,
        0,
        `${library.name} runtime: ${run.stdout}${run.stderr}`,
      );
    }
    console.log(
      `OK ${library.name}: sintaxe${["json", "database", "file", "math", "crypto", "xml", "cli"].includes(library.id) ? " + execução real" : ""}`,
    );
  }
  const simple = spawnSync(
    executable,
    ["run", resolve("examples/saudacao.jls")],
    { encoding: "utf8", timeout: 20000, windowsHide: true },
  );
  assert.equal(simple.status, 0, simple.stderr);
  assert.match(simple.stdout, /Olá, JLS Registrer!/);
  console.log("OK examples/saudacao.jls: retorno real");
  const child = spawn(executable, ["run", resolve("examples/api.jls")], {
    cwd: directory,
    windowsHide: true,
    stdio: ["ignore", "pipe", "pipe"],
  });
  let output = "";
  child.stdout.on("data", (x) => (output += x));
  child.stderr.on("data", (x) => (output += x));
  try {
    let response;
    for (let i = 0; i < 40; i++) {
      try {
        response = await fetch("http://127.0.0.1:3078", {
          signal: AbortSignal.timeout(500),
        });
        break;
      } catch {
        await new Promise((r) => setTimeout(r, 100));
      }
    }
    assert.ok(response, output);
    const data = await response.json();
    assert.equal(data.mensagem, "Olá do JLS Registrer!");
    assert.equal(data.status, "local");
    assert.equal(child.exitCode, null);
    console.log("OK examples/api.jls: HTTP real e processo permanece ativo");
  } finally {
    child.kill();
    if (child.exitCode === null) await once(child, "close");
  }
} finally {
  await rm(directory, { recursive: true, force: true });
}
