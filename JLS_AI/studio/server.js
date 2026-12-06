"use strict";
// Studio UI retained. Python core owns providers and permission policy.
const http = require("node:http");
const fs = require("node:fs/promises");
const path = require("node:path");
const { spawn } = require("node:child_process");
const HOST = "127.0.0.1";
const PORT = Number(process.env.PORT || 3000);
const FILES = {
  "/": ["index.html", "text/html"],
  "/index.html": ["index.html", "text/html"],
  "/style.css": ["style.css", "text/css"],
  "/app.js": ["app.js", "text/javascript"],
  "/markdown.js": ["markdown.js", "text/javascript"],
  "/icon.svg": ["icon.svg", "image/svg+xml"],
};
const active = new Set();
function json(res, status, body) {
  if (!res.destroyed && !res.writableEnded) {
    res.writeHead(status, {
      "Content-Type": "application/json; charset=utf-8",
    });
    res.end(JSON.stringify(body));
  }
}
function safeMessages(messages) {
  return (
    Array.isArray(messages) &&
    messages.length > 0 &&
    messages.length <= 60 &&
    messages.every(
      (m) =>
        m &&
        ["user", "assistant", "system"].includes(m.role) &&
        typeof m.content === "string" &&
        m.content.length <= 18000,
    ) &&
    JSON.stringify(messages).length < 260000
  );
}
async function body(req) {
  let size = 0;
  const chunks = [];
  for await (const chunk of req) {
    size += chunk.length;
    if (size > 320000) throw new Error("Requisição excedeu 320 KiB.");
    chunks.push(chunk);
  }
  const result = JSON.parse(Buffer.concat(chunks).toString("utf8"));
  if (!result || Array.isArray(result) || typeof result !== "object")
    throw new Error("JSON inválido.");
  return result;
}
function worker(res, payload) {
  if (active.size >= 3)
    return json(res, 429, {
      error: "Há três solicitações em andamento. Aguarde.",
    });
  const child = spawn(
    process.env.JLS_AI_PYTHON || "python",
    [path.join(__dirname, "..", "main.py"), "worker"],
    {
      windowsHide: true,
      stdio: ["pipe", "pipe", "pipe"],
      env: { ...process.env, PYTHONIOENCODING: "utf-8", PYTHONUNBUFFERED: "1" },
    },
  );
  active.add(child);
  let pending = "",
    bytes = 0,
    final = false;
  let cancelTimer;
  const finish = () => {
    clearTimeout(timer);
    clearTimeout(cancelTimer);
    child.stdin.end();
    active.delete(child);
  };
  const cancel = () => {
    child.stdin.write('{"cancel":true}\n');
    cancelTimer = setTimeout(() => child.kill(), 5000);
  };
  const fail = (text) => {
    if (res.destroyed || res.writableEnded) return;
    if (!res.headersSent) return json(res, 502, { error: text });
    res.end(JSON.stringify({ type: "error", error: text }) + "\n");
  };
  const timer = setTimeout(() => {
    fail("Tempo limite do núcleo excedido.");
    cancel();
  }, 315000);
  res.on("close", () => {
    if (!res.writableEnded) cancel();
  });
  child.on("error", () => {
    fail("Python indisponível. Configure JLS_AI_PYTHON.");
    finish();
  });
  child.stderr.resume();
  child.stdin.on("error", () => {});
  child.stdout.setEncoding("utf8");
  child.stdout.on("data", (chunk) => {
    bytes += Buffer.byteLength(chunk);
    if (bytes > 900000) {
      fail("Resposta excedeu o limite.");
      child.kill();
      return;
    }
    pending += chunk;
    if (res.destroyed) return;
    let i;
    while ((i = pending.indexOf("\n")) >= 0) {
      const line = pending.slice(0, i);
      pending = pending.slice(i + 1);
      if (!line.trim()) continue;
      let event;
      try {
        event = JSON.parse(line);
      } catch {
        fail("Contrato inválido do núcleo.");
        child.kill();
        return;
      }
      if (event.type === "status" || event.type === "models") {
        final = true;
        json(res, 200, event);
        continue;
      }
      if (!["delta", "done", "error", "metadata"].includes(event.type)) {
        fail("Evento desconhecido.");
        child.kill();
        return;
      }
      if (!res.headersSent)
        res.writeHead(200, {
          "Content-Type": "application/x-ndjson; charset=utf-8",
          "X-Accel-Buffering": "no",
        });
      if (
        !res.destroyed &&
        !res.writableEnded &&
        !res.write(JSON.stringify(event) + "\n")
      ) {
        child.stdout.pause();
        res.once("drain", () => child.stdout.resume());
      }
      if (event.type === "done" || event.type === "error") final = true;
    }
  });
  child.on("close", () => {
    if (!final) fail("O núcleo encerrou sem concluir a resposta.");
    if (!res.destroyed && !res.writableEnded) res.end();
    finish();
  });
  child.stdin.write(JSON.stringify(payload) + "\n");
}
const server = http.createServer(async (req, res) => {
  const address = server.address();
  const port = address && typeof address === "object" ? address.port : PORT;
  const hosts = [`${HOST}:${port}`, `localhost:${port}`];
  if (!hosts.includes(req.headers.host))
    return json(res, 403, { error: "Host local inválido." });
  if (
    req.headers.origin &&
    !hosts.some((h) => req.headers.origin === `http://${h}`)
  )
    return json(res, 403, { error: "Origem não autorizada." });
  res.setHeader("Cache-Control", "no-store");
  res.setHeader("X-Content-Type-Options", "nosniff");
  res.setHeader("Referrer-Policy", "no-referrer");
  res.setHeader("X-Frame-Options", "DENY");
  res.setHeader(
    "Content-Security-Policy",
    "default-src 'self'; style-src 'self'; script-src 'self'; img-src 'self' data:; connect-src 'self'; object-src 'none'; base-uri 'none'; frame-ancestors 'none'; form-action 'self'",
  );
  const route = (req.url || "").split("?")[0];
  if (req.method === "GET" && route === "/health")
    return json(res, 200, {
      ok: true,
      service: "JLShell AI Studio",
      version: "3.2.0",
    });
  if (req.method === "GET" && route === "/api/settings")
    return worker(res, { operation: "status" });
  if (req.method === "GET" && route === "/api/models")
    return worker(res, { operation: "models" });
  if (req.method === "GET" && Object.hasOwn(FILES, route)) {
    try {
      const [file, type] = FILES[route];
      const data = await fs.readFile(path.join(__dirname, "public", file));
      res.writeHead(200, { "Content-Type": type + "; charset=utf-8" });
      res.end(data);
    } catch {
      json(res, 500, { error: "Arquivo da interface ausente." });
    }
    return;
  }
  if (req.method !== "POST" || !["/api/chat", "/api/models"].includes(route))
    return json(res, 404, { error: "Rota não encontrada." });
  if (req.headers["content-type"]?.split(";")[0].trim() !== "application/json")
    return json(res, 415, { error: "Use JSON." });
  try {
    const data = await body(req);
    if (route === "/api/models")
      return worker(res, {
        operation: "models",
        provider: data.provider,
        key: req.headers["x-ollama-api-key"],
      });
    if (!safeMessages(data.messages))
      return json(res, 400, { error: "Mensagens inválidas." });
    const messages = data.messages.filter((m) => m.role !== "system");
    if (messages.at(-1)?.role !== "user")
      return json(res, 400, {
        error: "A última mensagem deve ser do usuário.",
      });
    const latest = messages.pop();
    const payload = {
      message: latest.content,
      history: messages,
      session: data.session,
      approved: data.approved === true,
    };
    for (const key of [
      "provider",
      "model",
      "temperature",
      "persona",
      "instructions",
      "response_style",
      "history_turns",
    ])
      if (data[key] !== undefined) payload[key] = data[key];
    if (data.maxTokens !== undefined) payload.max_tokens = data.maxTokens;
    if (req.headers["x-ollama-api-key"])
      payload.key = req.headers["x-ollama-api-key"];
    worker(res, payload);
  } catch {
    json(res, 400, { error: "JSON inválido ou requisição muito grande." });
  }
});
server.on("close", () => {
  for (const child of active) child.kill();
});
if (require.main === module)
  server.listen(PORT, HOST, () =>
    console.log(
      `JLShell AI Studio: http://${HOST}:${server.address().port}\nCtrl+C para encerrar.`,
    ),
  );
module.exports = { server, safeMessages };
