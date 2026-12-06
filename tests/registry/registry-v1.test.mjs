import test from "node:test";
import assert from "node:assert/strict";
import { once } from "node:events";
import { readFile, mkdtemp, rm } from "node:fs/promises";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import { spawn } from "node:child_process";
import { randomUUID } from "node:crypto";
import { DatabaseSync } from "node:sqlite";
import { createApplication } from "../../jls-registrer/server/app.mjs";
import { openDatabase } from "../../jls-registrer/server/database.mjs";
import { RegistryClient, RegistryError } from "../../jls-registrer/shared/registry-client.mjs";
import { parseArguments, serverUrl } from "../../jls-registrer/cli/arguments.mjs";
import { hash } from "../../jls-registrer/server/auth.mjs";

test("Contrato V1: terminal e navegador compartilham projetos, revisões e eventos reais", async (t) => {
  const origin = "http://127.0.0.1:5178";
  const app = createApplication({ databasePath: ":memory:", origin, env: {} });
  app.server.listen(0, "127.0.0.1");
  await once(app.server, "listening");
  const baseUrl = "http://127.0.0.1:" + app.server.address().port;
  const anonymous = new RegistryClient({ baseUrl });
  async function register(name) {
    const response = await fetch(baseUrl + "/api/v1/auth/register", {
      method: "POST",
      headers: { "Content-Type": "application/json", Origin: origin },
      body: JSON.stringify({
        name,
        email: name + "@example.test",
        password: "Registry-test-only-48!",
      }),
    });
    assert.equal(response.status, 201);
    const session = await response.json();
    const cookie = response.headers.get("set-cookie").split(";")[0];
    const web = new RegistryClient({
      baseUrl,
      csrf: session.csrf,
      fetcher: (url, options) =>
        fetch(url, {
          ...options,
          headers: { ...options.headers, Cookie: cookie, Origin: origin },
        }),
    });
    const key = await web.request("/tokens", {
      method: "POST",
      data: { label: name + " device" },
    });
    return {
      web,
      session,
      key,
      cookie,
      cli: new RegistryClient({ baseUrl, token: key.token }),
    };
  }
  try {
    const alice = await register("ContractAlice"),
      bob = await register("ContractBob");
    const code = await readFile(
      new URL("../../jls-registrer/examples/api.jls", import.meta.url),
      "utf8",
    );
    let project;
    await t.test("API versionada, requestId e OpenAPI acessíveis", async () => {
      const health = await anonymous.request("/health");
      assert.equal(health.version, "0.2.0");
      assert.equal(health.capabilities.runtime, false);
      const spec = await anonymous.request("/openapi.json");
      assert.equal(spec.openapi, "3.1.0");
      assert.ok(spec.paths["/api/v1/projects"]);
      await assert.rejects(
        anonymous.me(),
        (e) =>
          e instanceof RegistryError &&
          e.code === "REG_AUTH_REQUIRED" &&
          !!e.requestId,
      );
    });
    await t.test(
      "CLI envia arquivo real e conta web recebe um projeto único com histórico",
      async () => {
        project = (
          await alice.cli.sendApi(
            { name: "sync_api", entry: "api.jls", code },
            randomUUID(),
          )
        ).project;
        const account = await alice.web.request("/account");
        assert.equal(account.deployments[0].id, project.id);
        assert.equal(account.deployments[0].status, project.status);
        assert.equal(account.deployments[0].runtimeState, "NOT_CONFIGURED");
        assert.equal(account.stats.deployments, 1);
        await alice.cli.sendApi(
          {
            name: "sync_api",
            entry: "api.jls",
            code: code + "\n// segunda versão",
          },
          randomUUID(),
        );
        assert.equal(
          (await alice.web.request("/account")).deployments.length,
          1,
        );
        assert.equal(
          (await alice.cli.request("/apis/sync_api/deployments")).deployments
            .length,
          2,
        );
      },
    );
    await t.test(
      "repetir chave devolve o mesmo resultado sem duplicar; conteúdo diferente conflita",
      async () => {
        const key = randomUUID(),
          data = { name: "safe-retry", entry: "api.jls", code };
        const first = await alice.cli.sendApi(data, key);
        const second = await alice.cli.sendApi(
          { code, entry: "api.jls", name: "safe-retry" },
          key,
        );
        assert.deepEqual(second, first);
        assert.equal(
          (await alice.cli.request("/apis/safe-retry/deployments")).deployments
            .length,
          1,
        );
        await assert.rejects(
          alice.cli.sendApi({ ...data, code: "mostrar(123)" }, key),
          (e) => e.code === "REG_OPERATION_REPLAY_CONFLICT",
        );
      },
    );
    await t.test(
      "alteração pelo terminal emite evento SSE somente para a conta correta",
      async () => {
        const abort = new AbortController();
        const response = await fetch(baseUrl + "/api/v1/events/stream", {
          headers: { Cookie: alice.cookie },
          signal: AbortSignal.any([abort.signal, AbortSignal.timeout(10000)]),
        });
        assert.equal(response.status, 200);
        const reader = response.body.getReader();
        let received = "";
        const until = async (text) => {
          while (!received.includes(text)) {
            const part = await reader.read();
            assert.equal(part.done, false, "stream fechou antes do evento");
            received += new TextDecoder().decode(part.value);
          }
          return received;
        };
        try {
          await until("event: ready");
          await bob.cli.sendApi(
            { name: "bob-only", code: 'mostrar("PRIVATE_BOB")' },
            randomUUID(),
          );
          await alice.cli.projectAction(
            "sync_api",
            "api",
            "disable",
            {},
            randomUUID(),
          );
          await until("api.status.changed");
          assert.ok(!received.includes("PRIVATE_BOB"));
          assert.ok(!received.includes("bob-only"));
          assert.ok(!received.includes("mostrar("));
          assert.equal(
            (await alice.web.request("/account")).deployments.find(
              (p) => p.id === project.id,
            ).status,
            "DISABLED",
          );
        } finally {
          abort.abort();
          await reader.cancel().catch(() => {});
        }
      },
    );
    await t.test(
      "start indisponível não inventa RUNNING nem altera a revisão",
      async () => {
        const before = await alice.cli.project("sync_api", "api");
        await assert.rejects(
          alice.cli.projectAction("sync_api", "api", "start", {}, randomUUID()),
          (e) => e.status === 503 && e.code === "REG_RUNTIME_NOT_CONFIGURED",
        );
        assert.deepEqual(
          await alice.web.request("/apis/sync_api/status"),
          before,
        );
        assert.equal(
          (await alice.cli.projectCheck("sync_api", "api")).integrity,
          "valid",
        );
      },
    );
    await t.test(
      "configurações alteradas por ambos os clientes usam revisão e rejeitam escrita atrasada",
      async () => {
        const previous = await alice.web.settings();
        const next = await alice.cli.updateSettings(
          { ...previous, language: "en-US" },
          randomUUID(),
        );
        assert.deepEqual(await alice.web.settings(), next);
        assert.equal(
          (await alice.web.request("/account")).settings.language,
          "en-US",
        );
        await assert.rejects(
          alice.web.updateSettings(
            { ...previous, language: "pt-BR" },
            randomUUID(),
          ),
          (e) => e.code === "REG_SETTINGS_REVISION_CONFLICT",
        );
        await assert.rejects(
          alice.cli.updateSettings(
            { ...next, encryptionDefault: true },
            randomUUID(),
          ),
          (e) => e.code === "REG_CRYPTO_UNAVAILABLE",
        );
        assert.deepEqual(await alice.cli.settings(), next);
      },
    );
    await t.test(
      "IDOR, hash incorreto, nomes reservados e travessia são recusados sem gravação",
      async () => {
        await assert.rejects(
          bob.cli.project(project.id, "api"),
          (e) => e.status === 404,
        );
        for (const data of [
          { name: "admin", code },
          { name: "hash-fail", code, sha256: "0".repeat(64) },
          { name: "path-fail", code, entry: "../outside.jls" },
        ])
          await assert.rejects(alice.cli.sendApi(data, randomUUID()), (e) =>
            [400, 409, 422].includes(e.status),
          );
        assert.equal((await alice.cli.projects()).pagination.total, 2);
      },
    );
    await t.test(
      "arquivamento mantém código, sai da lista web e pode ser restaurado",
      async () => {
        await alice.cli.projectAction(
          "sync_api",
          "api",
          "delete",
          {},
          randomUUID(),
        );
        assert.equal(
          (await alice.web.request("/account")).deployments.some(
            (p) => p.id === project.id,
          ),
          false,
        );
        assert.ok(
          app.db
            .prepare("SELECT count(*) AS n FROM deployments WHERE project_id=?")
            .get(project.id).n === 2,
        );
        await alice.cli.projectAction(
          "sync_api",
          "api",
          "restore",
          {},
          randomUUID(),
        );
        assert.equal(
          (await alice.web.request("/account")).deployments.find(
            (p) => p.id === project.id,
          ).status,
          "READY",
        );
        await assert.rejects(
          alice.cli.projectAction(
            "sync_api",
            "api",
            "restore",
            {},
            randomUUID(),
          ),
          (e) => e.code === "REG_PROJECT_INVALID_TRANSITION",
        );
      },
    );
    await t.test(
      "biblioteca pública imutável, catálogo paginado sem fonte e retirada coerente",
      async () => {
        const lib = await alice.cli.publishLibrary(
          {
            name: "sync_lib",
            version: "1.0.0",
            description: "Biblioteca real para sincronização.",
            code: 'func saudacao() { retorne "Olá" }',
          },
          randomUUID(),
        );
        assert.equal(lib.sha256, hash('func saudacao() { retorne "Olá" }'));
        const catalog = await anonymous.request("/libs?q=sync_lib&limit=1");
        assert.equal(catalog.pagination.total, 1);
        assert.equal(catalog.libraries[0].code, undefined);
        assert.equal(
          (await anonymous.request("/libs/sync_lib")).library.sha256,
          lib.sha256,
        );
        await alice.cli.projectAction(
          "sync_lib",
          "lib",
          "delete",
          {},
          randomUUID(),
        );
        assert.equal(
          (await anonymous.request("/libs?q=sync_lib")).pagination.total,
          0,
        );
        await assert.rejects(
          anonymous.request("/libs/sync_lib/versions"),
          (e) => e.status === 410,
        );
      },
    );
    await t.test(
      "escopos, expiração e revogação no site invalidam a CLI",
      async () => {
        app.db
          .prepare("UPDATE tokens SET scopes=? WHERE id=?")
          .run('["registry.read"]', bob.key.id);
        assert.ok((await bob.cli.projects()).projects);
        await assert.rejects(
          bob.cli.sendApi({ name: "no-scope", code }, randomUUID()),
          (e) => e.code === "REG_PERMISSION_SCOPE_REQUIRED",
        );
        app.db
          .prepare("UPDATE tokens SET expires=? WHERE id=?")
          .run(Date.now() - 1, bob.key.id);
        await assert.rejects(bob.cli.me(), (e) => e.status === 401);
        await alice.web.request("/tokens/" + alice.key.id, {
          method: "DELETE",
        });
        await assert.rejects(alice.cli.me(), (e) => e.status === 401);
        assert.equal(
          (await alice.web.request("/account")).tokens.some(
            (p) => p.id === alice.key.id,
          ),
          false,
        );
      },
    );
    await t.test(
      "CLI externa consulta o estado realmente persistido e responde sem argumentos",
      async () => {
        const fresh = await alice.web.request("/tokens", {
          method: "POST",
          data: { label: "External command" },
        });
        const run = (args) =>
          new Promise((resolveRun, reject) => {
            const child = spawn(
              process.execPath,
              ["cli/index.mjs", ...args, "--server", baseUrl],
              {
                cwd: resolve(import.meta.dirname, "../../jls-registrer"),
                env: {
                  ...process.env,
                  JLS_REG_TOKEN: fresh.token,
                  JLS_REG_CONFIG: join(tmpdir(), randomUUID() + ".json"),
                },
                windowsHide: true,
              },
            );
            let stdout = "",
              stderr = "";
            child.stdout.on("data", (x) => (stdout += x));
            child.stderr.on("data", (x) => (stderr += x));
            child.on("error", reject);
            child.on("close", (code) => resolveRun({ code, stdout, stderr }));
          });
        const who = await run([]);
        assert.equal(who.code, 0, who.stderr);
        assert.match(who.stdout, /ContractAlice/);
        const status = await run(["sync_api", "--api", "status"]);
        assert.equal(status.code, 0, status.stderr);
        assert.equal(JSON.parse(status.stdout).project.status, "READY");
        const list = await run(["ls", "--json"]);
        assert.equal(
          JSON.parse(list.stdout).projects.some((p) => p.id === project.id),
          true,
        );
      },
    );
  } finally {
    await app.close();
  }
});

test("Cliente: não repete POST inseguro; repete upload idempotente com a mesma chave", async () => {
  let calls = 0;
  const client = new RegistryClient({
    fetcher: async () => {
      calls++;
      throw new Error("conexão perdida");
    },
  });
  await assert.rejects(
    client.request("/auth/device", { method: "POST", data: {} }),
  );
  assert.equal(calls, 1);
  calls = 0;
  await assert.rejects(
    client.sendApi({ code: "mostrar(1)" }, "same-idempotency-key"),
  );
  assert.equal(calls, 2);
});

test("CLI: aliases, argumentos e HTTPS remoto obrigatórios", () => {
  assert.equal(parseArguments([]).command, "home");
  assert.equal(parseArguments(["ls", "--api"]).flags.api, true);
  assert.throws(() => parseArguments(["send", "app.jls", "--api", "--lib"]));
  assert.throws(() => serverUrl("http://example.com"));
  assert.equal(
    serverUrl("https://registry.example.test"),
    "https://registry.example.test",
  );
  assert.throws(() => serverUrl("https://user:secret@example.com"));
});

test("Migração recusa banco futuro sem apagar dados e preserva tabelas externas", async () => {
  const directory = await mkdtemp(join(tmpdir(), "jls-registry-migration-"));
  const file = join(directory, "legacy.db");
  let db;
  try {
    db = new DatabaseSync(file);
    db.exec(
      `CREATE TABLE sentinel(value TEXT);INSERT INTO sentinel VALUES('preservado');PRAGMA user_version=999;`,
    );
    db.close();
    db = null;
    assert.throws(() => openDatabase(file), /mais nova/);
    db = new DatabaseSync(file);
    assert.equal(
      db.prepare("SELECT value FROM sentinel").get().value,
      "preservado",
    );
    db.exec("PRAGMA user_version=0;");
    db.close();
    db = null;
    db = openDatabase(file);
    assert.equal(
      db.prepare("PRAGMA integrity_check").get().integrity_check,
      "ok",
    );
    assert.equal(db.prepare("PRAGMA user_version").get().user_version, 4);
    assert.equal(
      db.prepare("SELECT value FROM sentinel").get().value,
      "preservado",
    );
  } finally {
    db?.close();
    await rm(directory, { recursive: true, force: true });
  }
});

test("Cadastro social só cria perfil após confirmação explícita; CSRF e repetição recusados", async () => {
  const app = createApplication({
    databasePath: ":memory:",
    origin: "http://127.0.0.1:5178",
    env: {},
  });
  app.server.listen(0, "127.0.0.1");
  await once(app.server, "listening");
  const base = "http://127.0.0.1:" + app.server.address().port + "/api/v1";
  try {
    const secret = randomUUID(),
      csrf = randomUUID();
    app.db
      .prepare("INSERT INTO registrations VALUES(?,?,?,?,?,?,?,?)")
      .run(
        hash(secret),
        "github",
        "fixture-profile",
        "social@example.test",
        "Social tester",
        csrf,
        "/connect?code=ABCDEF12&provider=github",
        Date.now() + 600000,
      );
    const headers = {
      Cookie: "jls_registration=" + secret,
      Origin: "http://127.0.0.1:5178",
      "Content-Type": "application/json",
    };
    const get = await fetch(base + "/auth/registration", { headers });
    assert.equal(get.status, 200);
    assert.equal((await get.json()).email, "social@example.test");
    assert.equal(app.db.prepare("SELECT count(*) AS n FROM users").get().n, 0);
    const denied = await fetch(base + "/auth/registration", {
      method: "POST",
      headers,
      body: JSON.stringify({ name: "Social tester" }),
    });
    assert.equal(denied.status, 403);
    assert.equal(app.db.prepare("SELECT count(*) AS n FROM users").get().n, 0);
    const result = await fetch(base + "/auth/registration", {
      method: "POST",
      headers: { ...headers, "X-CSRF-Token": csrf },
      body: JSON.stringify({ name: "Social tester" }),
    });
    assert.equal(result.status, 201);
    assert.match(result.headers.get("set-cookie"), /jls_session=/);
    assert.equal(
      (await result.json()).returnTo,
      "/connect?code=ABCDEF12&provider=github",
    );
    assert.equal(app.db.prepare("SELECT count(*) AS n FROM users").get().n, 1);
    const repeat = await fetch(base + "/auth/registration", {
      method: "POST",
      headers: { ...headers, "X-CSRF-Token": csrf },
      body: '{"name":"Duplicate"}',
    });
    assert.equal(repeat.status, 410);
  } finally {
    await app.close();
  }
});

test("Migração real V1 conserva usuário, biblioteca, deployment, SHA e relação do projeto", async () => {
  const folder = await mkdtemp(join(tmpdir(), "jls-registry-v1-")),
    file = join(folder, "v1.db");
  let db;
  try {
    db = new DatabaseSync(file);
    db.exec(`
 CREATE TABLE users(id TEXT PRIMARY KEY,email TEXT UNIQUE,name TEXT,password TEXT,created TEXT);
 CREATE TABLE identities(provider TEXT,subject TEXT,user_id TEXT,PRIMARY KEY(provider,subject));
 CREATE TABLE sessions(hash TEXT PRIMARY KEY,user_id TEXT,csrf TEXT,expires INTEGER);
 CREATE TABLE tokens(id TEXT PRIMARY KEY,hash TEXT UNIQUE,user_id TEXT,label TEXT,created TEXT,last_used TEXT);
 CREATE TABLE packages(name TEXT PRIMARY KEY,owner TEXT,description TEXT,category TEXT,created TEXT);
 CREATE TABLE versions(name TEXT,version TEXT,code TEXT,sha256 TEXT,created TEXT,PRIMARY KEY(name,version));
 CREATE TABLE deployments(id TEXT PRIMARY KEY,owner TEXT,name TEXT,entry TEXT,code TEXT,status TEXT,created TEXT);
 CREATE TABLE events(id TEXT PRIMARY KEY,owner TEXT,message TEXT,created TEXT);
 CREATE TABLE devices(hash TEXT PRIMARY KEY,code TEXT UNIQUE,expires INTEGER,owner TEXT,delivered INTEGER DEFAULT 0);
 CREATE TABLE oauth(hash TEXT PRIMARY KEY,provider TEXT,verifier TEXT,binding TEXT,expires INTEGER);
 INSERT INTO users VALUES('legacy','legacy@example.test','Legacy',NULL,'2026-10-01');
 INSERT INTO packages VALUES('legacy-lib','legacy','Biblioteca existente','Comunidade','2026-10-01');
 PRAGMA user_version=1;`);
    const code = 'mostrar("Legado íntegro")';
    db.prepare("INSERT INTO versions VALUES(?,?,?,?,?)").run(
      "legacy-lib",
      "1.0.0",
      code,
      hash(code),
      "2026-10-01",
    );
    db.prepare("INSERT INTO deployments VALUES(?,?,?,?,?,?,?)").run(
      "legacy-api-id",
      "legacy",
      "legacy-api",
      "api.jls",
      code,
      "draft",
      "2026-10-01",
    );
    db.close();
    db = openDatabase(file);
    assert.equal(db.prepare("SELECT code FROM versions").get().code, code);
    const deployed = db.prepare("SELECT * FROM deployments").get();
    assert.equal(deployed.sha256, hash(code));
    assert.equal(deployed.project_id, "legacy-api-id");
    assert.equal(
      db
        .prepare("SELECT active_deployment_id FROM projects WHERE id=?")
        .get(deployed.project_id).active_deployment_id,
      deployed.id,
    );
    assert.equal(db.prepare("SELECT count(*) AS n FROM projects").get().n, 2);
    assert.deepEqual(db.prepare("PRAGMA foreign_key_check").all(), []);
    assert.equal(
      db.prepare("PRAGMA integrity_check").get().integrity_check,
      "ok",
    );
  } finally {
    db?.close();
    await rm(folder, { recursive: true, force: true });
  }
});
