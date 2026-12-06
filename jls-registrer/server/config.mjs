import { fileURLToPath } from "node:url";
import { resolve } from "node:path";
export const projectRoot = fileURLToPath(new URL("../", import.meta.url));

export function readConfiguration(env = process.env) {
  const port = Number(env.PORT || 4310),
    host = env.HOST || "127.0.0.1";
  if (!Number.isInteger(port) || port < 1 || port > 65535)
    throw new Error("PORT inválida.");
  if (env.NODE_ENV === "production" && !env.APP_ORIGIN)
    throw new Error("Produção exige APP_ORIGIN HTTPS explícita.");
  const origin = env.APP_ORIGIN || `http://127.0.0.1:${port}`;
  const parsed = new URL(origin);
  if (
    !["http:", "https:"].includes(parsed.protocol) ||
    parsed.origin !== origin ||
    parsed.username ||
    parsed.password
  )
    throw new Error("APP_ORIGIN deve conter somente protocolo, host e porta.");
  if (env.NODE_ENV === "production" && parsed.protocol !== "https:")
    throw new Error("Produção exige APP_ORIGIN HTTPS.");
  return {
    port,
    host,
    origin,
    databasePath: resolve(
      projectRoot,
      env.DATA_DIRECTORY || "data",
      "registrer.db",
    ),
  };
}
