import {
  mkdir,
  readdir,
  readFile,
  writeFile,
  rename,
  unlink,
  lstat,
  realpath,
} from "node:fs/promises";
import { resolve, join, dirname, sep } from "node:path";
import { createHash, randomUUID } from "node:crypto";
const pattern = /^jlsr-[a-f0-9]{64}\.cache\.json$/;
// Only public catalog/release/source data belongs here. Account/session/project state never does.
export class RegistryCache {
  constructor(directory) {
    this.directory = resolve(directory);
  }
  async location({ create = false } = {}) {
    if (create) await mkdir(this.directory, { recursive: true, mode: 0o700 });
    try {
      const item = await lstat(this.directory);
      if (item.isSymbolicLink() || !item.isDirectory())
        throw new Error("Diretório de cache não pode ser um link.");
      const actual = await realpath(this.directory),
        parent = await realpath(dirname(this.directory));
      if (actual !== parent + sep + this.directory.split(/[\\/]/).at(-1))
        throw new Error("Caminho de cache redirecionado.");
      return actual;
    } catch (error) {
      if (error.code === "ENOENT") return null;
      throw error;
    }
  }
  async entries() {
    const dir = await this.location();
    if (!dir) return [];
    const entries = [];
    for (const item of await readdir(dir, { withFileTypes: true })) {
      if (!pattern.test(item.name) || !item.isFile() || item.isSymbolicLink())
        continue;
      const path = join(dir, item.name),
        info = await lstat(path);
      if (info.size > 800 * 1024) continue;
      try {
        const data = JSON.parse(await readFile(path, "utf8"));
        if (
          data.kind === "jlsr-public-cache" &&
          data.version === 1 &&
          ["metadata", "downloads"].includes(data.category)
        )
          entries.push({ path, bytes: info.size, data });
      } catch {}
    }
    return entries;
  }
  async stats() {
    const entries = await this.entries();
    return {
      directory: this.directory,
      metadata: entries
        .filter((e) => e.data.category === "metadata")
        .reduce((n, e) => n + e.bytes, 0),
      downloads: entries
        .filter((e) => e.data.category === "downloads")
        .reduce((n, e) => n + e.bytes, 0),
      files: entries.length,
      total: entries.reduce((n, e) => n + e.bytes, 0),
    };
  }
  async put(key, category, value) {
    if (!["metadata", "downloads"].includes(category))
      throw new Error("Tipo de cache inválido.");
    const dir = await this.location({ create: true }),
      body = JSON.stringify({
        kind: "jlsr-public-cache",
        version: 1,
        category,
        created: Date.now(),
        value,
      });
    if (Buffer.byteLength(body) > 800 * 1024) return;
    const entries = await this.entries();
    let size = entries.reduce((n, e) => n + e.bytes, 0),
      count = entries.length;
    for (const old of entries.sort((a, b) => a.data.created - b.data.created)) {
      if (size + Buffer.byteLength(body) <= 10 * 1024 * 1024 && count < 1000)
        break;
      await unlink(old.path);
      size -= old.bytes;
      count--;
    }
    const name =
        "jlsr-" +
        createHash("sha256").update(key).digest("hex") +
        ".cache.json",
      path = join(dir, name),
      temporary = join(dir, "." + randomUUID() + ".tmp");
    try {
      await writeFile(temporary, body, { flag: "wx", mode: 0o600 });
      await rename(temporary, path);
    } finally {
      await unlink(temporary).catch(() => {});
    }
  }
  async clear(category) {
    if (category && !["metadata", "downloads"].includes(category))
      throw new Error("Tipo de cache inválido.");
    let files = 0,
      bytes = 0;
    for (const entry of await this.entries()) {
      if (category && entry.data.category !== category) continue;
      await unlink(entry.path);
      files++;
      bytes += entry.bytes;
    }
    return { files, bytes };
  }
}
