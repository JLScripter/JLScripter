const booleans = new Set([
  "api",
  "lib",
  "json",
  "yes",
  "no-color",
  "no-browser",
  "live",
]);
const values = new Set([
  "name",
  "version",
  "description",
  "server",
  "out",
  "language",
  "visibility",
  "revision",
  "limit",
  "offset",
]);
export function parseArguments(input) {
  const args = [...input],
    command =
      args[0] &&
      (!args[0].startsWith("--") || ["--help", "--version"].includes(args[0]))
        ? args.shift()
        : "home",
    flags = {},
    positional = [];
  for (let i = 0; i < args.length; i++) {
    const value = args[i];
    if (value.startsWith("--")) {
      const key = value.slice(2);
      if (booleans.has(key)) {
        flags[key] = true;
        continue;
      }
      if (!values.has(key))
        throw new Error(`Opção desconhecida: ${value}. Use jlsr help.`);
      if (!args[i + 1] || args[i + 1].startsWith("--"))
        throw new Error(`Informe o valor de ${value}.`);
      flags[key] = args[++i];
    } else positional.push(value);
  }
  if (flags.api && flags.lib)
    throw new Error("Escolha somente --api ou --lib.");
  return { command, flags, positional };
}
export function serverUrl(value) {
  if (!value)
    throw new Error(
      "Conecte primeiro: jlsr login --server http://127.0.0.1:5178",
    );
  const u = new URL(value);
  if (u.username || u.password || u.search || u.hash || u.pathname !== "/")
    throw new Error("Informe somente protocolo, host e porta.");
  if (
    u.protocol !== "https:" &&
    !(
      u.protocol === "http:" &&
      ["localhost", "127.0.0.1", "[::1]"].includes(u.hostname)
    )
  )
    throw new Error("Servidor remoto exige HTTPS com certificado válido.");
  return u.origin;
}
