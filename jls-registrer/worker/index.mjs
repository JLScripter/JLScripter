import assets from "virtual:registry-assets";
import { handleApi } from "../server/cloud/app.mjs";
import { securityHeaders, json } from "../server/cloud/http.mjs";
import { random } from "../server/auth.mjs";
import { REGISTRY_VERSION } from "../shared/contract.mjs";

export default {
  async fetch(request, env) {
    const requestId = random(12),
      path = new URL(request.url).pathname;
    let response;
    try {
      if (path.startsWith("/api/")) response = await handleApi(request, env);
      else {
        if (!["GET", "HEAD"].includes(request.method))
          response = json(
            {
              error: {
                code: "REG_REQUEST_INVALID",
                message: "Método não permitido.",
                requestId,
              },
            },
            405,
          );
        else {
          const asset =
            assets[path] ||
            (!/\.[a-z0-9]+$/i.test(path) && assets["/index.html"]);
          response = asset
            ? new Response(
                request.method === "HEAD"
                  ? null
                  : Buffer.from(asset.data, "base64"),
                {
                  headers: {
                    "Content-Type": asset.type,
                    "Cache-Control": path.startsWith("/assets/")
                      ? "public, max-age=31536000, immutable"
                      : "no-cache",
                  },
                },
              )
            : json(
                {
                  error: {
                    code: "REG_PROJECT_NOT_FOUND",
                    message: "Arquivo não encontrado.",
                    requestId,
                  },
                },
                404,
              );
        }
      }
    } catch (error) {
      if (!error.status) console.error("[registrer]", requestId, error.message);
      const status =
        error.status || (/constraint|unique/i.test(error.message) ? 409 : 503);
      const message = error.status
        ? error.message
        : status === 409
          ? "Operação concorrente recusada; consulte o estado e tente novamente."
          : "Backend temporariamente indisponível. Nenhum sucesso foi confirmado.";
      const code = error.code?.startsWith("REG_")
        ? error.code
        : status === 401
          ? "REG_AUTH_REQUIRED"
          : status === 403
            ? "REG_PERMISSION_DENIED"
            : status === 409
              ? "REG_OPERATION_CONFLICT"
              : "REG_STORAGE_UNAVAILABLE";
      response = json(
        { error: { code, message, details: {}, requestId } },
        status,
        error.retryAfter ? { "Retry-After": String(error.retryAfter) } : {},
      );
    }
    const headers = new Headers(response.headers);
    for (const [key, value] of Object.entries(securityHeaders))
      if (!headers.has(key)) headers.set(key, value);
    headers.set("X-Request-ID", requestId);
    headers.set("JLS-Registry-Version", REGISTRY_VERSION);
    if (request.url.startsWith("https:"))
      headers.set("Strict-Transport-Security", "max-age=31536000");
    return new Response(response.body, { status: response.status, headers });
  },
};
