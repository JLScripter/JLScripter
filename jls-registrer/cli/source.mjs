import { access, readFile, stat } from "node:fs/promises";
import { resolve, basename, extname, delimiter, join } from "node:path";
import { spawn } from "node:child_process";
import { createHash } from "node:crypto";

function execute(executable, args, timeout = 15000) {
  return new Promise((done, reject) => {
    const child = spawn(executable, args, {
      windowsHide: true,
      stdio: ["ignore", "pipe", "pipe"],
    });
    let output = "",
      killed = false;
    const timer = setTimeout(() => {
      killed = true;
      child.kill();
    }, timeout);
    child.stdout.on("data", (x) => {
      output += x;
      if (output.length > 128 * 1024) {
        killed = true;
        child.kill();
      }
    });
    child.stderr.on("data", (x) => {
      output += x;
      if (output.length > 128 * 1024) {
        killed = true;
        child.kill();
      }
    });
    child.on("error", (e) => {
      clearTimeout(timer);
      reject(e);
    });
    child.on("close", (code) => {
      clearTimeout(timer);
      done({ code, output, killed });
    });
  });
}
export async function compilerPath(env = process.env) {
  if (env.JLS_REG_JLS_PATH) {
    const path = resolve(env.JLS_REG_JLS_PATH);
    await access(path);
    return path;
  }
  const filename = process.platform === "win32" ? "jls.exe" : "jls";
  for (const dir of (env.PATH || env.Path || "").split(delimiter)) {
    if (!dir) continue;
    const path = join(dir, filename);
    try {
      await access(path);
      return path;
    } catch {}
  }
  const checkout = resolve(import.meta.dirname, "../../bin", filename);
  try {
    await access(checkout);
    return checkout;
  } catch {
    return null;
  }
}
export async function runtimeVersion(env = process.env) {
  try {
    const path = await compilerPath(env);
    if (!path) return "Não encontrado";
    const result = await execute(path, ["--version"], 3500);
    return result.code === 0
      ? result.output.trim().split(/\r?\n/)[0]
      : "Não foi possível consultar";
  } catch {
    return "Indisponível";
  }
}
export async function sourceFile(file, { env = process.env } = {}) {
  if (!file) throw new Error("Informe o caminho de um arquivo .jls.");
  const path = resolve(file),
    info = await stat(path);
  if (!info.isFile())
    throw new Error(
      "Pacotes com pastas/múltiplos arquivos ainda não são aceitos pelo backend. Escolha o .jls principal.",
    );
  if (extname(path) !== ".jls" || info.size > 512 * 1024)
    throw new Error("Envie um arquivo .jls de até 512 KiB.");
  const bytes = await readFile(path);
  if (bytes.length > 512 * 1024)
    throw new Error("O arquivo mudou e ultrapassou 512 KiB.");
  const code = new TextDecoder("utf-8", { fatal: true }).decode(bytes);
  if (!code.trim() || code.includes("\0"))
    throw new Error("Arquivo .jls vazio ou inválido.");
  const executable = await compilerPath(env);
  let validation = "Não verificada: runtime JLScript não encontrado.";
  if (executable) {
    const result = await execute(executable, ["lint", path]);
    if (result.killed)
      throw new Error(
        "A análise JLScript excedeu o tempo/saída permitidos. Nada foi enviado.",
      );
    if (result.code !== 0)
      throw new Error(
        "A análise sintática JLScript falhou. Nada foi enviado.\n" +
          result.output,
      );
    if (!bytes.equals(await readFile(path)))
      throw new Error(
        "O arquivo mudou durante a análise. Execute o envio novamente. Nada foi enviado.",
      );
    validation = "Sintaxe validada pelo compilador JLScript (lint).";
  }
  return {
    path,
    entry: basename(path),
    code,
    sha256: createHash("sha256").update(code).digest("hex"),
    bytes: Buffer.byteLength(code),
    validation,
  };
}
