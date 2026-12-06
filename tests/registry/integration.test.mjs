import test from "node:test";
import assert from "node:assert/strict";
import { mkdtemp, readFile, rm } from "node:fs/promises";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import { once } from "node:events";
import { spawn } from "node:child_process";
import { createHash } from "node:crypto";
import { createApplication } from "../../jls-registrer/server/app.mjs";
import { providers } from "../../jls-registrer/server/oauth.mjs";
import { readConnection, removeConnection } from "../../jls-registrer/cli/credentials.mjs";

const origin = "http://127.0.0.1:5178",
  password = "Only-test-password-3b9a!";
test("Registro real: HTTP, SQLite, autenticação, arquivos .jls e CLI", async (t) => {
  const directory = await mkdtemp(join(tmpdir(), "jls-registrer-test-")),
    db = join(directory, "registrer.db");
  const app = createApplication({ databasePath: db, origin, env: {} });
  app.server.listen(0, "127.0.0.1");
  await once(app.server, "listening");
  const server = `http://127.0.0.1:${app.server.address().port}`;
  async function api(
    path,
    { method = "GET", data, user, token, extra = {} } = {},
  ) {
    const response = await fetch(`${server}/api${path}`, {
      method,
      redirect: "manual",
      headers: {
        ...(data !== undefined ? { "Content-Type": "application/json" } : {}),
        ...(user ? { Cookie: user.cookie, "X-CSRF-Token": user.csrf } : {}),
        ...(token ? { Authorization: `Bearer ${token}` } : {}),
        Origin: origin,
        ...extra,
      },
      ...(data !== undefined ? { body: JSON.stringify(data) } : {}),
    });
    const content = await response.text();
    let body;
    try {
      body = JSON.parse(content);
    } catch {
      body = content;
    }
    return { response, status: response.status, body };
  }
  async function register(name) {
    const r = await api("/auth/register", {
      method: "POST",
      data: { name, email: `${name}@example.test`, password },
    });
    assert.equal(r.status, 201);
    return {
      ...r.body,
      cookie: r.response.headers.get("set-cookie").split(";")[0],
    };
  }
  let alice, bob, key;
  try {
    await t.test(
      "saúde honesta e catálogo nativo de 12 bibliotecas",
      async () => {
        const r = await api("/health");
        assert.equal(r.body.ok, true);
        assert.equal(r.body.runnerConfigured, false);
        assert.deepEqual(r.body.providers, []);
        assert.equal((await api("/libraries")).body.libraries.length, 12);
      },
    );
    await t.test(
      "cadastro persiste senha derivada, sem senha em texto",
      async () => {
        alice = await register("Alice");
        const record = app.db
          .prepare("SELECT * FROM users WHERE id=?")
          .get(alice.user.id);
        assert.notEqual(record.password, password);
        assert.match(record.password, /^[\w-]+:[a-f0-9]{128}$/);
        assert.match(
          alice.response?.headers?.get?.("set-cookie") || alice.cookie,
          /jls_session=/,
        );
      },
    );
    await t.test("cookie de sessão é HttpOnly e SameSite", async () => {
      const r = await api("/auth/login", {
        method: "POST",
        data: { email: "Alice@example.test", password },
      });
      assert.equal(r.status, 200);
      assert.match(
        r.response.headers.get("set-cookie"),
        /HttpOnly; SameSite=Lax/,
      );
      assert.equal(r.body.user.name, "Alice");
      assert.equal(r.response.headers.get("x-content-type-options"), "nosniff");
    });
    await t.test(
      "credenciais inválidas e cadastro duplicado são recusados",
      async () => {
        assert.equal(
          (
            await api("/auth/login", {
              method: "POST",
              data: { email: "Alice@example.test", password: "errada" },
            })
          ).status,
          401,
        );
        assert.equal(
          (
            await api("/auth/register", {
              method: "POST",
              data: { name: "Alice", email: "alice@example.test", password },
            })
          ).status,
          409,
        );
      },
    );
    await t.test(
      "ações privadas exigem login e protegem contra CSRF e origem externa",
      async () => {
        assert.equal((await api("/account")).status, 401);
        assert.equal(
          (
            await api("/tokens", {
              method: "POST",
              data: { label: "A" },
              user: alice,
              extra: { "X-CSRF-Token": "" },
            })
          ).status,
          403,
        );
        assert.equal(
          (
            await api("/tokens", {
              method: "POST",
              data: { label: "A" },
              user: alice,
              extra: { Origin: "https://evil.example" },
            })
          ).status,
          403,
        );
      },
    );
    await t.test(
      "publicação de arquivo .jls real armazena hash e código",
      async () => {
        const code = await readFile(
          new URL("../../jls-registrer/examples/saudacao.jls", import.meta.url),
          "utf8",
        );
        const r = await api("/libraries", {
          method: "POST",
          user: alice,
          data: {
            name: "saudacao-real",
            version: "1.0.0",
            description: "Uma saudação escrita em JLScript.",
            code,
          },
        });
        assert.equal(r.status, 201);
        assert.equal(
          r.body.sha256,
          createHash("sha256").update(code).digest("hex"),
        );
        const download = await api(
          "/libraries/saudacao-real/versions/1.0.0/source",
        );
        assert.equal(download.body, code);
        assert.match(
          download.response.headers.get("content-disposition"),
          /saudacao-real-1.0.0.jls/,
        );
      },
    );
    await t.test(
      "versões são imutáveis e nomes oficiais são reservados",
      async () => {
        const data = {
          name: "saudacao-real",
          version: "1.0.0",
          description: "Descrição para teste real.",
          code: 'mostrar("Olá")',
        };
        assert.equal(
          (await api("/libraries", { method: "POST", user: alice, data }))
            .status,
          409,
        );
        assert.equal(
          (
            await api("/libraries", {
              method: "POST",
              user: alice,
              data: { ...data, name: "api" },
            })
          ).status,
          409,
        );
        assert.equal(
          (
            await api("/libraries", {
              method: "POST",
              user: alice,
              data: { ...data, name: "../../escape" },
            })
          ).status,
          400,
        );
      },
    );
    await t.test(
      "SemVer aceita build metadata e recusa versões inválidas ou excessivas",
      async () => {
        const data = {
          name: "semver-real",
          description: "Uma versão real com metadados.",
          code: "mostrar(1)",
        };
        assert.equal(
          (
            await api("/libraries", {
              method: "POST",
              user: alice,
              data: { ...data, version: "1.0.0-beta.1+windows" },
            })
          ).status,
          201,
        );
        for (const version of [
          "01.0.0",
          "1.0.0-01",
          "1.0.0-" + "x".repeat(80),
        ]) {
          assert.equal(
            (
              await api("/libraries", {
                method: "POST",
                user: alice,
                data: { ...data, version },
              })
            ).status,
            400,
          );
        }
      },
    );
    await t.test(
      "outro usuário não pode publicar versão em pacote alheio",
      async () => {
        bob = await register("Bob");
        assert.equal(
          (
            await api("/libraries", {
              method: "POST",
              user: bob,
              data: {
                name: "saudacao-real",
                version: "1.0.1",
                description: "Tentativa de outro usuário.",
                code: "mostrar(1)",
              },
            })
          ).status,
          403,
        );
      },
    );
    await t.test(
      "API salva rascunho real, mas não promete execução sem servidor",
      async () => {
        const code = await readFile(
          new URL("../../jls-registrer/examples/api.jls", import.meta.url),
          "utf8",
        );
        const result = await api("/deployments", {
          method: "POST",
          user: alice,
          data: { name: "minha-api", entry: "api.jls", code },
        });
        assert.equal(result.status, 201);
        assert.equal(result.body.status, "draft");
        assert.equal(
          (
            await api(`/deployments/${result.body.id}/start`, {
              method: "POST",
              user: alice,
            })
          ).status,
          503,
        );
        assert.equal(
          (
            await api(`/deployments/${result.body.id}`, {
              method: "DELETE",
              user: bob,
            })
          ).status,
          404,
        );
        assert.equal(
          (
            await api(`/deployments/${result.body.id}`, {
              method: "DELETE",
              user: alice,
            })
          ).status,
          200,
        );
      },
    );
    await t.test(
      "chave funciona, não aparece no inventário e é revogável",
      async () => {
        const r = await api("/tokens", {
          method: "POST",
          user: alice,
          data: { label: "Teste real" },
        });
        key = r.body;
        assert.equal((await api("/account", { token: key.token })).status, 200);
        const inventory = await api("/account", { user: alice });
        assert.ok(!JSON.stringify(inventory.body).includes(key.token));
        assert.notEqual(
          app.db.prepare("SELECT hash FROM tokens WHERE id=?").get(key.id).hash,
          key.token,
        );
      },
    );
    await t.test(
      "conexão de dispositivo exige autorização e entrega token uma vez",
      async () => {
        const r = await api("/cli/sessions", { method: "POST", data: {} });
        const device = r.body;
        assert.equal(
          (
            await api("/cli/poll", {
              method: "POST",
              data: { secret: device.secret },
            })
          ).body.status,
          "pending",
        );
        assert.equal(
          (
            await api("/cli/approve", {
              method: "POST",
              data: { code: device.code },
            })
          ).status,
          401,
        );
        assert.equal(
          (
            await api("/cli/approve", {
              method: "POST",
              user: alice,
              data: { code: device.code },
            })
          ).status,
          200,
        );
        assert.equal(
          (
            await api("/cli/poll", {
              method: "POST",
              data: { secret: device.secret },
            })
          ).body.status,
          "approved",
        );
        assert.equal(
          (
            await api("/cli/poll", {
              method: "POST",
              data: { secret: device.secret },
            })
          ).status,
          410,
        );
      },
    );
    await t.test(
      "CLI externa publica, baixa o mesmo arquivo e recusa sobrescrita",
      async () => {
        const config = join(directory, "cli.json");
        const execute = (args, env = {}) =>
          new Promise((done, reject) => {
            const child = spawn(
              process.execPath,
              ["cli/index.mjs", ...args, "--server", server],
              {
                cwd: resolve(import.meta.dirname, "../../jls-registrer"),
                env: {
                  ...process.env,
                  JLS_REG_CONFIG: config,
                  JLS_REG_TOKEN: key.token,
                  ...env,
                },
                windowsHide: true,
              },
            );
            let stdout = "",
              stderr = "";
            child.stdout.on("data", (x) => (stdout += x));
            child.stderr.on("data", (x) => (stderr += x));
            child.on("error", reject);
            child.on("close", (code) => done({ code, stdout, stderr }));
          });
        const pub = await execute([
          "publish",
          "examples/saudacao.jls",
          "--name",
          "cli-real",
          "--version",
          "1.0.0",
          "--description",
          "Publicação por processo CLI real.",
        ]);
        assert.equal(pub.code, 0, pub.stderr);
        assert.match(pub.stdout, /Publicado: cli-real@1.0.0/);
        const target = join(directory, "download.jls");
        assert.equal(
          (
            await execute([
              "download",
              "cli-real",
              "--version",
              "1.0.0",
              "--out",
              target,
            ])
          ).code,
          0,
        );
        assert.equal(
          await readFile(target, "utf8"),
          await readFile(
            new URL("../../jls-registrer/examples/saudacao.jls", import.meta.url),
            "utf8",
          ),
        );
        assert.equal(
          (
            await execute([
              "download",
              "cli-real",
              "--version",
              "1.0.0",
              "--out",
              target,
            ])
          ).code,
          1,
        );
      },
    );
    await t.test(
      "CLI login real aguarda aprovação e logout revoga a chave",
      async () => {
        const config = join(directory, "device.json"),
          child = spawn(
            process.execPath,
            ["cli/index.mjs", "login", "--server", server],
            {
              cwd: resolve(import.meta.dirname, "../../jls-registrer"),
              env: {
                ...process.env,
                JLS_REG_CONFIG: config,
                JLS_REG_TOKEN: "",
              },
              windowsHide: true,
            },
          );
        let stdout = "",
          stderr = "",
          approved = false;
        child.stdout.on("data", async (chunk) => {
          stdout += chunk;
          const code = /Código: (\S+)/.exec(stdout)?.[1];
          if (code && !approved) {
            approved = true;
            await api("/cli/approve", {
              method: "POST",
              user: alice,
              data: { code },
            });
          }
        });
        child.stderr.on("data", (chunk) => (stderr += chunk));
        const [exit] = await once(child, "close");
        assert.equal(exit, 0, stderr+stdout);
        assert.match(stdout, /Conectado como Alice/);
        const stored = await readConnection(config);
        const disk = JSON.parse(await readFile(config, "utf8"));
        if (process.platform === "win32") {
          assert.equal(disk.storage, "windows-credential-manager");
          assert.equal(disk.token, undefined);
        }
        assert.equal(
          (await api("/account", { token: stored.token })).status,
          200,
        );
        const logout = spawn(process.execPath, ["cli/index.mjs", "logout"], {
          cwd: resolve(import.meta.dirname, "../../jls-registrer"),
          env: { ...process.env, JLS_REG_CONFIG: config, JLS_REG_TOKEN: "" },
          windowsHide: true,
          stdio: "ignore",
        });
        assert.equal((await once(logout, "close"))[0], 0);
        assert.equal(
          (await api("/account", { token: stored.token })).status,
          401,
        );
      },
    );
    await t.test(
      "logout invalida a sessão e a revogação invalida a chave",
      async () => {
        assert.equal(
          (await api(`/tokens/${key.id}`, { method: "DELETE", user: alice }))
            .status,
          200,
        );
        assert.equal((await api("/account", { token: key.token })).status, 401);
        await api("/auth/logout", { method: "POST", user: alice });
        assert.equal((await api("/account", { user: alice })).status, 401);
      },
    );
    await t.test(
      "OAuth não configurado e callback sem estado não simulam login",
      async () => {
        assert.equal((await api("/auth/google")).status, 503);
        const r = await api("/auth/google/callback?state=bad&code=bad");
        assert.equal(r.status, 302);
        assert.match(r.response.headers.get("location"), /auth_error=/);
      },
    );
    await t.test(
      "JSON inválido, tipo e limite são tratados com erro útil",
      async () => {
        assert.equal(
          (await api("/auth/login", { method: "POST", data: [] })).status,
          400,
        );
        assert.equal(
          (
            await api("/auth/login", {
              method: "POST",
              data: {},
              extra: { "Content-Type": "text/plain" },
            })
          ).status,
          415,
        );
        assert.equal(
          (
            await api("/auth/login", {
              method: "POST",
              data: { password: "x".repeat(720000) },
            })
          ).status,
          413,
        );
      },
    );
    await t.test("ações ficam registradas sem incluir segredos", async () => {
      const events = app.db.prepare("SELECT * FROM events").all();
      assert.ok(events.some((e) => e.message.includes("saudacao-real")));
      assert.ok(!JSON.stringify(events).includes(password));
    });
  } finally {
    await app.close();
  }
  const reopened = createApplication({ databasePath: db, origin, env: {} });
  try {
    await t.test(
      "SQLite sobrevive ao reinício: conta, código e versão intactos",
      () => {
        assert.equal(
          reopened.db
            .prepare("SELECT name FROM users WHERE email=?")
            .get("alice@example.test").name,
          "Alice",
        );
        assert.equal(
          reopened.db
            .prepare("SELECT version FROM versions WHERE name=?")
            .get("cli-real").version,
          "1.0.0",
        );
      },
    );
  } finally {
    reopened.db.close();
    await rm(directory, { recursive: true, force: true });
  }
});

test("OAuth: configuração explícita e PKCE/state com vinculação ao navegador", async () => {
  assert.deepEqual(providers({ GOOGLE_CLIENT_ID: "id" }), []);
  assert.deepEqual(
    providers({ FACEBOOK_CLIENT_ID: "id", FACEBOOK_CLIENT_SECRET: "secret" }),
    [],
  );
  const app = createApplication({
    databasePath: ":memory:",
    origin,
    env: {
      GOOGLE_CLIENT_ID: "fixture-id",
      GOOGLE_CLIENT_SECRET: "fixture-secret",
    },
  });
  app.server.listen(0, "127.0.0.1");
  await once(app.server, "listening");
  try {
    const response = await fetch(
      `http://127.0.0.1:${app.server.address().port}/api/auth/google`,
      { redirect: "manual" },
    );
    assert.equal(response.status, 302);
    const url = new URL(response.headers.get("location"));
    assert.equal(url.origin, "https://accounts.google.com");
    assert.equal(url.searchParams.get("code_challenge_method"), "S256");
    assert.ok(url.searchParams.get("state").length > 30);
    assert.match(response.headers.get("set-cookie"), /HttpOnly; SameSite=Lax/);
    assert.ok(!response.headers.get("location").includes("fixture-secret"));
  } finally {
    await app.close();
  }
});
