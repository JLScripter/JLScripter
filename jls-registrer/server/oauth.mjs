import { random, hash, now, cookies } from "./auth.mjs";
import { fail } from "./http.mjs";

// Provider endpoints are fixed. Configuration cannot redirect credential-bearing requests.
export function providers(env) {
  return ["google", "github", "facebook"].filter(
    (p) =>
      env[`${p.toUpperCase()}_CLIENT_ID`] &&
      env[`${p.toUpperCase()}_CLIENT_SECRET`] &&
      (p !== "facebook" || /^v\d+\.\d+$/.test(env.FACEBOOK_API_VERSION || "")),
  );
}
export function beginOAuth(provider, { db, env, origin, secure }, req) {
  if (!providers(env).includes(provider))
    throw Object.assign(new Error("Provedor OAuth não configurado."), {
      status: 503,
    });
  const state = random(),
    verifier = random(),
    binding = random();
  db.prepare("DELETE FROM oauth WHERE expires<?").run(Date.now());
  const returnTo =
    new URL(req.url, "http://local").searchParams.get("return_to") || "/";
  const safeReturn =
    /^\/connect\?code=[A-Za-z0-9_-]{1,20}(?:&provider=(google|github|facebook))?$/.test(
      returnTo,
    )
      ? returnTo
      : "/";
  db.prepare(
    "INSERT INTO oauth(hash,provider,verifier,binding,expires,return_to) VALUES(?,?,?,?,?,?)",
  ).run(
    hash(state),
    provider,
    verifier,
    hash(binding),
    Date.now() + 600000,
    safeReturn,
  );
  const base =
    provider === "google"
      ? "https://accounts.google.com/o/oauth2/v2/auth"
      : provider === "github"
        ? "https://github.com/login/oauth/authorize"
        : `https://www.facebook.com/${env.FACEBOOK_API_VERSION}/dialog/oauth`;
  const url = new URL(base);
  url.searchParams.set("client_id", env[`${provider.toUpperCase()}_CLIENT_ID`]);
  url.searchParams.set(
    "redirect_uri",
    `${origin}/api/auth/${provider}/callback`,
  );
  url.searchParams.set("state", state);
  url.searchParams.set("response_type", "code");
  url.searchParams.set(
    "scope",
    provider === "google"
      ? "openid email profile"
      : provider === "github"
        ? "read:user user:email"
        : "email,public_profile",
  );
  if (provider !== "facebook") {
    url.searchParams.set(
      "code_challenge",
      Buffer.from(hash(verifier), "hex").toString("base64url"),
    );
    url.searchParams.set("code_challenge_method", "S256");
  }
  return {
    url: url.href,
    cookie: `jls_oauth=${binding}; Path=/api/auth; HttpOnly; SameSite=Lax; Max-Age=600${secure ? "; Secure" : ""}`,
  };
}
async function json(url, options = {}) {
  const response = await fetch(url, {
    ...options,
    signal: AbortSignal.timeout(12000),
  });
  if (!response.ok) throw new Error("O provedor recusou a autenticação.");
  return response.json();
}
export async function finishOAuth(provider, url, ctx, req) {
  const { db, env, origin } = ctx,
    state = url.searchParams.get("state") || "",
    code = url.searchParams.get("code");
  const flow = db.prepare("SELECT * FROM oauth WHERE hash=?").get(hash(state));
  if (
    !flow ||
    flow.provider !== provider ||
    flow.expires < Date.now() ||
    flow.binding !== hash(cookies(req).jls_oauth || "")
  )
    throw Object.assign(
      new Error("Login expirado ou inválido. Tente novamente."),
      { status: 400 },
    );
  db.prepare("DELETE FROM oauth WHERE hash=?").run(flow.hash);
  if (!code || code.length > 2048)
    throw Object.assign(new Error("Autorização não concedida."), {
      status: 400,
    });
  const prefix = provider.toUpperCase(),
    tokenUrl =
      provider === "google"
        ? "https://oauth2.googleapis.com/token"
        : provider === "github"
          ? "https://github.com/login/oauth/access_token"
          : `https://graph.facebook.com/${env.FACEBOOK_API_VERSION}/oauth/access_token`;
  const token = await json(tokenUrl, {
    method: "POST",
    headers: {
      "Content-Type": "application/x-www-form-urlencoded",
      Accept: "application/json",
    },
    body: new URLSearchParams({
      client_id: env[`${prefix}_CLIENT_ID`],
      client_secret: env[`${prefix}_CLIENT_SECRET`],
      code,
      redirect_uri: `${origin}/api/auth/${provider}/callback`,
      grant_type: "authorization_code",
      ...(provider !== "facebook" ? { code_verifier: flow.verifier } : {}),
    }),
  });
  if (!token.access_token)
    throw new Error("O provedor não retornou uma sessão válida.");
  const headers = {
    Authorization: `Bearer ${token.access_token}`,
    Accept: "application/json",
    "User-Agent": "JLS-Registrer",
  };
  let profile, email, subject, name;
  if (provider === "google") {
    profile = await json("https://openidconnect.googleapis.com/v1/userinfo", {
      headers,
    });
    if (profile.email_verified !== true)
      throw new Error("Confirme seu e-mail no Google antes de entrar.");
    email = profile.email;
    subject = profile.sub;
    name = profile.name;
  } else if (provider === "github") {
    profile = await json("https://api.github.com/user", { headers });
    const emails = await json("https://api.github.com/user/emails", {
      headers,
    });
    email = emails.find((e) => e.primary && e.verified)?.email;
    subject = String(profile.id);
    name = profile.name || profile.login;
  } else {
    profile = await json(
      `https://graph.facebook.com/${env.FACEBOOK_API_VERSION}/me?fields=id,name,email`,
      { headers },
    );
    email = profile.email;
    subject = profile.id;
    name = profile.name;
  }
  if (!subject || !email || !String(email).includes("@"))
    throw new Error("O provedor precisa compartilhar um e-mail confirmado.");
  email = email.toLowerCase().trim();
  const linked = db
    .prepare("SELECT user_id FROM identities WHERE provider=? AND subject=?")
    .get(provider, subject);
  if (linked)
    return {
      ...db.prepare("SELECT * FROM users WHERE id=?").get(linked.user_id),
      oauthReturnTo: flow.return_to,
    };
  // Never silently merge an existing password account based on an OAuth email.
  if (db.prepare("SELECT id FROM users WHERE email=?").get(email))
    throw Object.assign(
      new Error(
        "Este e-mail já tem uma conta. Entre com a senha original; vinculação de contas ainda não está disponível.",
      ),
      { status: 409 },
    );
  // Provider identity is not yet a Registry profile. Registration must be explicit.
  const secret = random();
  db.prepare("DELETE FROM registrations WHERE expires<?").run(Date.now());
  db.prepare("INSERT INTO registrations VALUES(?,?,?,?,?,?,?,?)").run(
    hash(secret),
    provider,
    String(subject),
    email,
    String(name || email.split("@")[0]).slice(0, 80),
    random(),
    flow.return_to,
    Date.now() + 600000,
  );
  return {
    requiresRegistration: true,
    cookie: `jls_registration=${secret}; Path=/api; HttpOnly; SameSite=Lax; Max-Age=600${ctx.secure ? "; Secure" : ""}`,
  };
}

export function pendingRegistration(db, req) {
  const row = db
    .prepare("SELECT * FROM registrations WHERE hash=? AND expires>?")
    .get(hash(cookies(req).jls_registration || ""), Date.now());
  if (!row)
    fail(
      410,
      "Cadastro social expirado. Inicie o login novamente.",
      "REG_AUTH_REGISTRATION_EXPIRED",
    );
  return row;
}
export function completeRegistration(db, req, data) {
  const pending = pendingRegistration(db, req),
    name = typeof data.name === "string" ? data.name.trim() : "";
  if (req.headers["x-csrf-token"] !== pending.csrf)
    fail(403, "Confirmação de cadastro inválida.", "REG_PERMISSION_DENIED");
  if (name.length < 2 || name.length > 80)
    fail(400, "Informe um nome de 2 a 80 caracteres.");
  if (
    db.prepare("SELECT 1 FROM users WHERE email=?").get(pending.email) ||
    db
      .prepare("SELECT 1 FROM identities WHERE provider=? AND subject=?")
      .get(pending.provider, pending.subject)
  )
    fail(
      409,
      "Esta identidade já possui um perfil. Entre novamente.",
      "REG_AUTH_PROFILE_EXISTS",
    );
  const user = { id: random(16), email: pending.email, name, created: now() };
  db.prepare("INSERT INTO users VALUES(?,?,?,?,?)").run(
    user.id,
    user.email,
    name,
    null,
    user.created,
  );
  db.prepare("INSERT INTO identities VALUES(?,?,?)").run(
    pending.provider,
    pending.subject,
    user.id,
  );
  db.prepare("DELETE FROM registrations WHERE hash=?").run(pending.hash);
  return { ...user, oauthReturnTo: pending.return_to };
}
