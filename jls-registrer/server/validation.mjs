import { fail } from "./http.mjs";
export const RESERVED_NAMES = new Set([
  "jls",
  "jlscript",
  "jlsr",
  "registry",
  "official",
  "admin",
  "root",
  "system",
  "api",
  "lib",
  "database",
  "runtime",
  "compiler",
]);
export function projectName(value, official = [], { type = "lib" } = {}) {
  if (typeof value !== "string")
    fail(400, "Informe o nome do projeto.", "REG_PROJECT_INVALID_NAME");
  const name = value.trim().toLowerCase();
  if (!/^[a-z][a-z0-9_-]{1,63}$/.test(name))
    fail(
      400,
      "Nome deve ter de 2 a 64 caracteres: letras minúsculas, números, hífen ou sublinhado.",
      "REG_PROJECT_INVALID_NAME",
    );
  if (
    !(type === "api" && name === "api") &&
    (RESERVED_NAMES.has(name) || official.some((p) => p.id === name))
  )
    fail(
      409,
      "Este nome é reservado ao ecossistema JLScript.",
      "REG_PROJECT_RESERVED_NAME",
    );
  return name;
}
export function sourceInput(data) {
  if (
    typeof data.code !== "string" ||
    !data.code.trim() ||
    data.code.includes("\0") ||
    Buffer.byteLength(data.code) > 512 * 1024
  )
    fail(400, "Envie código .jls de até 512 KB.", "REG_UPLOAD_INVALID_SOURCE");
  if (data.files)
    fail(
      422,
      "Publicação multifile ainda não implementada. Envie um único .jls.",
      "REG_UPLOAD_MULTIFILE_UNAVAILABLE",
    );
  if (
    data.entry !== undefined &&
    (typeof data.entry !== "string" ||
      data.entry.length > 120 ||
      !/^[\w.-]+\.jls$/.test(data.entry))
  )
    fail(400, "Nome de arquivo .jls inválido.", "REG_UPLOAD_INVALID_PATH");
}
export function semver(value) {
  return (
    typeof value === "string" &&
    value.length <= 60 &&
    /^(0|[1-9]\d*)\.(0|[1-9]\d*)\.(0|[1-9]\d*)(?:-(?:0|[1-9]\d*|\d*[A-Za-z-][0-9A-Za-z-]*)(?:\.(?:0|[1-9]\d*|\d*[A-Za-z-][0-9A-Za-z-]*))*)?(?:\+[0-9A-Za-z-]+(?:\.[0-9A-Za-z-]+)*)?$/.test(
      value,
    )
  );
}
