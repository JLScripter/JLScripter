import { fail } from "../http.mjs";

export const securityHeaders = {
  "Cache-Control": "no-store",
  "X-Content-Type-Options": "nosniff",
  "Referrer-Policy": "same-origin",
  "Permissions-Policy": "camera=(), microphone=(), geolocation=()",
  "Content-Security-Policy":
    "default-src 'self'; script-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' data:; connect-src 'self'; font-src 'self'; frame-ancestors 'self'; base-uri 'none'; form-action 'self'",
};
export function json(data, status = 200, extra = {}) {
  return new Response(JSON.stringify(data), {
    status,
    headers: { "Content-Type": "application/json; charset=utf-8", ...extra },
  });
}
export async function readBody(request) {
  if (
    (request.headers.get("content-type") || "")
      .split(";")[0]
      .trim()
      .toLowerCase() !== "application/json"
  )
    fail(415, "Envie conteúdo application/json.", "REG_REQUEST_INVALID");
  const maximum = 700 * 1024;
  if (Number(request.headers.get("content-length") || 0) > maximum)
    fail(413, "Conteúdo excede 700 KB.");
  const reader = request.body?.getReader(),
    chunks = [];
  let length = 0;
  if (reader) {
    try {
      for (;;) {
        const { done, value } = await reader.read();
        if (done) break;
        length += value.byteLength;
        if (length > maximum) {
          await reader.cancel();
          fail(413, "Conteúdo excede 700 KB.");
        }
        chunks.push(value);
      }
    } finally {
      reader.releaseLock();
    }
  }
  const data = new Uint8Array(length);
  let offset = 0;
  for (const chunk of chunks) {
    data.set(chunk, offset);
    offset += chunk.byteLength;
  }
  let value;
  try {
    value = JSON.parse(new TextDecoder().decode(data));
  } catch {
    fail(400, "JSON inválido.");
  }
  if (!value || Array.isArray(value) || typeof value !== "object")
    fail(400, "Envie um objeto JSON.");
  return value;
}
export function canonicalPath(path) {
  return path
    .replace(/^\/api\/v1(?=\/|$)/, "/api")
    .replace(/^\/api\/auth\/session$/, "/api/session")
    .replace(/^\/api\/libs(?=\/|$)/, "/api/libraries")
    .replace(/^\/api\/auth\/device\/poll$/, "/api/cli/poll")
    .replace(/^\/api\/auth\/device\/approve$/, "/api/cli/approve")
    .replace(/^\/api\/auth\/device$/, "/api/cli/sessions");
}
export function protectWrite(request, auth, origin) {
  if (["GET", "HEAD", "OPTIONS"].includes(request.method)) return;
  const supplied = request.headers.get("origin");
  if (
    (supplied && supplied !== origin) ||
    (!supplied && request.headers.get("sec-fetch-site") === "cross-site")
  )
    fail(403, "Origem da requisição não permitida.", "REG_PERMISSION_DENIED");
  if (auth && !auth.bearer && request.headers.get("x-csrf-token") !== auth.csrf)
    fail(
      403,
      "Token de proteção inválido. Atualize a página.",
      "REG_PERMISSION_DENIED",
    );
}
