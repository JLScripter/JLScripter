import http from "node:http";
import { execFile } from "node:child_process";
import { mkdir } from "node:fs/promises";
import path from "node:path";
import process from "node:process";
import { createRequire } from "node:module";
import pino from "pino";
import makeWASocket, {
  DisconnectReason,
  useMultiFileAuthState,
  downloadMediaMessage,
} from "@whiskeysockets/baileys";

import { timingSafeEqual } from "node:crypto";
import { SessionAdapter } from "./adapter.mjs";
const TOKEN = process.env.JLS_WHATSAPP_TOKEN;
if (!TOKEN || TOKEN.length < 24) throw new Error("Defina JLS_WHATSAPP_TOKEN com pelo menos 24 caracteres no ambiente da ponte e do JLScript.");

const HOST = "127.0.0.1";
const PORT = Number(process.env.JLS_WHATSAPP_PORT || 3211);
const AUTH_ROOT = path.resolve(".jls-cache", "whatsapp");
const sessions = new Map();
const credentialWrites = new Map();
const require = createRequire(import.meta.url);
const QRCode = require("qrcode-terminal/vendor/QRCode");
const QRErrorCorrectLevel = require("qrcode-terminal/vendor/QRCode/QRErrorCorrectLevel");

function json(response, status, data) {
  response.writeHead(status, {
    "content-type": "application/json; charset=utf-8",
  });
  response.end(JSON.stringify(data));
}

async function body(request) {
  const chunks = [];
  let size = 0;
  for await (const chunk of request) {
    size += chunk.length;
    if (size > 1024 * 1024) throw new Error("Corpo excede 1 MiB.");
    chunks.push(chunk);
  }
  if (!size) return {};
  const raw = new TextDecoder("utf-8", { fatal: true }).decode(Buffer.concat(chunks, size));

  try {
    return JSON.parse(raw);
  } catch {
    // A ponte nativa envia Base64 para manter texto, emojis e aspas seguros
    // ao atravessar a linha de comando do sistema operacional.
    return JSON.parse(Buffer.from(raw, "base64").toString("utf8"));
  }
}

function qrSvg(texto) {
  const qr = new QRCode(-1, QRErrorCorrectLevel.M);
  qr.addData(texto);
  qr.make();
  const tamanho = qr.getModuleCount();
  const celula = 8;
  let modulos = "";
  for (let y = 0; y < tamanho; y += 1) {
    for (let x = 0; x < tamanho; x += 1) {
      if (qr.isDark(y, x))
        modulos += `<rect x="${x * celula}" y="${y * celula}" width="${celula}" height="${celula}"/>`;
    }
  }
  return `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 ${tamanho * celula} ${tamanho * celula}">${modulos}</svg>`;
}

function painel(response) {
  const atual = [...sessions.values()].find((sessao) => sessao.qr);
  const conteudo = atual
    ? `<p>Abra o WhatsApp no celular, entre em <b>Dispositivos conectados</b> e escaneie o código da sessão <b>${atual.name}</b>.</p><div class="qr">${qrSvg(atual.qr)}</div>`
    : "<p>Aguardando uma sessão criada pela JLScript ou a confirmação da conexão.</p>";
  response.writeHead(200, { "content-type": "text/html; charset=utf-8" });
  response.end(
    `<!doctype html><html lang="pt-BR"><head><meta charset="utf-8"><meta http-equiv="refresh" content="3"><title>JLScript WhatsApp</title><style>body{margin:0;min-height:100vh;display:grid;place-items:center;background:#07111f;color:#eaf2ff;font:16px Arial,sans-serif}.card{width:min(480px,90vw);padding:32px;border:1px solid #1f6feb;border-radius:20px;background:#0c1b2d;box-shadow:0 20px 60px #0008}h1{margin-top:0;color:#55a8ff}.qr{margin:24px auto;padding:18px;background:white;border-radius:14px;width:min(320px,80vw)}svg{display:block;width:100%;height:auto;fill:#080d16}</style></head><body><main class="card"><h1>JLScript WhatsApp</h1>${conteudo}</main></body></html>`,
  );
}

async function createSocket(name) {
  const folder = path.join(AUTH_ROOT, name);
  await mkdir(folder, { recursive: true });
  await credentialWrites.get(name);
  const { state, saveCreds } = await useMultiFileAuthState(folder);
  const socket = makeWASocket({ auth: state, logger: pino({ level: "silent" }) });
  socket.ev.on("creds.update", () => {
    const write = (credentialWrites.get(name) ?? Promise.resolve()).then(saveCreds);
    credentialWrites.set(name, write);
    write.catch(error => socket.end(new Error(`Não foi possível salvar a sessão: ${error.message}`)));
  });
  return socket;
}
function session(name = "padrao") {
  if (typeof name !== "string" || !/^[a-zA-Z0-9_-]{1,64}$/.test(name)) throw new Error("Nome de sessão inválido.");
  if (!sessions.has(name)) {
    if (sessions.size >= 16) throw new Error("Limite de 16 sessões atingido.");
    sessions.set(name, new SessionAdapter(name, {
      createSocket, downloadMedia: downloadMediaMessage,
      restartRequired: DisconnectReason.restartRequired, loggedOut: DisconnectReason.loggedOut,
      renderQr: code => {
        if (typeof code !== "string" || !code.length || code.length > 4096) throw new Error("Código QR inválido.");
        return new Promise(resolve => require("qrcode-terminal").generate(code, { small: true }, resolve));
      },
    }));
  }
  return sessions.get(name);
}
function authorized(request) {
  const value = Buffer.from(request.headers.authorization ?? "");
  const expected = Buffer.from(`Bearer ${TOKEN}`);
  return value.length === expected.length && timingSafeEqual(value, expected);
}
function openWhatsAppWeb() {
  const url = "https://web.whatsapp.com";
  const [program, args] = process.platform === "win32"
    ? ["cmd.exe", ["/d", "/c", "start", "", url]]
    : [process.platform === "darwin" ? "open" : "xdg-open", [url]];
  return new Promise((resolve, reject) => {
    execFile(program, args, { windowsHide: true, timeout: 10000 }, error => error ? reject(error) : resolve());
  });
}
const server = http.createServer(async (request, response) => {
  try {
    const url = new URL(request.url, `http://${HOST}:${PORT}`);
    if (request.headers.origin && request.headers.origin !== `http://${HOST}:${PORT}`)
      return json(response, 403, { erro: "Origem não permitida." });
    if (request.method === "GET" && url.pathname === "/health")
      return json(response, 200, { ok: true, protocol: 2 });
    if (!authorized(request)) return json(response, 401, { erro: "Token local ausente ou inválido." });
    if (request.method === "GET" && url.pathname === "/") return painel(response);
    if (request.method === "POST" && url.pathname === "/web/open") {
      await openWhatsAppWeb();
      return json(response, 200, { ok: true });
    }
    if (request.method === "GET" && url.pathname === "/v2/events")
      return json(response, 200, session(url.searchParams.get("session") ?? "padrao").poll(Number(url.searchParams.get("cursor") ?? 0), url.searchParams.get("subscriber")));
    if (request.method === "POST" && url.pathname === "/v2/rpc") {
      const data = await body(request);
      const current = session(data.session);
      const baseline = current.subscribe(data.subscriber);
      try { return json(response, 200, await current.rpc(data)); }
      catch (error) {
        const lifecycle = data.target === "client" && ["connect", "restart"].includes(data.method);
        const event = lifecycle ? current.events.findLast(entry => entry.id > baseline && ["authFailure", "disconnected", "error"].includes(entry.type)) : undefined;
        return json(response, 400, { erro: error.message, state: current.state, event });
      }
    }
    // Temporary authenticated compatibility routes for older bridge consumers.
    if (request.method === "POST" && url.pathname === "/sessions") {
      const { nome = "padrao" } = await body(request);
      const current = session(nome);
      current.connect().catch(error => current.event("error", error.message));
      return json(response, 202, { nome, status: current.state });
    }
    if (request.method === "POST" && url.pathname === "/messages") {
      const { sessao = "padrao", para, texto } = await body(request);
      const result = await session(sessao).rpc({ method: "sendMessage", args: [para, texto] });
      return json(response, 200, { ok: true, id: result.data.id });
    }
    return json(response, 404, { erro: "Rota não encontrada." });
  } catch (error) {
    return json(response, 400, { erro: error.message });
  }
});
server.requestTimeout = 130000;
server.headersTimeout = 10000;
server.on("error", error => { console.error("[JLS WhatsApp]", error.message); process.exitCode = 1; });
server.listen(PORT, HOST, () => console.log(`[JLS WhatsApp] Ponte em http://${HOST}:${server.address().port}`));
for (const signal of ["SIGTERM", "SIGINT"]) process.once(signal, async () => {
  server.close();
  await Promise.allSettled([...sessions.values()].map(session => session.stop()));
  await Promise.allSettled(credentialWrites.values());
});
