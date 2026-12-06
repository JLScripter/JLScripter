import { spawn } from "node:child_process";
const processes = [
  spawn(process.execPath, ["server/index.mjs"], {
    stdio: "inherit",
    env: {
      ...process.env,
      APP_ORIGIN: process.env.APP_ORIGIN || "http://127.0.0.1:5178",
    },
  }),
  spawn(process.execPath, ["node_modules/vite/bin/vite.js"], {
    stdio: "inherit",
    env: process.env,
  }),
];
let ending = false;
function stop(code = 0) {
  if (ending) return;
  ending = true;
  for (const child of processes) child.kill();
  process.exitCode = code;
}
for (const signal of ["SIGINT", "SIGTERM"]) process.on(signal, () => stop());
for (const child of processes) {
  child.on("error", (error) => {
    console.error(error.message);
    stop(1);
  });
  child.on("exit", (code) => {
    if (!ending) stop(code || 0);
  });
}
