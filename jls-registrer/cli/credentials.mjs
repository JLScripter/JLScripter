import {
  readFile,
  writeFile,
  mkdir,
  rename,
  unlink,
  chmod,
} from "node:fs/promises";
import { createHash, randomUUID } from "node:crypto";
import { dirname, join, resolve } from "node:path";
import { spawn } from "node:child_process";
let windowsScript;
async function windowsCredential(operation, target, secret) {
  windowsScript ??= await readFile(
    new URL("./windows-credentials.ps1", import.meta.url),
    "utf8",
  );
  return new Promise((done, reject) => {
    const child = spawn(
      join(
        process.env.SystemRoot || "C:\\Windows",
        "System32/WindowsPowerShell/v1.0/powershell.exe",
      ),
      ["-NoProfile", "-NonInteractive", "-Command", windowsScript],
      { windowsHide: true, stdio: ["pipe", "pipe", "pipe"] },
    );
    let output = "",
      error = "";
    const timeout = setTimeout(() => child.kill(), 15000);
    timeout.unref();
    child.stdout.on("data", (x) => {
      output += x;
      if (output.length > 16384) child.kill();
    });
    child.stderr.on("data", (x) => (error += x));
    child.on("error", () => {
      clearTimeout(timeout);
      reject(
        new Error(
          "Windows Credential Manager indisponível. Nenhum token foi gravado em texto.",
        ),
      );
    });
    child.on("close", (code) => {
      clearTimeout(timeout);
      if (code !== 0)
        return reject(
          new Error(
            "Não foi possível acessar o Windows Credential Manager. Nenhum token foi gravado em texto.",
          ),
        );
      try {
        done(JSON.parse(output));
      } catch {
        reject(new Error("Resposta inválida do armazenamento seguro."));
      }
    });
    child.stdin.on("error", () => {});
    child.stdin.end(JSON.stringify({ operation, target, secret }));
  });
}
export async function readConnection(path) {
  let config;
  try {
    config = JSON.parse(await readFile(path, "utf8"));
  } catch (e) {
    if (e.code === "ENOENT") return {};
    throw new Error("Conexão local inválida. Use jlsr logout para removê-la.");
  }
  if (config.storage === "windows-credential-manager")
    return {
      ...config,
      token: (await windowsCredential("read", config.credentialId)).secret,
    };
  return config;
}
export async function saveConnection(path, { server, token, expires }) {
  let config = { server, expires };
  if (process.platform === "win32") {
    const credentialId =
      "JLSRegistry:" +
      createHash("sha256")
        .update(server + ":" + resolve(path))
        .digest("hex");
    await windowsCredential("write", credentialId, token);
    config = { ...config, storage: "windows-credential-manager", credentialId };
  } else config = { ...config, storage: "file-0600", token };
  await mkdir(dirname(path), { recursive: true, mode: 0o700 });
  const temporary = path + "." + randomUUID() + ".tmp";
  try {
    await writeFile(temporary, JSON.stringify(config, null, 2), {
      mode: 0o600,
      flag: "wx",
    });
    await rename(temporary, path);
    if (process.platform !== "win32") await chmod(path, 0o600);
  } finally {
    await unlink(temporary).catch(() => {});
  }
  return config;
}
export async function removeConnection(path, config) {
  if (config?.storage === "windows-credential-manager")
    await windowsCredential("delete", config.credentialId);
  await unlink(path).catch((e) => {
    if (e.code !== "ENOENT") throw e;
  });
}
