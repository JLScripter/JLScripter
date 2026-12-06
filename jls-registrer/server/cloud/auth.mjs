import { random, hash, now, publicUser } from "../auth.mjs";
import { fail } from "../http.mjs";

// These headers are supplied/stripped by Sites dispatch, never by a browser client.
// The Worker must not be deployed to a separate untrusted origin without that boundary.
export function platformIdentity(request) {
  const id = request.headers.get("oai-authenticated-user-id");
  const email = request.headers.get("oai-authenticated-user-email");
  if (!id || !email || id.length > 200 || email.length > 254) return null;
  let name =
    request.headers.get("oai-authenticated-user-full-name") ||
    email.split("@")[0];
  if (
    request.headers.get("oai-authenticated-user-full-name-encoding") ===
    "percent-encoded-utf-8"
  ) {
    try {
      name = decodeURIComponent(name);
    } catch {
      name = email.split("@")[0];
    }
  }
  return {
    subject: id,
    email: email.toLowerCase().trim(),
    name: name.slice(0, 80),
  };
}
export function cookieValue(request, name) {
  return (
    (request.headers.get("cookie") || "")
      .split(";")
      .map((v) => v.trim())
      .find((v) => v.startsWith(name + "="))
      ?.slice(name.length + 1) || ""
  );
}
export async function authenticate(request, db) {
  const authorization = request.headers.get("authorization");
  if (authorization) {
    const match = /^Bearer ([A-Za-z0-9_-]{20,})$/.exec(authorization);
    if (!match) return null;
    const row = await db.get(
      `SELECT t.*,u.name,u.email,u.created AS user_created FROM tokens t
      JOIN users u ON u.id=t.user_id WHERE t.hash=? AND t.expires>? AND t.revoked_at IS NULL`,
      hash(match[1]),
      Date.now(),
    );
    if (!row) return null;
    return {
      user: {
        id: row.user_id,
        name: row.name,
        email: row.email,
        created: row.user_created,
      },
      bearer: true,
      tokenId: row.id,
      scopes: JSON.parse(row.scopes),
      session: {
        provider: row.provider,
        deviceName: row.device_name,
        platform: row.platform,
        expires: row.expires,
      },
    };
  }
  const identity = platformIdentity(request);
  if (!identity) return null;
  const row = await db.get(
    `SELECT a.csrf,u.* FROM hosted_accounts a JOIN users u ON u.id=a.user_id WHERE a.subject=?`,
    identity.subject,
  );
  return row
    ? {
        user: publicUser(row),
        csrf: row.csrf,
        bearer: false,
        subject: identity.subject,
        session: {
          provider: "chatgpt",
          deviceName: "Navegador",
          expires: null,
        },
      }
    : null;
}
export function requireUser(auth) {
  return (
    auth?.user ||
    fail(
      401,
      "Sessão ausente, expirada ou revogada. Execute jlsr login.",
      "REG_AUTH_REQUIRED",
    )
  );
}
export function requireBrowser(auth) {
  const user = requireUser(auth);
  if (auth.bearer)
    fail(
      403,
      "Esta operação exige autorização no navegador.",
      "REG_PERMISSION_DENIED",
    );
  return user;
}
export function tokenPlan(user, label, device = {}) {
  const token = {
    id: random(12),
    token: random(),
    label,
    expires: Date.now() + 90 * 86400000,
  };
  return {
    token,
    statement: [
      "INSERT INTO tokens(id,hash,user_id,label,created,expires,device_name,platform,provider) VALUES(?,?,?,?,?,?,?,?,?)",
      [
        token.id,
        hash(token.token),
        user.id,
        label,
        now(),
        token.expires,
        device.device_name || "Terminal",
        device.platform || "unknown",
        device.provider || null,
      ],
    ],
  };
}
export const tokenQuota = (user) => [
  "(SELECT count(*) FROM tokens WHERE user_id=? AND expires>? AND revoked_at IS NULL)<20",
  [user.id, Date.now()],
];
