import {
  randomBytes,
  createHash,
  scrypt as derive,
  timingSafeEqual,
} from "node:crypto";
import { promisify } from "node:util";
const scrypt = promisify(derive);
export const random = (bytes = 32) => randomBytes(bytes).toString("base64url");
export const hash = (value) => createHash("sha256").update(value).digest("hex");
export const now = () => new Date().toISOString();
export async function passwordHash(password) {
  const salt = random(16);
  return `${salt}:${(await scrypt(password, salt, 64, { N: 16384, r: 8, p: 1 })).toString("hex")}`;
}
export async function passwordMatches(password, stored) {
  const [salt, expected] = (stored || "invalid:").split(":");
  const actual = await scrypt(password, salt, 64, { N: 16384, r: 8, p: 1 });
  const target = Buffer.from(expected, "hex");
  return target.length === actual.length && timingSafeEqual(target, actual);
}
export function publicUser(user) {
  return user
    ? { id: user.id, name: user.name, email: user.email, created: user.created }
    : null;
}
export function cookies(req) {
  return Object.fromEntries(
    (req.headers.cookie || "")
      .split(";")
      .filter((x) => x.includes("="))
      .map((x) => {
        const i = x.indexOf("=");
        return [x.slice(0, i).trim(), x.slice(i + 1)];
      }),
  );
}
export function sessionCookie(value, secure, maxAge = 604800) {
  return `jls_session=${value}; Path=/; HttpOnly; SameSite=Lax; Max-Age=${maxAge}${secure ? "; Secure" : ""}`;
}
export function newSession(db, user, secure) {
  const token = random(),
    csrf = random();
  db.prepare("DELETE FROM sessions WHERE expires<?").run(Date.now());
  db.prepare("INSERT INTO sessions VALUES(?,?,?,?)").run(
    hash(token),
    user.id,
    csrf,
    Date.now() + 604800000,
  );
  return { cookie: sessionCookie(token, secure), user: publicUser(user), csrf };
}
export function identity(req, db) {
  const bearer = /^Bearer ([A-Za-z0-9_-]{20,})$/.exec(
    req.headers.authorization || "",
  );
  if (bearer) {
    const token = db
      .prepare(
        "SELECT * FROM tokens WHERE hash=? AND expires>? AND revoked_at IS NULL",
      )
      .get(hash(bearer[1]), Date.now());
    if (!token) return null;
    db.prepare("UPDATE tokens SET last_used=? WHERE id=?").run(now(), token.id);
    return {
      user: db.prepare("SELECT * FROM users WHERE id=?").get(token.user_id),
      bearer: true,
      tokenId: token.id,
      scopes: JSON.parse(token.scopes),
    };
  }
  if (req.headers.authorization) return null;
  const session = db
    .prepare("SELECT * FROM sessions WHERE hash=? AND expires>?")
    .get(hash(cookies(req).jls_session || ""), Date.now());
  return session
    ? {
        user: db.prepare("SELECT * FROM users WHERE id=?").get(session.user_id),
        csrf: session.csrf,
        sessionHash: session.hash,
      }
    : null;
}
export function issueToken(db, user, label) {
  if (
    db
      .prepare(
        "SELECT count(*) AS n FROM tokens WHERE user_id=? AND expires>? AND revoked_at IS NULL",
      )
      .get(user.id, Date.now()).n >= 20
  ) {
    throw Object.assign(
      new Error(
        "Limite de 20 conexões ativas. Revogue uma chave antes de criar outra.",
      ),
      { status: 409, code: "TOKEN_QUOTA" },
    );
  }
  const token = random(),
    id = random(12),
    expires = Date.now() + 90 * 86400000;
  db.prepare(
    "INSERT INTO tokens(id,hash,user_id,label,created,expires) VALUES(?,?,?,?,?,?)",
  ).run(id, hash(token), user.id, label, now(), expires);
  return { id, token, label, expires };
}
