import http from "node:http";
import { exec } from "node:child_process";
import { mkdir } from "node:fs/promises";
import path from "node:path";
import process from "node:process";
import { createRequire } from "node:module";
import pino from "pino";
import makeWASocket, {
  DisconnectReason,
  fetchLatestBaileysVersion,
  useMultiFileAuthState,
} from "@whiskeysockets/baileys";

const HOST = "127.0.0.1";
const PORT = Number(process.env.JLS_WHATSAPP_PORT || 3211);
const AUTH_ROOT = path.resolve(".jls-cache", "whatsapp");
const sessions = new Map();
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
  let raw = "";
  for await (const chunk of request) raw += chunk;
  if (!raw) return {};

  try {
    return JSON.parse(raw);
  } catch {
    // A ponte nativa envia Base64 para manter texto, emojis e aspas seguros
    // ao atravessar a linha de comando do sistema operacional.
    return JSON.parse(Buffer.from(raw, "base64").toString("utf8"));
  }
}

function abrirWhatsAppWeb() {
  const url = "https://web.whatsapp.com";
  if (process.platform === "win32") exec(`start "" "${url}"`);
  else if (process.platform === "darwin") exec(`open "${url}"`);
  else exec(`xdg-open "${url}"`);
}

function abrirPainel() {
  const url = `http://${HOST}:${PORT}`;
  if (process.platform === "win32") exec(`start "" "${url}"`);
  else if (process.platform === "darwin") exec(`open "${url}"`);
  else exec(`xdg-open "${url}"`);
}

function abrirWhatsAppDesktop() {
  if (process.platform === "win32") exec('start "" "whatsapp:"');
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
    ? `<p>Abra o WhatsApp no celular, entre em <b>Dispositivos conectados</b> e escaneie o código da sessão <b>${atual.nome}</b>.</p><div class="qr">${qrSvg(atual.qr)}</div>`
    : "<p>Aguardando uma sessão criada pela JLScript ou a confirmação da conexão.</p>";
  response.writeHead(200, { "content-type": "text/html; charset=utf-8" });
  response.end(
    `<!doctype html><html lang="pt-BR"><head><meta charset="utf-8"><meta http-equiv="refresh" content="3"><title>JLScript WhatsApp</title><style>body{margin:0;min-height:100vh;display:grid;place-items:center;background:#07111f;color:#eaf2ff;font:16px Arial,sans-serif}.card{width:min(480px,90vw);padding:32px;border:1px solid #1f6feb;border-radius:20px;background:#0c1b2d;box-shadow:0 20px 60px #0008}h1{margin-top:0;color:#55a8ff}.qr{margin:24px auto;padding:18px;background:white;border-radius:14px;width:min(320px,80vw)}svg{display:block;width:100%;height:auto;fill:#080d16}</style></head><body><main class="card"><h1>JLScript WhatsApp</h1>${conteudo}</main></body></html>`,
  );
}

async function conectar(nome) {
  if (sessions.has(nome)) return sessions.get(nome);
  const pasta = path.join(AUTH_ROOT, nome);
  await mkdir(pasta, { recursive: true });
  const { state, saveCreds } = await useMultiFileAuthState(pasta);
  const { version } = await fetchLatestBaileysVersion();
  const sessao = { nome, status: "conectando", socket: null, qr: null };
  const socket = makeWASocket({
    auth: state,
    version,
    printQRInTerminal: false,
    logger: pino({ level: "silent" }),
  });
  sessao.socket = socket;
  sessions.set(nome, sessao);
  socket.ev.on("creds.update", saveCreds);
  socket.ev.on("connection.update", ({ connection, lastDisconnect, qr }) => {
    if (qr) {
      sessao.qr = qr;
      sessao.status = "aguardando_qr";
      console.log(`\n[JLS WhatsApp] Escaneie o QR Code da sessão '${nome}':`);
      console.log(`[JLS WhatsApp] QR Code disponível no painel local.`);
    }
    if (connection === "open") {
      sessao.status = "conectado";
      sessao.qr = null;
      console.log(`[JLS WhatsApp] Sessão '${nome}' conectada.`);
    }
    if (connection === "close") {
      const codigo = lastDisconnect?.error?.output?.statusCode;
      sessions.delete(nome);
      if (codigo !== DisconnectReason.loggedOut)
        conectar(nome).catch(console.error);
    }
  });
  return sessao;
}

const server = http.createServer(async (request, response) => {
  try {
    const url = new URL(request.url, `http://${HOST}:${PORT}`);
    if (request.method === "GET" && url.pathname === "/")
      return painel(response);
    if (request.method === "GET" && url.pathname === "/health")
      return json(response, 200, {
        ok: true,
        sessions: [...sessions.values()].map(({ nome, status }) => ({
          nome,
          status,
        })),
      });
    if (request.method === "POST" && url.pathname === "/web/open") {
      abrirWhatsAppWeb();
      return json(response, 200, { ok: true });
    }
    if (request.method === "POST" && url.pathname === "/sessions") {
      const { nome = "padrao" } = await body(request);
      const sessao = await conectar(nome);
      return json(response, 202, {
        nome: sessao.nome,
        status: sessao.status,
        qrDisponivel: Boolean(sessao.qr),
      });
    }
    if (request.method === "POST" && url.pathname === "/messages") {
      const { sessao = "padrao", para, texto } = await body(request);
      const atual = sessions.get(sessao);
      if (!atual || atual.status !== "conectado")
        return json(response, 409, {
          erro: "Sessão não conectada. Crie a sessão e escaneie o QR Code.",
        });
      if (!para || !texto)
        return json(response, 400, {
          erro: "Campos 'para' e 'texto' são obrigatórios.",
        });
      const jid = `${String(para).replace(/\D/g, "")}@s.whatsapp.net`;
      const resultado = await atual.socket.sendMessage(jid, {
        text: String(texto),
      });
      return json(response, 200, { ok: true, id: resultado.key.id });
    }
    return json(response, 404, { erro: "Rota não encontrada." });
  } catch (erro) {
    return json(response, 500, { erro: erro.message });
  }
});

server.on("error", (error) => {
  if (error.code === "EADDRINUSE") {
    console.log(
      `[JLScript WhatsApp] Conector ja esta ativo em http://${HOST}:${PORT}`,
    );
    process.exit(0);
  }

  console.error(
    "[JLScript WhatsApp] Falha ao iniciar o conector:",
    error.message,
  );
  process.exit(1);
});

server.listen(PORT, HOST, async () => {
  console.log(`[JLS WhatsApp] Conector local em http://${HOST}:${PORT}`);
  abrirWhatsAppWeb();
  abrirWhatsAppDesktop();
  abrirPainel();
  console.log("[JLS WhatsApp] Aguardando uma sessao criada pela JLScript.");
});
