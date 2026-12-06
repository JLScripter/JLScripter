export function fail(status, message, code) {
  throw Object.assign(new Error(message), { status, code });
}

export function pagination(params, defaultLimit = 40) {
  const number = (key, fallback, maximum) => {
    const value = params.get(key);
    if (value === null) return fallback;
    if (!/^(0|[1-9]\d*)$/.test(value) || Number(value) > maximum)
      fail(400, `Parâmetro ${key} inválido.`, "INVALID_PAGINATION");
    return Number(value);
  };
  const limit = number("limit", defaultLimit, 100);
  if (!limit) fail(400, "limit deve ser de 1 a 100.", "INVALID_PAGINATION");
  return { limit, offset: number("offset", 0, 100000) };
}

export function pageInfo(total, { limit, offset }) {
  return {
    total,
    limit,
    offset,
    nextOffset: offset + limit < total ? offset + limit : null,
  };
}

export class RateLimiter {
  constructor({ maximumEntries = 5000, clock = Date.now } = {}) {
    this.entries = new Map();
    this.maximumEntries = maximumEntries;
    this.clock = clock;
  }
  check(key, maximum, duration = 600000) {
    const time = this.clock();
    let item = this.entries.get(key);
    if (!item || item.until <= time) {
      if (this.entries.size >= this.maximumEntries) {
        for (const [id, value] of this.entries)
          if (value.until <= time) this.entries.delete(id);
        if (!this.entries.has(key) && this.entries.size >= this.maximumEntries)
          fail(
            503,
            "Servidor ocupado. Aguarde e tente novamente.",
            "RATE_LIMIT_CAPACITY",
          );
      }
      item = { count: 0, until: time + duration };
      this.entries.set(key, item);
    }
    if (++item.count > maximum) {
      const error = Object.assign(
        new Error("Muitas tentativas. Aguarde alguns minutos."),
        {
          status: 429,
          code: "RATE_LIMITED",
          retryAfter: Math.ceil((item.until - time) / 1000),
        },
      );
      throw error;
    }
  }
}

export async function readJson(req) {
  const type = String(req.headers["content-type"] || "")
    .split(";")[0]
    .trim()
    .toLowerCase();
  if (type !== "application/json")
    fail(415, "Envie conteúdo application/json.", "UNSUPPORTED_MEDIA_TYPE");
  const chunks = [];
  let length = 0;
  for await (const chunk of req) {
    length += chunk.length;
    if (length > 700 * 1024)
      fail(413, "Conteúdo excede o limite de 700 KB.", "BODY_TOO_LARGE");
    chunks.push(chunk);
  }
  let value;
  try {
    value = JSON.parse(Buffer.concat(chunks).toString("utf8"));
  } catch {
    fail(400, "JSON inválido.", "INVALID_JSON");
  }
  if (!value || Array.isArray(value) || typeof value !== "object")
    fail(400, "Envie um objeto JSON.", "INVALID_JSON");
  return value;
}
