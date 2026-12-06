import { execFileSync } from "node:child_process";
import { readFile, readdir, mkdir, writeFile, cp } from "node:fs/promises";
import { resolve, extname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { rolldown } from "rolldown";

const root = fileURLToPath(new URL("../", import.meta.url));
execFileSync(
  process.execPath,
  [resolve(root, "node_modules/vite/bin/vite.js"), "build"],
  { cwd: root, stdio: "inherit", windowsHide: true },
);
const contentTypes = {
  ".html": "text/html; charset=utf-8",
  ".js": "text/javascript; charset=utf-8",
  ".css": "text/css; charset=utf-8",
  ".svg": "image/svg+xml",
  ".png": "image/png",
  ".jpg": "image/jpeg",
  ".jpeg": "image/jpeg",
  ".ico": "image/x-icon",
  ".woff2": "font/woff2",
};
const assets = {};
async function collect(directory, prefix = "") {
  for (const entry of await readdir(directory, { withFileTypes: true })) {
    const path = join(directory, entry.name),
      publicPath = prefix + "/" + entry.name;
    if (entry.isDirectory()) await collect(path, publicPath);
    else
      assets[publicPath] = {
        type: contentTypes[extname(path)] || "application/octet-stream",
        data: (await readFile(path)).toString("base64"),
      };
  }
}
await collect(resolve(root, "dist"));
const bundle = await rolldown({
  input: resolve(root, "worker/index.mjs"),
  platform: "neutral",
  external: [/^node:/],
  plugins: [
    {
      name: "embedded-registry-assets",
      resolveId(id) {
        if (id === "virtual:registry-assets") return "\0registry-assets";
      },
      load(id) {
        if (id === "\0registry-assets")
          return `export default ${JSON.stringify(assets)};`;
      },
    },
  ],
});
await bundle.write({
  file: resolve(root, "dist/server/index.js"),
  format: "esm",
  inlineDynamicImports: true,
});
await bundle.close();
await mkdir(resolve(root, "dist/.openai"), { recursive: true });
const hosting = JSON.parse(
  await readFile(resolve(root, ".openai/hosting.json"), "utf8"),
);
// Build the Worker before switching the live source manifest away from static.
const workerHosting = { ...hosting, d1: "DB", r2: null };
delete workerHosting.static;
await writeFile(
  resolve(root, "dist/.openai/hosting.json"),
  JSON.stringify(workerHosting, null, 2) + "\n",
);
await cp(resolve(root, "drizzle"), resolve(root, "dist/.openai/drizzle"), {
  recursive: true,
});
await writeFile(
  resolve(root, "dist/server/wrangler.json"),
  JSON.stringify(
    {
      name: "jls-registrer-local",
      main: "index.js",
      compatibility_date: "2026-05-15",
      compatibility_flags: ["nodejs_compat"],
      d1_databases: [
        {
          binding: "DB",
          database_name: "jls-registrer-local",
          database_id: "00000000-0000-4000-8000-000000000000",
        },
      ],
    },
    null,
    2,
  ),
);
console.log(
  "Worker + React + D1 migrations built. Local Node/SQLite remains supported.",
);
