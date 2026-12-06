import { spawn } from "node:child_process";
import { join } from "node:path";
import { serverUrl } from "./arguments.mjs";
export async function openBrowser(
  address,
  { platform = process.platform, launch = spawn } = {},
) {
  const url = new URL(address);
  serverUrl(url.origin);
  if (url.username || url.password || /[\x00-\x20\x7f]/.test(address))
    throw new Error("URL de navegador inválida.");
  const [program, args] =
    platform === "win32"
      ? [
          join(
            process.env.SystemRoot || "C:\\Windows",
            "System32/rundll32.exe",
          ),
          ["url.dll,FileProtocolHandler", url.href],
        ]
      : platform === "darwin"
        ? ["open", [url.href]]
        : ["xdg-open", [url.href]];
  return new Promise((resolve) => {
    let finished = false;
    const done = (value) => {
      if (finished) return;
      finished = true;
      clearTimeout(timer);
      resolve(value);
    };
    const child = launch(program, args, { windowsHide: true, stdio: "ignore" });
    const timer = setTimeout(() => {
      child.unref();
      done(true);
    }, 1500);
    child.once("error", () => done(false));
    child.once("close", (code) => done(code === 0));
  });
}
