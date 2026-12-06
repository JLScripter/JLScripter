"use strict";
const { test, after, before } = require("node:test");
const assert = require("node:assert/strict");
const http = require("node:http");
const fs = require("node:fs/promises");
const os = require("node:os");
const path = require("node:path");
const { spawn } = require("node:child_process");
const md = require("../../JLS_AI/studio/public/markdown.js");
let root,
  base,
  child,
  mock,
  calls = [];
before(async () => {
  root = await fs.mkdtemp(path.join(os.tmpdir(), "jls-ai-studio-"));
  mock = http.createServer(async (req, res) => {
    if (req.method === "GET") {
      res.end(JSON.stringify({ models: [{ name: "test-real-loopback" }] }));
      return;
    }
    let raw = "";
    for await (const c of req) raw += c;
    const body = JSON.parse(raw);
    calls.push({ route: req.url, body });
    if (body.model === "fallback" && req.url === "/api/chat") {
      res.writeHead(405);
      res.end();
      return;
    }
    if (body.model === "401") {
      res.writeHead(401);
      res.end("do-not-reflect-this-secret");
      return;
    }
    res.writeHead(200, {
      "Content-Type": req.url.startsWith("/v1")
        ? "text/event-stream"
        : "application/x-ndjson",
    });
    if (req.url.startsWith("/v1")) {
      res.end(
        'data: {"choices":[{"delta":{"content":"fallback SSE"},"finish_reason":"stop"}]}\n\ndata: [DONE]\n\n',
      );
      return;
    }
    res.write(
      JSON.stringify({ message: { content: "Olá, **JLScript**!" } }) + "\n",
    );
    if (body.model === "cancel") {
      setTimeout(() => res.end('{"done":true}\n'), 2000);
      return;
    }
    res.end('{"done":true,"eval_count":12}\n');
  });
  await new Promise((r) => mock.listen(0, "127.0.0.1", r));
  const settings = {
    provider: "ollama-cloud",
    model: "test-real-loopback",
    endpoint: "https://ollama.com",
  };
  await fs.writeFile(
    path.join(root, "config.txt"),
    "aiProvidersV2=" + JSON.stringify(settings) + "\n",
  );
  const pythonHook = [
    "import os,sys",
    "sys.path.insert(0,os.environ['JLS_FIXTURE_PACKAGE_ROOT'])",
    "from JLS_AI.providers.http_chat import HTTPChatProvider",
    "_original=HTTPChatProvider.__init__",
    "def _test(self,base,key='',**options):",
    "    _original(self,os.environ['JLS_FIXTURE_UPSTREAM'] if base=='https://ollama.com' else base,key,**options)",
    "HTTPChatProvider.__init__=_test",
  ].join("\n");
  await fs.writeFile(path.join(root,"sitecustomize.py"),pythonHook);
  // Let the OS allocate both ports; startup emits the actual listening address.
  child = spawn(process.execPath, ["server.js"], {
    cwd: path.join(__dirname, "../../JLS_AI/studio"),
    env: {
      ...process.env,
      PYTHONPATH:root, JLS_FIXTURE_PACKAGE_ROOT:path.resolve(__dirname, "../.."), JLS_FIXTURE_UPSTREAM:`http://127.0.0.1:${mock.address().port}`, OLLAMA_API_KEY:"test-key-not-personal",
      PORT: "0",
      JLS_CONFIG_PATH: path.join(root, "config.txt"),
      JLS_AI_SESSION_DIR: path.join(root, "legacy-sessions"),
    },
    stdio: ["ignore", "pipe", "pipe"],
    windowsHide: true,
  });
  base = await new Promise((resolve, reject) => {
    const timer = setTimeout(() => reject(Error("Startup timeout")), 10000);
    child.stdout.on("data", (data) => {
      const m = data.toString().match(/http:\/\/127\.0\.0\.1:(\d+)/);
      if (m) {
        clearTimeout(timer);
        resolve(m[0]);
      }
    });
    child.on("exit", (code) => reject(Error("Server exited " + code)));
  });
});
after(async () => {
  child?.kill();
  mock?.closeAllConnections();
  await new Promise((r) => mock?.close(r));
  await fs.rm(root, { recursive: true, force: true });
});
function post(data, headers = {}) {
  return fetch(base + "/api/chat", {
    method: "POST",
    headers: { "Content-Type": "application/json", ...headers },
    body: JSON.stringify(data),
  });
}
const sample = {
  provider: "ollama-cloud",
  model: "test-real-loopback",
  messages: [{ role: "user", content: "Olá" }],
  approved: true,
};
async function events(res) {
  return (await res.text()).trim().split("\n").map(JSON.parse);
}

test("real server serves UI, CSP and shared provider config", async () => {
  for (const file of [
    "/",
    "/app.js",
    "/markdown.js",
    "/style.css",
    "/icon.svg",
  ]) {
    const res = await fetch(base + file);
    assert.equal(res.status, 200);
    assert.ok((await res.text()).length > 100);
    assert.match(
      res.headers.get("content-security-policy"),
      /script-src 'self'/,
    );
  }
  const status = await (await fetch(base + "/api/settings")).json();
  assert.equal(status.settings.provider, "ollama-cloud");
});
test("actual Node -> Python -> loopback stream normalizes UTF-8", async () => {
  const output = await events(await post({ ...sample, session: "stream" }));
  assert.equal(
    output
      .filter((e) => e.type === "delta")
      .map((e) => e.content)
      .join(""),
    "Olá, **JLScript**!",
  );
  assert.equal(output.at(-1).stats.eval_count, 12);
});
test("405 switches to SSE compatibility route without duplicate generation", async () => {
  calls = [];
  const output = await events(
    await post({ ...sample, model: "fallback", session: "fallback" }),
  );
  assert.equal(
    output
      .filter((e) => e.type === "delta")
      .map((e) => e.content)
      .join(""),
    "fallback SSE",
  );
  assert.deepEqual(
    calls.map((c) => c.route),
    ["/api/chat", "/v1/chat/completions"],
  );
});
test("removed bot provider is rejected rather than used as fallback",async()=>{
 const output=await events(await post({...sample,provider:"deterministic"}));
 assert.equal(output[0].type,"error");assert.match(output[0].error,/cadeia de provedores/);
});
test("authorization required before any network generation", async () => {
  calls = [];
  const output = await events(await post({ ...sample, approved: false }));
  assert.equal(output[0].code, "approval_required");
  assert.equal(calls.length, 0);
});
test("upstream errors are redacted and keep local server alive", async () => {
  const output = await events(await post({ ...sample, model: "401" }));
  assert.equal(output.find(event=>event.type==="error")?.code, "http_401");
  assert.doesNotMatch(JSON.stringify(output), /do-not-reflect/);
  assert.equal((await fetch(base + "/health")).status, 200);
});
test("model discovery returns the actual upstream catalog", async () => {
  const data = await (await fetch(base + "/api/models")).json();
  assert.deepEqual(data.models, ["test-real-loopback"]);
});
test("foreign origins cannot read configuration or POST prompts", async () => {
  assert.equal(
    (
      await fetch(base + "/api/settings", {
        headers: { Origin: "https://evil.example" },
      })
    ).status,
    403,
  );
  assert.equal(
    (await post(sample, { Origin: "https://evil.example" })).status,
    403,
  );
  const status = await new Promise((resolve, reject) => {
    const req = http.get(
      base + "/api/settings",
      { headers: { Host: "evil.example" } },
      (res) => {
        res.resume();
        resolve(res.statusCode);
      },
    );
    req.on("error", reject);
  });
  assert.equal(status, 403);
});
test("invalid payload is rejected and static paths are allowlisted", async () => {
  assert.equal((await post({ ...sample, messages: [] })).status, 400);
  assert.equal((await fetch(base + "/server.js")).status, 404);
  assert.equal((await fetch(base + "/%2e%2e/main.py")).status, 404);
});
test("stream cancellation releases the conversation for a new generation", async () => {
  const controller = new AbortController();
  const res = await fetch(base + "/api/chat", {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify({
      ...sample,
      session: "cancel-reuse",
      model: "cancel",
    }),
    signal: controller.signal,
  });
  const reader = res.body.getReader();
  await reader.read();
  controller.abort();
  await new Promise((r) => setTimeout(r, 350));
  const next = await events(await post({ ...sample, session: "cancel-reuse" }));
  assert.equal(next.at(-1).type, "done", JSON.stringify(next));
});
test("safe Markdown preserves code, tables and formatting", () => {
  assert.match(md.render("**teste**"), /<strong>teste<\/strong>/);
  assert.match(md.render('```jls\nmostrar("oi")\n```'), /class="copy-code"/);
  assert.doesNotMatch(md.render("<img src=x onerror=alert(1)>"), /<img/);
  assert.doesNotMatch(md.render("[clique](javascript:alert(1))"), /href=/);
  assert.match(md.render("|A|B|\n|-|-|\n|1|2|"), /<table>/);
});
