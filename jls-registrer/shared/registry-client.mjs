import { API_PREFIX, CLI_VERSION } from "./contract.mjs";

export class RegistryError extends Error {
  constructor(
    message,
    {
      status = 0,
      code = "REG_NETWORK_UNAVAILABLE",
      requestId = null,
      details = {},
    } = {},
  ) {
    super(message);
    Object.assign(this, { status, code, requestId, details });
  }
}
const aliases = (path) =>
  path
    .replace(/^\/session(?=\?|$)/, "/auth/session")
    .replace(/^\/libraries(?=\/|\?|$)/, "/libs")
    .replace(/^\/cli\/sessions(?=\?|$)/, "/auth/device")
    .replace(/^\/cli\/poll(?=\?|$)/, "/auth/device/poll")
    .replace(/^\/cli\/approve(?=\?|$)/, "/auth/device/approve");
export class RegistryClient {
  constructor({
    baseUrl = "",
    token = null,
    csrf = null,
    fetcher = globalThis.fetch.bind(globalThis),
    timeout = 15000,
    jlsVersion = null,
  } = {}) {
    Object.assign(this, {
      baseUrl: baseUrl.replace(/\/$/, ""),
      token,
      csrf,
      fetcher,
      timeout,
      jlsVersion,
    });
  }
  async request(
    path,
    {
      method = "GET",
      data,
      csrf = this.csrf,
      anonymous = false,
      raw = false,
      signal,
      idempotencyKey,
    } = {},
  ) {
    const url = `${this.baseUrl}${API_PREFIX}${aliases(path)}`;
    for (let attempt = 0; attempt < 2; attempt++) {
      let response;
      try {
        response = await this.fetcher(url, {
          method,
          credentials: "same-origin",
          redirect: "error",
          headers: {
            "JLSR-CLI-Version": CLI_VERSION,
            ...(this.jlsVersion ? { "JLScript-Version": this.jlsVersion } : {}),
            ...(!anonymous && this.token
              ? { Authorization: `Bearer ${this.token}` }
              : {}),
            ...(data !== undefined
              ? { "Content-Type": "application/json" }
              : {}),
            ...(csrf ? { "X-CSRF-Token": csrf } : {}),
            ...(idempotencyKey ? { "Idempotency-Key": idempotencyKey } : {}),
          },
          ...(data !== undefined ? { body: JSON.stringify(data) } : {}),
          signal: signal
            ? AbortSignal.any([signal, AbortSignal.timeout(this.timeout)])
            : AbortSignal.timeout(this.timeout),
        });
      } catch {
        if (
          (method === "GET" || idempotencyKey) &&
          !signal?.aborted &&
          attempt === 0
        ) {
          await new Promise((r) => setTimeout(r, 150));
          continue;
        }
        throw new RegistryError(
          "JLS Registry indisponível. Nenhum sucesso foi confirmado; confira o servidor e consulte o estado antes de repetir.",
        );
      }
      if (raw && response.ok) return response;
      const body = await response.json().catch(() => null);
      if (response.ok && body) return body;
      const error = body?.error;
      if (
        method === "GET" &&
        [502, 503, 504].includes(response.status) &&
        attempt === 0
      ) {
        await new Promise((r) => setTimeout(r, 150));
        continue;
      }
      throw new RegistryError(
        typeof error === "object" && error
          ? error.message
          : typeof error === "string"
            ? error
            : "Backend indisponível ou resposta incompatível.",
        {
          status: response.status,
          code: error?.code || body?.code || "REG_RESPONSE_INVALID",
          requestId:
            error?.requestId ||
            body?.requestId ||
            response.headers.get("x-request-id"),
          details: error?.details,
        },
      );
    }
  }
  me() {
    return this.request("/me");
  }
  projects(params = {}) {
    return this.request(`/projects?${new URLSearchParams(params)}`);
  }
  project(name, type) {
    return this.request(
      `/${type === "api" ? "apis" : "libs"}/${encodeURIComponent(name)}/status`,
    );
  }
  projectCheck(name, type) {
    return this.request(
      `/${type === "api" ? "apis" : "libs"}/${encodeURIComponent(name)}/check`,
    );
  }
  projectAction(name, type, action, data = {}, idempotencyKey) {
    return this.request(
      `/${type === "api" ? "apis" : "libs"}/${encodeURIComponent(name)}/${action}`,
      { method: "POST", data, idempotencyKey },
    );
  }
  sendApi(data, idempotencyKey) {
    return this.request("/apis", { method: "POST", data, idempotencyKey });
  }
  publishLibrary(data, idempotencyKey) {
    return this.request("/libs", { method: "POST", data, idempotencyKey });
  }
  settings() {
    return this.request("/settings");
  }
  updateSettings(data, idempotencyKey) {
    return this.request("/settings", { method: "PATCH", data, idempotencyKey });
  }
  security() {
    return this.request("/security/sessions");
  }
}
