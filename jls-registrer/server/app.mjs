import { createServer } from "node:http";
import { readFile } from "node:fs/promises";
import { resolve, sep, extname } from "node:path";
import { fileURLToPath } from "node:url";
import { openDatabase } from "./database.mjs";
import {
  hash,
  random,
  now,
  passwordHash,
  passwordMatches,
  identity,
  newSession,
  sessionCookie,
  publicUser,
  issueToken,
} from "./auth.mjs";
import {
  providers,
  beginOAuth,
  finishOAuth,
  pendingRegistration,
  completeRegistration,
} from "./oauth.mjs";
import {
  fail,
  readJson as body,
  RateLimiter,
  pagination,
  pageInfo,
} from "./http.mjs";
import { Registry } from "./registry.mjs";
import { AuditEvents } from "./events.mjs";
import { ProjectService } from "./projects.mjs";
import {
  API_PREFIX,
  REGISTRY_VERSION,
  COMMANDS,
  CAPABILITIES,
} from "../shared/contract.mjs";
import { openapi } from "./openapi.mjs";
const root = fileURLToPath(new URL("../", import.meta.url));
const official = JSON.parse(
  await readFile(new URL("../shared/catalog.json", import.meta.url), "utf8"),
);
export function createApplication({
  databasePath = resolve(root, "data/registrer.db"),
  origin = "http://127.0.0.1:5178",
  env = process.env,
  dist = resolve(root, "dist"),
} = {}) {
  const base = new URL(origin);
  if (!["https:", "http:"].includes(base.protocol) || base.origin !== origin)
    throw new Error("APP_ORIGIN deve conter somente protocolo, host e porta.");
  if (env.NODE_ENV === "production" && base.protocol !== "https:")
    throw new Error("Produção exige APP_ORIGIN HTTPS e proxy TLS.");
  const db = openDatabase(databasePath),
    secure = base.protocol === "https:",
    ctx = { db, env, origin, secure },
    limits = new RateLimiter(),
    registry = new Registry(db, official);
  function rate(req, key, max = 20) {
    limits.check(`${req.socket.remoteAddress}:${key}`, max);
  }
  let pendingPasswords = 0;
  async function passwordWork(fn) {
    if (pendingPasswords >= 4)
      fail(
        503,
        "Autenticação ocupada. Aguarde e tente novamente.",
        "AUTH_BUSY",
      );
    pendingPasswords++;
    try {
      return await fn();
    } finally {
      pendingPasswords--;
    }
  }
  const audit = new AuditEvents(db),
    projects = new ProjectService(db, audit, official);
  const event = (user, message, options) =>
    audit.record(user, message, options);
  const send = (res, status, data, headers = {}) => {
    res.writeHead(status, {
      "Content-Type": "application/json; charset=utf-8",
      "Cache-Control": "no-store",
      ...headers,
    });
    res.end(JSON.stringify(data));
  };
  async function handler(req, res) {
    res.setHeader("X-Content-Type-Options", "nosniff");
    res.setHeader("Referrer-Policy", "same-origin");
    res.setHeader("X-Frame-Options", "DENY");
    res.setHeader(
      "Permissions-Policy",
      "camera=(), microphone=(), geolocation=()",
    );
    res.setHeader(
      "Content-Security-Policy",
      "default-src 'self'; script-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' data:; connect-src 'self'; font-src 'self'; frame-ancestors 'none'; base-uri 'none'; form-action 'self'",
    );
    const requestId = random(12);
    res.setHeader("X-Request-ID", requestId);
    let v1 = false;
    try {
      if (req.url.length > 8192) fail(414, "URL muito longa.");
      const url = new URL(req.url, "http://local"),
        originalPath = url.pathname,
        method = req.method,
        auth = identity(req, db);
      v1 = originalPath.startsWith(`${API_PREFIX}/`);
      let path = v1
        ? "/api" + originalPath.slice(API_PREFIX.length)
        : originalPath;
      path = path
        .replace(/^\/api\/auth\/session$/, "/api/session")
        .replace(/^\/api\/libs(?=\/|$)/, "/api/libraries")
        .replace(/^\/api\/auth\/device\/poll$/, "/api/cli/poll")
        .replace(/^\/api\/auth\/device\/approve$/, "/api/cli/approve")
        .replace(/^\/api\/auth\/device$/, "/api/cli/sessions");

      const write = !["GET", "HEAD", "OPTIONS"].includes(method);
      if (path.startsWith("/api/") && write) {
        const supplied = req.headers.origin;
        if (supplied && supplied !== origin)
          fail(403, "Origem da requisição não permitida.");
        if (!supplied && req.headers["sec-fetch-site"] === "cross-site")
          fail(403, "Requisição entre sites não permitida.");
        if (auth && !auth.bearer && req.headers["x-csrf-token"] !== auth.csrf)
          fail(
            403,
            "Sessão expirada ou token de proteção inválido. Atualize a página.",
          );
      }
      const requireUser = () =>
        auth?.user ||
        fail(
          401,
          "Sessão ausente, expirada ou revogada. Execute jlsr login.",
          "REG_AUTH_REQUIRED",
        );
      const requireBrowser = () => {
        const user = requireUser();
        if (auth.bearer)
          fail(
            403,
            "Esta operação exige uma sessão no navegador.",
            "BROWSER_SESSION_REQUIRED",
          );
        return user;
      };
      if (auth?.bearer && path.startsWith("/api/")) {
        const scope = !write
          ? "registry.read"
          : path === "/api/connection"
            ? null
            : /^\/api\/(apis|deployments)(\/|$)/.test(path)
              ? "api.write"
              : /^\/api\/libraries(\/|$)/.test(path)
                ? "lib.write"
                : "settings.write";
        if (scope && !auth.scopes.includes(scope))
          fail(
            403,
            "Esta chave não possui a permissão " + scope + ".",
            "REG_PERMISSION_SCOPE_REQUIRED",
          );
      }
      res.setHeader("JLS-Registry-Version", REGISTRY_VERSION);
      if (secure)
        res.setHeader("Strict-Transport-Security", "max-age=31536000");
      if (path === "/api/openapi.json" && method === "GET")
        return send(res, 200, openapi);
      if (path === "/api/commands" && method === "GET")
        return send(res, 200, {
          commands: COMMANDS,
          version: REGISTRY_VERSION,
          capabilities: CAPABILITIES,
        });
      if (path === "/api/registry/cli/release" && method === "GET")
        return send(res, 200, {
          version: REGISTRY_VERSION,
          channel: "local",
          downloadURL: null,
          updateAvailable: null,
          reason: "Canal público de distribuição da CLI ainda não configurado.",
        });
      if (path === "/api/me" && method === "GET") {
        const user = requireUser();
        return send(res, 200, {
          user: publicUser(user),
          capabilities: CAPABILITIES,
          session: auth.bearer
            ? (() => {
                const t = db
                  .prepare(
                    "SELECT provider,device_name,platform,expires FROM tokens WHERE id=?",
                  )
                  .get(auth.tokenId);
                return {
                  provider: t.provider,
                  deviceName: t.device_name,
                  platform: t.platform,
                  expires: t.expires,
                };
              })()
            : { provider: null, deviceName: "Navegador", expires: null },
        });
      }
      if (path === "/api/projects" && method === "GET")
        return send(res, 200, projects.list(requireUser(), url.searchParams));
      if (path === "/api/security/sessions" && method === "GET") {
        const user = requireUser();
        return send(res, 200, {
          sessions: db
            .prepare(
              "SELECT id,label,device_name,platform,provider,created,last_used,expires,scopes FROM tokens WHERE user_id=? AND expires>? AND revoked_at IS NULL ORDER BY created DESC",
            )
            .all(user.id, Date.now())
            .map((s) => ({ ...s, scopes: JSON.parse(s.scopes) })),
        });
      }
      if (path === "/api/settings" && method === "GET")
        return send(res, 200, projects.settings(requireUser()));
      if (path === "/api/settings" && method === "PATCH") {
        const user = requireUser(),
          data = await body(req);
        return send(
          res,
          200,
          projects.perform(
            user,
            req.headers["idempotency-key"],
            "settings.update",
            data,
            () => projects.updateSettings(user, data),
          ),
        );
      }
      if (path === "/api/events/stream" && method === "GET") {
        requireUser();
        return audit.stream(req, res, auth);
      }
      if (path === "/api/apis" && method === "POST") {
        rate(req, "api-publish", 40);
        const user = requireUser(),
          data = await body(req);
        return send(
          res,
          201,
          projects.perform(
            user,
            req.headers["idempotency-key"],
            "api.publish",
            data,
            () => projects.publishApi(user, data),
          ),
        );
      }
      const projectRoute =
        /^\/api\/(apis|libraries)\/([a-zA-Z0-9_-]+)(?:\/(status|check|port|start|stop|restart|enable|disable|delete|restore|deprecate|setting|logs|share|deployments|decrypt))?$/.exec(
          path,
        );
      if (
        projectRoute &&
        (projectRoute[1] === "apis" ||
          projectRoute[3] ||
          method === "PATCH" ||
          method === "DELETE")
      ) {
        const user = requireUser(),
          type = projectRoute[1] === "apis" ? "api" : "lib",
          ref = projectRoute[2],
          action = projectRoute[3] || "status";
        if (method === "GET" && ["status", "setting"].includes(action))
          return send(res, 200, {
            project: projects.view(projects.find(user, ref, type)),
          });
        if (method === "GET" && action === "check")
          return send(res, 200, projects.check(user, ref, type));
        if (action === "decrypt" && method === "POST") {
          projects.find(user, ref, type);
          await body(req);
          fail(
            503,
            "Criptografia/descriptografia de artefatos ainda não implementada. Nenhum arquivo foi criado.",
            "REG_CRYPTO_UNAVAILABLE",
          );
        }
        if (method === "GET" && action === "deployments" && type === "api") {
          const row = projects.find(user, ref, type),
            page = pagination(url.searchParams);
          return send(res, 200, {
            deployments: db
              .prepare(
                "SELECT id,entry,status,created,sha256 FROM deployments WHERE project_id=? AND owner=? ORDER BY created DESC,rowid DESC LIMIT ? OFFSET ?",
              )
              .all(row.id, user.id, page.limit, page.offset),
            pagination: pageInfo(
              db
                .prepare(
                  "SELECT count(*) AS n FROM deployments WHERE project_id=? AND owner=?",
                )
                .get(row.id, user.id).n,
              page,
            ),
          });
        }
        if (method === "GET" && action === "port" && type === "api") {
          const row = projects.find(user, ref, type);
          return send(res, 200, {
            projectId: row.id,
            internalPort: null,
            publicProtocol: null,
            publicURL: null,
            reason: "REG_RUNTIME_NOT_CONFIGURED",
          });
        }
        if (action === "logs" && method === "GET") {
          const row = projects.find(user, ref, type);
          if (type === "api")
            fail(
              503,
              "Logs de runtime indisponíveis: não há runner configurado.",
              "REG_RUNTIME_NOT_CONFIGURED",
            );
          const page = pagination(url.searchParams);
          return send(res, 200, {
            events: db
              .prepare(
                "SELECT id,message,created,kind FROM events WHERE owner=? AND target=? ORDER BY rowid DESC LIMIT ? OFFSET ?",
              )
              .all(user.id, row.id, page.limit, page.offset),
          });
        }
        if (action === "share") {
          projects.find(user, ref, type);
          fail(
            503,
            "Compartilhamento e ACL ainda não implementados.",
            "REG_PERMISSION_SHARING_UNAVAILABLE",
          );
        }
        if (method === "PATCH" && !projectRoute[3]) {
          const data = await body(req);
          return send(res, 200, {
            project: projects.perform(
              user,
              req.headers["idempotency-key"],
              "project.update:" + ref,
              data,
              () => projects.update(user, ref, type, data),
            ),
          });
        }
        if ((method === "POST" && projectRoute[3]) || method === "DELETE") {
          const data = method === "DELETE" ? {} : await body(req),
            operation = method === "DELETE" ? "delete" : action;
          const project = projects.perform(
            user,
            req.headers["idempotency-key"],
            type + ":" + ref + ":" + operation,
            data,
            () => projects.action(user, ref, type, operation, data),
          );
          return send(res, 200, { project });
        }
      }
      if (path === "/api/health" && method === "GET")
        return send(res, 200, {
          ok: true,
          service: "JLS Registrer",
          version: REGISTRY_VERSION,
          status: "ok",
          registry: "online",
          capabilities: CAPABILITIES,
          providers: providers(env),
          runnerConfigured: false,
          hosting: "not-configured",
        });
      if (path === "/api/session" && method === "GET")
        return send(res, 200, {
          user: publicUser(auth?.user),
          csrf: auth?.csrf || null,
        });
      if (path === "/api/connection" && method === "DELETE") {
        requireUser();
        if (!auth.bearer) fail(400, "Use esta operação com a chave da CLI.");
        db.prepare("UPDATE tokens SET revoked_at=? WHERE hash=?").run(
          now(),
          hash(req.headers.authorization.slice(7)),
        );
        event(auth.user, "Conexão revogada.", { kind: "security.changed" });
        return send(res, 200, { ok: true });
      }
      if (path === "/api/libraries" && method === "GET")
        return send(res, 200, registry.list(url.searchParams));
      const detail = /^\/api\/libraries\/([a-z][a-z0-9_-]{1,63})$/.exec(path);
      if (detail && method === "GET")
        return send(res, 200, {
          library: registry.get(detail[1], url.searchParams.get("version")),
        });
      if (path === "/api/auth/registration" && method === "GET") {
        const p = pendingRegistration(db, req);
        return send(res, 200, {
          name: p.name,
          email: p.email,
          provider: p.provider,
          csrf: p.csrf,
        });
      }
      if (path === "/api/auth/registration" && method === "POST") {
        rate(req, "registration", 8);
        const data = await body(req);
        const user = audit.transaction(() => {
          const user = completeRegistration(db, req, data);
          event(user, "Perfil social criado.", { kind: "account.created" });
          return user;
        });
        const session = newSession(db, user, secure);
        return send(
          res,
          201,
          {
            user: session.user,
            csrf: session.csrf,
            returnTo: user.oauthReturnTo,
          },
          {
            "Set-Cookie": [
              session.cookie,
              `jls_registration=; Path=/api; HttpOnly; SameSite=Lax; Max-Age=0${secure ? "; Secure" : ""}`,
            ],
          },
        );
      }
      if (path === "/api/auth/register" && method === "POST") {
        rate(req, "register", 8);
        const data = await body(req);
        const email = String(data.email || "")
            .trim()
            .toLowerCase(),
          name = String(data.name || "").trim(),
          password = data.password;
        if (
          !/^[^\s@]+@[^\s@]+\.[^\s@]+$/.test(email) ||
          email.length > 254 ||
          name.length < 2 ||
          name.length > 80 ||
          typeof password !== "string" ||
          password.length < 12 ||
          password.length > 128
        )
          fail(
            400,
            "Informe nome, e-mail válido e senha de 12 a 128 caracteres.",
          );
        if (db.prepare("SELECT id FROM users WHERE email=?").get(email))
          fail(409, "Este e-mail já está cadastrado. Entre na sua conta.");
        const user = { id: random(16), name, email, created: now() },
          encoded = await passwordWork(() => passwordHash(password));
        // Recheck after the asynchronous KDF to handle simultaneous registrations.
        if (db.prepare("SELECT id FROM users WHERE email=?").get(email))
          fail(409, "Este e-mail já está cadastrado.");
        db.prepare("INSERT INTO users VALUES(?,?,?,?,?)").run(
          user.id,
          email,
          name,
          encoded,
          user.created,
        );
        event(user, "Conta criada. Bem-vindo ao JLS Registrer.");
        const session = newSession(db, user, secure);
        return send(
          res,
          201,
          { user: session.user, csrf: session.csrf },
          { "Set-Cookie": session.cookie },
        );
      }
      if (path === "/api/auth/login" && method === "POST") {
        rate(req, "login", 20);
        const data = await body(req);
        if (typeof data.password !== "string" || data.password.length > 128)
          fail(400, "Senha inválida.");
        const user = db.prepare("SELECT * FROM users WHERE email=?").get(
          String(data.email || "")
            .trim()
            .toLowerCase(),
        );
        if (
          !(await passwordWork(() =>
            passwordMatches(data.password, user?.password),
          ))
        )
          fail(401, "E-mail ou senha incorretos.");
        const session = newSession(db, user, secure);
        return send(
          res,
          200,
          { user: session.user, csrf: session.csrf },
          { "Set-Cookie": session.cookie },
        );
      }
      if (path === "/api/auth/logout" && method === "POST") {
        if (auth?.sessionHash)
          db.prepare("DELETE FROM sessions WHERE hash=?").run(auth.sessionHash);
        return send(
          res,
          200,
          { ok: true },
          { "Set-Cookie": sessionCookie("", secure, 0) },
        );
      }
      const oauth = /^\/api\/auth\/(google|github|facebook)(\/callback)?$/.exec(
        path,
      );
      if (oauth && method === "GET") {
        rate(req, "oauth", 30);
        if (!oauth[2]) {
          const result = beginOAuth(oauth[1], ctx, req);
          res.writeHead(302, {
            Location: result.url,
            "Set-Cookie": result.cookie,
            "Cache-Control": "no-store",
          });
          return res.end();
        }
        try {
          const user = await finishOAuth(oauth[1], url, ctx, req);
          if (user.requiresRegistration) {
            res.writeHead(302, {
              Location: `${origin}/?registration=required`,
              "Cache-Control": "no-store",
              "Set-Cookie": [
                user.cookie,
                `jls_oauth=; Path=/api/auth; HttpOnly; SameSite=Lax; Max-Age=0${secure ? "; Secure" : ""}`,
              ],
            });
            return res.end();
          }
          const session = newSession(db, user, secure);
          res.writeHead(302, {
            Location:
              user.oauthReturnTo && user.oauthReturnTo !== "/"
                ? `${origin}${user.oauthReturnTo}`
                : `${origin}/?login=success`,
            "Set-Cookie": [
              session.cookie,
              `jls_oauth=; Path=/api/auth; HttpOnly; SameSite=Lax; Max-Age=0${secure ? "; Secure" : ""}`,
            ],
          });
          return res.end();
        } catch (e) {
          res.writeHead(302, {
            Location: `${origin}/?auth_error=${encodeURIComponent(e.status ? e.message : "Não foi possível concluir o login social. Tente novamente.")}`,
          });
          return res.end();
        }
      }
      if (path === "/api/account" && method === "GET") {
        const user = requireUser();
        const stats = {
          libraries: registry.count(user.id),
          deployments: db
            .prepare(
              "SELECT count(*) AS n FROM projects WHERE owner_id=? AND type='api' AND deleted_at IS NULL",
            )
            .get(user.id).n,
          tokens: db
            .prepare(
              "SELECT count(*) AS n FROM tokens WHERE user_id=? AND expires>? AND revoked_at IS NULL",
            )
            .get(user.id, Date.now()).n,
          events: db
            .prepare("SELECT count(*) AS n FROM events WHERE owner=?")
            .get(user.id).n,
        };
        return send(res, 200, {
          user: publicUser(user),
          libraries: registry.community(user.id),
          deployments: db
            .prepare(
              "SELECT p.*,d.entry,d.sha256 FROM projects p LEFT JOIN deployments d ON d.id=p.active_deployment_id WHERE p.owner_id=? AND p.type='api' AND p.deleted_at IS NULL ORDER BY p.created_at DESC,p.id ASC LIMIT 100",
            )
            .all(user.id)
            .map((row) => ({
              ...projects.view(row),
              entry: row.entry,
              sha256: row.sha256,
              created: row.created_at,
            })),
          settings: projects.settings(user),
          events: db
            .prepare(
              "SELECT id,message,created FROM events WHERE owner=? ORDER BY created DESC,id ASC LIMIT 100",
            )
            .all(user.id),
          tokens: db
            .prepare(
              "SELECT id,label,device_name,platform,provider,created,last_used,expires FROM tokens WHERE user_id=? AND expires>? AND revoked_at IS NULL ORDER BY created DESC",
            )
            .all(user.id, Date.now()),
          stats,
        });
      }
      if (path === "/api/events" && method === "GET") {
        const user = requireUser(),
          page = pagination(url.searchParams);
        return send(res, 200, {
          events: db
            .prepare(
              "SELECT id,message,created FROM events WHERE owner=? ORDER BY created DESC,id ASC LIMIT ? OFFSET ?",
            )
            .all(user.id, page.limit, page.offset),
          pagination: pageInfo(
            db
              .prepare("SELECT count(*) AS n FROM events WHERE owner=?")
              .get(user.id).n,
            page,
          ),
        });
      }
      if (path === "/api/account/libraries" && method === "GET") {
        const user = requireUser(),
          page = pagination(url.searchParams);
        return send(res, 200, {
          libraries: registry.community(user.id, page),
          pagination: pageInfo(registry.count(user.id), page),
        });
      }
      if (path === "/api/profile" && method === "PATCH") {
        const user = requireUser(),
          data = await body(req),
          name = String(data.name || "").trim();
        if (name.length < 2 || name.length > 80)
          fail(400, "O nome deve ter de 2 a 80 caracteres.");
        db.prepare("UPDATE users SET name=? WHERE id=?").run(name, user.id);
        return send(res, 200, { user: publicUser({ ...user, name }) });
      }
      if (path === "/api/libraries" && method === "POST") {
        const user = requireUser();
        rate(req, "publish", 40);
        const data = await body(req);
        return send(
          res,
          201,
          projects.perform(
            user,
            req.headers["idempotency-key"],
            "lib.publish",
            data,
            () => projects.publishLibrary(user, data),
          ),
        );
      }
      const download =
        /^\/api\/libraries\/([a-z][a-z0-9_-]{1,63})\/versions(?:\/([^/]+)\/source)?$/.exec(
          path,
        );
      if (download && method === "GET") {
        if (!download[2])
          return send(
            res,
            200,
            registry.versions(download[1], url.searchParams),
          );
        registry.get(download[1], decodeURIComponent(download[2]));
        const version = db
          .prepare("SELECT * FROM versions WHERE name=? AND version=?")
          .get(download[1], decodeURIComponent(download[2]));
        if (!version) fail(404, "Versão não encontrada.");
        res.writeHead(200, {
          "Content-Type": "text/plain; charset=utf-8",
          "Content-Disposition": `attachment; filename="${download[1]}-${version.version}.jls"`,
          "X-Content-SHA256": version.sha256,
        });
        return res.end(version.code);
      }
      if (path === "/api/deployments" && method === "POST") {
        const user = requireUser(),
          data = await body(req);
        const result = projects.perform(
          user,
          req.headers["idempotency-key"],
          "api.publish",
          data,
          () => projects.publishApi(user, data),
        );
        return send(res, 201, {
          id: result.deployment.id,
          status: "draft",
          project: result.project,
          message: "Código armazenado. Runtime isolado não configurado.",
        });
      }
      const deployment = /^\/api\/deployments\/([\w-]+)(\/start)?$/.exec(path);
      if (deployment) {
        const user = requireUser(),
          item = db
            .prepare("SELECT * FROM deployments WHERE id=? AND owner=?")
            .get(deployment[1], user.id);
        if (!item) fail(404, "Projeto não encontrado.");
        if (method === "POST" && deployment[2])
          fail(
            503,
            "Execução não configurada. Conecte um servidor com isolamento, limites de recursos e runtime JLScript antes de hospedar código.",
          );
        if (method === "DELETE" && !deployment[2]) {
          projects.perform(
            user,
            req.headers["idempotency-key"],
            "api.delete:" + item.project_id,
            {},
            () => projects.action(user, item.project_id, "api", "delete"),
          );
          return send(res, 200, { ok: true });
        }
      }
      if (path === "/api/tokens" && method === "POST") {
        const user = requireBrowser(),
          data = await body(req);
        if (
          typeof data.label !== "string" ||
          !data.label.trim() ||
          data.label.length > 80
        )
          fail(400, "Informe um nome de conexão de 1 a 80 caracteres.");
        const label = data.label.trim();
        const token = issueToken(db, user, label);
        event(user, `Chave de terminal criada: ${label}.`);
        return send(res, 201, token);
      }
      const token = /^\/api\/tokens\/([\w-]+)$/.exec(path);
      if (token && method === "DELETE") {
        const user = requireUser();
        if (auth.bearer && auth.tokenId !== token[1])
          fail(
            403,
            "Use o navegador para revogar outros dispositivos.",
            "REG_PERMISSION_DENIED",
          );
        db.prepare(
          "UPDATE tokens SET revoked_at=? WHERE id=? AND user_id=?",
        ).run(now(), token[1], user.id);
        event(user, "Conexão revogada.", { kind: "security.changed" });
        return send(res, 200, { ok: true });
      }
      if (path === "/api/cli/sessions" && method === "POST") {
        rate(req, "device", 12);
        const input = await body(req);
        const provider = input.provider || null;
        if (provider && !providers(env).includes(provider))
          fail(
            503,
            "Provedor social não configurado no servidor. Configure as credenciais OAuth antes de usar este login.",
            "REG_AUTH_PROVIDER_UNAVAILABLE",
          );
        const deviceName =
          typeof input.deviceName === "string"
            ? input.deviceName.slice(0, 80)
            : "Terminal";
        const platform =
          typeof input.platform === "string"
            ? input.platform.slice(0, 30)
            : "unknown";
        db.prepare("DELETE FROM devices WHERE expires<?").run(Date.now());
        const secret = random(),
          code = random(6).toUpperCase();
        db.prepare(
          "INSERT INTO devices(hash,code,expires,provider,device_name,platform) VALUES(?,?,?,?,?,?)",
        ).run(
          hash(secret),
          code,
          Date.now() + 600000,
          provider,
          deviceName,
          platform,
        );
        return send(res, 201, {
          secret,
          code,
          verificationUrl: `${origin}/connect?code=${code}${provider ? "&provider=" + provider : ""}`,
          expiresIn: 600,
        });
      }
      if (path === "/api/cli/poll" && method === "POST") {
        rate(req, "poll", 300);
        const data = await body(req),
          device = db
            .prepare("SELECT * FROM devices WHERE hash=?")
            .get(hash(String(data.secret || "")));
        if (!device || device.expires < Date.now() || device.delivered)
          fail(410, "Conexão expirada. Inicie o login novamente.");
        if (!device.owner) return send(res, 200, { status: "pending" });
        const user = db
            .prepare("SELECT * FROM users WHERE id=?")
            .get(device.owner),
          token = issueToken(db, user, "CLI conectado pelo navegador");
        db.prepare(
          "UPDATE tokens SET device_name=?,platform=?,provider=? WHERE id=?",
        ).run(device.device_name, device.platform, device.provider, token.id);
        db.prepare("UPDATE devices SET delivered=1 WHERE hash=?").run(
          device.hash,
        );
        return send(res, 200, {
          status: "approved",
          token: token.token,
          user: publicUser(user),
          expires: token.expires,
        });
      }
      if (path === "/api/cli/approve" && method === "POST") {
        const user = requireBrowser();
        rate(req, "approve", 15);
        const data = await body(req),
          code = String(data.code || "")
            .trim()
            .toUpperCase(),
          device = db
            .prepare(
              "SELECT * FROM devices WHERE code=? AND expires>? AND owner IS NULL",
            )
            .get(code, Date.now());
        if (!device) fail(404, "Código inválido, já utilizado ou expirado.");
        db.prepare("UPDATE devices SET owner=? WHERE hash=?").run(
          user.id,
          device.hash,
        );
        event(
          user,
          "Terminal autorizado a publicar bibliotecas e salvar projetos.",
        );
        return send(res, 200, { ok: true });
      }
      if (path.startsWith("/api/")) fail(404, "Endpoint não encontrado.");
      if (!["GET", "HEAD"].includes(method)) fail(405, "Método não permitido.");
      const decoded = decodeURIComponent(path);
      if (decoded.includes("\0")) fail(400, "Caminho inválido.");
      let target = resolve(dist, `.${decoded}`);
      if (target !== dist && !target.startsWith(`${dist}${sep}`))
        fail(403, "Caminho não permitido.");
      let content;
      try {
        content = await readFile(target);
      } catch {
        if (extname(decoded)) fail(404, "Arquivo não encontrado.");
        target = resolve(dist, "index.html");
        try {
          content = await readFile(target);
        } catch {
          fail(
            503,
            "Frontend ainda não compilado. Execute npm run build ou npm run dev.",
          );
        }
      }
      const types = {
        ".html": "text/html; charset=utf-8",
        ".js": "text/javascript; charset=utf-8",
        ".css": "text/css; charset=utf-8",
        ".svg": "image/svg+xml",
        ".png": "image/png",
        ".woff2": "font/woff2",
      };
      res.writeHead(200, {
        "Content-Type": types[extname(target)] || "application/octet-stream",
        "Cache-Control": target.includes(`${sep}assets${sep}`)
          ? "public, max-age=31536000, immutable"
          : "no-cache",
      });
      res.end(method === "HEAD" ? undefined : content);
    } catch (e) {
      if (!res.headersSent) {
        if (!e.status) console.error("[registrer]", requestId, e.message);
        if (e.retryAfter) res.setHeader("Retry-After", String(e.retryAfter));
        const message = e.status
          ? e.message
          : "Não foi possível concluir a operação. Consulte os logs do servidor.";
        const code = e.code?.startsWith("REG_")
          ? e.code
          : e.status === 401
            ? "REG_AUTH_REQUIRED"
            : e.status === 403
              ? "REG_PERMISSION_DENIED"
              : e.status === 404
                ? "REG_PROJECT_NOT_FOUND"
                : e.status === 429
                  ? "REG_SECURITY_RATE_LIMITED"
                  : e.status
                    ? "REG_REQUEST_INVALID"
                    : "REG_INTERNAL_ERROR";
        send(
          res,
          e.status || 500,
          v1
            ? { error: { code, message, details: e.details || {}, requestId } }
            : { error: message, code, requestId },
        );
      } else res.end();
    }
  }
  const server = createServer(handler);
  server.requestTimeout = 20000;
  server.headersTimeout = 10000;
  server.keepAliveTimeout = 5000;
  return {
    server,
    db,
    projects,
    audit,
    close: () =>
      new Promise((resolveClose) => {
        audit.close();
        server.close(() => {
          db.close();
          resolveClose();
        });
        server.closeIdleConnections();
      }),
  };
}
