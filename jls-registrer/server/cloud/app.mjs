import { hash, random, now, publicUser } from "../auth.mjs";
import { fail, pagination, pageInfo } from "../http.mjs";
import {
  API_PREFIX,
  REGISTRY_VERSION,
  CAPABILITIES,
  COMMANDS,
} from "../../shared/contract.mjs";
import { openapi } from "../openapi.mjs";
import { CloudDatabase } from "./database.mjs";
import { CloudCatalog } from "./catalog.mjs";
import { CloudProjects } from "./projects.mjs";
import {
  platformIdentity,
  authenticate,
  requireUser,
  requireBrowser,
  cookieValue,
  tokenPlan,
  tokenQuota,
} from "./auth.mjs";
import { json, readBody, canonicalPath, protectWrite } from "./http.mjs";
import { eventStream } from "./events.mjs";

const signin = (returnTo) =>
  `/signin-with-chatgpt?return_to=${encodeURIComponent(returnTo)}`;
const cookieName = "__Host-jls_registration_csrf";
const csrfCookie = (value, age = 600) =>
  `${cookieName}=${value}; Path=/; Secure; HttpOnly; SameSite=Strict; Max-Age=${age}`;

export async function handleApi(request, env) {
  const url = new URL(request.url),
    path = canonicalPath(url.pathname),
    method = request.method;
  if (request.url.length > 8192) fail(414, "URL muito longa.");
  const db = new CloudDatabase(env.DB),
    catalog = new CloudCatalog(db),
    projects = new CloudProjects(db);
  // Initialization only verifies provisioned schema; migrations never run during a request.
  if (path === "/api/health" && method === "GET") {
    await db.get("SELECT 1 FROM hosted_accounts LIMIT 1");
    return json({
      ok: true,
      service: "JLS Registrer",
      version: REGISTRY_VERSION,
      status: "ok",
      registry: "online",
      capabilities: CAPABILITIES,
      providers: [],
      runnerConfigured: false,
      hosting: "cloudflare-workers",
      storage: "d1",
      authentication: {
        mode: "managed",
        provider: "chatgpt",
        signInURL: signin("/"),
        signOutURL: "/signout-with-chatgpt?return_to=%2F",
      },
    });
  }
  if (path === "/api/commands" && method === "GET")
    return json({
      commands: COMMANDS,
      version: REGISTRY_VERSION,
      capabilities: CAPABILITIES,
    });
  if (path === "/api/openapi.json" && method === "GET")
    return json({
      ...openapi,
      "x-hosted-authentication":
        "Sites managed browser identity; Registry bearer token for CLI",
    });
  if (path === "/api/registry/cli/release" && method === "GET")
    return json({
      version: REGISTRY_VERSION,
      channel: "hosted",
      downloadURL: null,
      updateAvailable: null,
      reason: "Instalação automática ainda não configurada.",
    });

  const auth = await authenticate(request, db),
    user = auth?.user;
  protectWrite(request, auth, url.origin);
  if (auth?.bearer && path.startsWith("/api/")) {
    const write = !["GET", "HEAD", "OPTIONS"].includes(method);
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
        "Chave sem permissão " + scope + ".",
        "REG_PERMISSION_SCOPE_REQUIRED",
      );
  }
  const rate = (action, maximum) =>
    db.rate(
      request.headers.get("cf-connecting-ip") || "unknown",
      action,
      maximum,
    );
  const perform = (route, data, work) =>
    db.perform(
      requireUser(auth),
      request.headers.get("idempotency-key"),
      route,
      data,
      work,
    );
  const event = (message, options) =>
    db.event(requireUser(auth), message, options);

  if (path === "/api/session" && method === "GET")
    return json({
      user: publicUser(user),
      csrf: auth?.csrf || null,
      registrationRequired:
        !auth &&
        !request.headers.has("authorization") &&
        !!platformIdentity(request),
    });
  if (path === "/api/me" && method === "GET")
    return json({
      user: publicUser(requireUser(auth)),
      capabilities: CAPABILITIES,
      session: auth.session,
    });

  if (path === "/api/auth/registration") {
    const identity = platformIdentity(request);
    if (!identity || request.headers.has("authorization"))
      fail(
        401,
        "Entre pelo navegador antes de criar seu perfil.",
        "REG_AUTH_REQUIRED",
      );
    if (user)
      fail(
        409,
        "Esta identidade já possui um perfil.",
        "REG_AUTH_PROFILE_EXISTS",
      );
    if (method === "GET") {
      const csrf = random();
      return json(
        {
          name: identity.name,
          email: identity.email,
          provider: "chatgpt",
          csrf,
        },
        200,
        { "Set-Cookie": csrfCookie(csrf) },
      );
    }
    if (method === "POST") {
      await rate("register", 8);
      const data = await readBody(request),
        csrf = request.headers.get("x-csrf-token"),
        name = typeof data.name === "string" ? data.name.trim() : "";
      if (!csrf || csrf !== cookieValue(request, cookieName))
        fail(403, "Confirmação de cadastro inválida.", "REG_PERMISSION_DENIED");
      if (name.length < 2 || name.length > 80)
        fail(400, "Informe um nome de 2 a 80 caracteres.");
      const profile = {
          id: random(16),
          name,
          email: identity.email,
          created: now(),
        },
        browserCsrf = random();
      try {
        await db.batch([
          [
            "INSERT INTO users(id,name,email,created) VALUES(?,?,?,?)",
            [profile.id, name, profile.email, profile.created],
          ],
          [
            "INSERT INTO hosted_accounts VALUES(?,?,?)",
            [identity.subject, profile.id, browserCsrf],
          ],
          [
            "INSERT INTO user_settings(user_id,updated_at) VALUES(?,?)",
            [profile.id, profile.created],
          ],
          db.event(profile, "Perfil criado com identidade confirmada.", {
            kind: "account.created",
          }),
        ]);
      } catch (error) {
        if (/unique|constraint/i.test(error.message))
          fail(
            409,
            "Já existe um perfil para esta identidade ou e-mail. Não houve vinculação automática.",
            "REG_AUTH_PROFILE_EXISTS",
          );
        throw error;
      }
      return json({ user: profile, csrf: browserCsrf }, 201, {
        "Set-Cookie": csrfCookie("", 0),
      });
    }
  }
  if (["/api/auth/login", "/api/auth/register"].includes(path))
    fail(
      503,
      "Nesta hospedagem, entre com a identidade gerenciada do site.",
      "REG_AUTH_MANAGED_LOGIN_REQUIRED",
    );
  if (path === "/api/auth/logout" && method === "POST")
    return json({ ok: true, redirect: "/signout-with-chatgpt?return_to=%2F" });
  if (/^\/api\/auth\/(google|github|facebook)(\/callback)?$/.test(path))
    fail(
      503,
      "Provedor social não configurado nesta hospedagem. Use Entrar com ChatGPT.",
      "REG_AUTH_PROVIDER_UNAVAILABLE",
    );

  if (path === "/api/libraries" && method === "GET")
    return json(await catalog.list(url.searchParams));
  if (path === "/api/libraries" && method === "POST") {
    requireUser(auth);
    await rate("publish", 40);
    const data = await readBody(request);
    return json(
      await perform("lib.publish", data, () =>
        projects.publishLibrary(user, data),
      ),
      201,
    );
  }
  if (path === "/api/apis" && method === "POST") {
    requireUser(auth);
    await rate("api-publish", 40);
    const data = await readBody(request);
    return json(
      await perform("api.publish", data, () => projects.publishApi(user, data)),
      201,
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
      ["PATCH", "DELETE"].includes(method))
  ) {
    requireUser(auth);
    const type = projectRoute[1] === "apis" ? "api" : "lib",
      ref = projectRoute[2],
      action = projectRoute[3] || "status";
    if (method === "GET" && ["status", "setting"].includes(action))
      return json({
        project: projects.view(await projects.find(user, ref, type)),
      });
    if (method === "GET" && action === "check")
      return json(await projects.check(user, ref, type));
    if (method === "GET" && action === "port" && type === "api") {
      const row = await projects.find(user, ref, type);
      return json({
        projectId: row.id,
        internalPort: null,
        publicProtocol: null,
        publicURL: null,
        reason: "REG_RUNTIME_NOT_CONFIGURED",
      });
    }
    if (method === "GET" && action === "deployments" && type === "api") {
      const row = await projects.find(user, ref, type),
        page = pagination(url.searchParams);
      return json({
        deployments: await db.all(
          "SELECT id,entry,status,created,sha256 FROM deployments WHERE project_id=? AND owner=? ORDER BY created DESC,rowid DESC LIMIT ? OFFSET ?",
          row.id,
          user.id,
          page.limit,
          page.offset,
        ),
        pagination: pageInfo(
          (
            await db.get(
              "SELECT count(*) AS n FROM deployments WHERE project_id=? AND owner=?",
              row.id,
              user.id,
            )
          ).n,
          page,
        ),
      });
    }
    if (method === "GET" && action === "logs") {
      const row = await projects.find(user, ref, type);
      if (type === "api")
        fail(
          503,
          "Logs de runtime indisponíveis: runner não configurado.",
          "REG_RUNTIME_NOT_CONFIGURED",
        );
      const page = pagination(url.searchParams);
      return json({
        events: await db.all(
          "SELECT id,message,created,kind FROM events WHERE owner=? AND target=? ORDER BY rowid DESC LIMIT ? OFFSET ?",
          user.id,
          row.id,
          page.limit,
          page.offset,
        ),
      });
    }
    if (["share", "decrypt"].includes(action)) {
      await projects.find(user, ref, type);
      fail(
        503,
        action === "share"
          ? "Compartilhamento e ACL não implementados."
          : "Criptografia de artefatos não configurada.",
        action === "share"
          ? "REG_PERMISSION_SHARING_UNAVAILABLE"
          : "REG_CRYPTO_UNAVAILABLE",
      );
    }
    if (method === "PATCH" && !projectRoute[3]) {
      const data = await readBody(request);
      return json({
        project: await perform("project.update:" + ref, data, () =>
          projects.update(user, ref, type, data),
        ),
      });
    }
    if ((method === "POST" && projectRoute[3]) || method === "DELETE") {
      const data = method === "DELETE" ? {} : await readBody(request),
        operation = method === "DELETE" ? "delete" : action;
      return json({
        project: await perform(type + ":" + ref + ":" + operation, data, () =>
          projects.action(user, ref, type, operation, data),
        ),
      });
    }
  }
  const detail = /^\/api\/libraries\/([a-z][a-z0-9_-]{1,63})$/.exec(path);
  if (detail && method === "GET")
    return json({
      library: await catalog.get(detail[1], url.searchParams.get("version")),
    });
  const download =
    /^\/api\/libraries\/([a-z][a-z0-9_-]{1,63})\/versions(?:\/([^/]+)\/source)?$/.exec(
      path,
    );
  if (download && method === "GET") {
    if (!download[2])
      return json(await catalog.versions(download[1], url.searchParams));
    const version = await catalog.get(
      download[1],
      decodeURIComponent(download[2]),
    );
    if (!version.code)
      fail(
        404,
        "Código de biblioteca nativa vem com o runtime, não com este Registry.",
      );
    return new Response(version.code, {
      headers: {
        "Content-Type": "text/plain; charset=utf-8",
        "Content-Disposition": `attachment; filename="${download[1]}-${version.version}.jls"`,
        "X-Content-SHA256": version.sha256,
      },
    });
  }
  if (path === "/api/projects" && method === "GET")
    return json(await projects.list(requireUser(auth), url.searchParams));
  if (path === "/api/settings" && method === "GET")
    return json(await projects.settings(requireUser(auth)));
  if (path === "/api/settings" && method === "PATCH") {
    requireUser(auth);
    const data = await readBody(request);
    return json(
      await perform("settings.update", data, () =>
        projects.updateSettings(user, data),
      ),
    );
  }
  if (path === "/api/profile" && method === "PATCH") {
    requireUser(auth);
    const data = await readBody(request),
      name = typeof data.name === "string" ? data.name.trim() : "";
    if (name.length < 2 || name.length > 80)
      fail(400, "Nome deve ter de 2 a 80 caracteres.");
    await db.batch([
      ["UPDATE users SET name=? WHERE id=?", [name, user.id]],
      event("Perfil atualizado."),
    ]);
    return json({ user: publicUser({ ...user, name }) });
  }
  if (path === "/api/account" && method === "GET") {
    requireUser(auth);
    const [libraries, rows, settings, events, tokens, counts] =
      await Promise.all([
        catalog.community(user.id),
        db.all(
          "SELECT p.*,d.entry,d.sha256 FROM projects p LEFT JOIN deployments d ON d.id=p.active_deployment_id WHERE p.owner_id=? AND p.type='api' AND p.deleted_at IS NULL ORDER BY p.created_at DESC,p.id LIMIT 100",
          user.id,
        ),
        projects.settings(user),
        db.all(
          "SELECT id,message,created FROM events WHERE owner=? ORDER BY rowid DESC LIMIT 100",
          user.id,
        ),
        db.all(
          "SELECT id,label,device_name,platform,provider,created,last_used,expires FROM tokens WHERE user_id=? AND expires>? AND revoked_at IS NULL ORDER BY created DESC LIMIT 20",
          user.id,
          Date.now(),
        ),
        db.get(
          `SELECT (SELECT count(*) FROM packages p JOIN projects pr ON pr.id=p.project_id WHERE p.owner=? AND pr.deleted_at IS NULL) AS libraries,
        (SELECT count(*) FROM projects WHERE owner_id=? AND type='api' AND deleted_at IS NULL) AS deployments,
        (SELECT count(*) FROM tokens WHERE user_id=? AND expires>? AND revoked_at IS NULL) AS tokens,
        (SELECT count(*) FROM events WHERE owner=?) AS events`,
          user.id,
          user.id,
          user.id,
          Date.now(),
          user.id,
        ),
      ]);
    return json({
      user: publicUser(user),
      libraries,
      deployments: rows.map((row) => ({
        ...projects.view(row),
        entry: row.entry,
        sha256: row.sha256,
        created: row.created_at,
      })),
      settings,
      events,
      tokens,
      stats: counts,
    });
  }
  if (path === "/api/account/libraries" && method === "GET") {
    requireUser(auth);
    const page = pagination(url.searchParams);
    return json({
      libraries: await catalog.community(user.id, page),
      pagination: pageInfo(await catalog.count(user.id), page),
    });
  }
  if (path === "/api/events" && method === "GET") {
    requireUser(auth);
    const page = pagination(url.searchParams);
    return json({
      events: await db.all(
        "SELECT id,message,created FROM events WHERE owner=? ORDER BY rowid DESC LIMIT ? OFFSET ?",
        user.id,
        page.limit,
        page.offset,
      ),
      pagination: pageInfo(
        (
          await db.get(
            "SELECT count(*) AS n FROM events WHERE owner=?",
            user.id,
          )
        ).n,
        page,
      ),
    });
  }
  if (path === "/api/events/stream" && method === "GET") {
    requireUser(auth);
    return eventStream(request, db, auth);
  }
  if (path === "/api/security/sessions" && method === "GET") {
    requireUser(auth);
    return json({
      sessions: (
        await db.all(
          "SELECT id,label,device_name,platform,provider,created,last_used,expires,scopes FROM tokens WHERE user_id=? AND expires>? AND revoked_at IS NULL ORDER BY created DESC LIMIT 20",
          user.id,
          Date.now(),
        )
      ).map((s) => ({ ...s, scopes: JSON.parse(s.scopes) })),
    });
  }
  if (path === "/api/tokens" && method === "POST") {
    requireBrowser(auth);
    await rate("token", 20);
    const data = await readBody(request);
    if (
      typeof data.label !== "string" ||
      !data.label.trim() ||
      data.label.length > 80
    )
      fail(400, "Informe nome de conexão de 1 a 80 caracteres.");
    const plan = tokenPlan(user, data.label.trim()),
      guard = db.guard(...tokenQuota(user));
    await db.batch([
      guard[0],
      plan.statement,
      event("Chave de terminal criada.", { kind: "security.changed" }),
      guard[1],
    ]);
    return json(plan.token, 201);
  }
  const token = /^\/api\/tokens\/([\w-]+)$/.exec(path);
  if (
    (token && method === "DELETE") ||
    (path === "/api/connection" && method === "DELETE")
  ) {
    requireUser(auth);
    const id = token ? token[1] : auth.tokenId;
    if ((!token && !auth.bearer) || (auth.bearer && id !== auth.tokenId))
      fail(
        403,
        "Use o navegador para revogar outros dispositivos.",
        "REG_PERMISSION_DENIED",
      );
    await db.batch([
      [
        "UPDATE tokens SET revoked_at=? WHERE id=? AND user_id=?",
        [now(), id, user.id],
      ],
      event("Conexão revogada.", { kind: "security.changed" }),
    ]);
    return json({ ok: true });
  }
  if (path === "/api/cli/sessions" && method === "POST") {
    await rate("device", 12);
    const data = await readBody(request);
    if (data.provider)
      fail(
        503,
        "Provedor social não configurado. Use jlsr login e entre pelo site.",
        "REG_AUTH_PROVIDER_UNAVAILABLE",
      );
    const secret = random(),
      code = random(6).toUpperCase();
    await db.batch([
      ["DELETE FROM devices WHERE expires<?", [Date.now()]],
      [
        "INSERT INTO devices(hash,code,expires,device_name,platform) VALUES(?,?,?,?,?)",
        [
          hash(secret),
          code,
          Date.now() + 600000,
          typeof data.deviceName === "string"
            ? data.deviceName.slice(0, 80)
            : "Terminal",
          typeof data.platform === "string"
            ? data.platform.slice(0, 30)
            : "unknown",
        ],
      ],
    ]);
    return json(
      {
        secret,
        code,
        verificationUrl: `${url.origin}/connect?code=${code}`,
        expiresIn: 600,
      },
      201,
    );
  }
  if (path === "/api/cli/approve" && method === "POST") {
    requireBrowser(auth);
    await rate("approve", 15);
    const data = await readBody(request),
      code = String(data.code || "")
        .trim()
        .toUpperCase();
    const device = await db.get(
      "SELECT hash FROM devices WHERE code=? AND expires>? AND owner IS NULL",
      code,
      Date.now(),
    );
    if (!device) fail(404, "Código inválido, utilizado ou expirado.");
    const guard = db.guard(
      "EXISTS(SELECT 1 FROM devices WHERE hash=? AND expires>? AND owner IS NULL)",
      [device.hash, Date.now()],
    );
    await db.batch([
      guard[0],
      ["UPDATE devices SET owner=? WHERE hash=?", [user.id, device.hash]],
      event("Terminal autorizado no navegador.", { kind: "security.changed" }),
      guard[1],
    ]);
    return json({ ok: true });
  }
  if (path === "/api/cli/poll" && method === "POST") {
    await rate("poll", 300);
    const data = await readBody(request),
      device = await db.get(
        "SELECT * FROM devices WHERE hash=?",
        hash(String(data.secret || "")),
      );
    if (!device || device.expires <= Date.now() || device.delivered)
      fail(410, "Conexão expirada ou já entregue.");
    if (!device.owner) return json({ status: "pending" });
    const owner = await db.get("SELECT * FROM users WHERE id=?", device.owner),
      plan = tokenPlan(owner, "CLI conectado pelo navegador", device),
      guard = db.guard(
        "EXISTS(SELECT 1 FROM devices WHERE hash=? AND expires>? AND delivered=0 AND owner=?) AND " +
          tokenQuota(owner)[0],
        [device.hash, Date.now(), owner.id, ...tokenQuota(owner)[1]],
      );
    await db.batch([
      guard[0],
      plan.statement,
      ["UPDATE devices SET delivered=1 WHERE hash=?", [device.hash]],
      db.event(owner, "Chave entregue ao terminal autorizado.", {
        kind: "security.changed",
      }),
      guard[1],
    ]);
    return json({
      status: "approved",
      token: plan.token.token,
      user: publicUser(owner),
      expires: plan.token.expires,
    });
  }
  if (path === "/api/deployments" && method === "POST") {
    requireUser(auth);
    await rate("api-publish", 40);
    const data = await readBody(request);
    const result = await perform("api.publish", data, () =>
      projects.publishApi(user, data),
    );
    return json(
      {
        id: result.deployment.id,
        status: "draft",
        project: result.project,
        message: "Código armazenado; runtime isolado não configurado.",
      },
      201,
    );
  }
  const deployment = /^\/api\/deployments\/([\w-]+)(\/start)?$/.exec(path);
  if (deployment) {
    requireUser(auth);
    const row = await db.get(
      "SELECT project_id FROM deployments WHERE id=? AND owner=?",
      deployment[1],
      user.id,
    );
    if (!row) fail(404, "Projeto não encontrado.");
    if (method === "POST" && deployment[2])
      fail(
        503,
        "Runner isolado não configurado.",
        "REG_RUNTIME_NOT_CONFIGURED",
      );
    if (method === "DELETE" && !deployment[2]) {
      await perform("api.delete:" + row.project_id, {}, () =>
        projects.action(user, row.project_id, "api", "delete", {}),
      );
      return json({ ok: true });
    }
  }
  fail(404, "Endpoint não encontrado.", "REG_PROJECT_NOT_FOUND");
}
