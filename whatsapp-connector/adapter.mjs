// Socket adapter shared by the real Baileys bridge and controlled unit tests.
// No runtime callbacks or JLScript Values cross this boundary.
import { open } from 'node:fs/promises';
import path from 'node:path';

export function number(value) {
  const text = String(value);
  if (!/^[+()\d.\s-]+$/.test(text)) throw new Error('Número inválido: informe DDI e 8 a 15 dígitos.');
  const digits = text.replace(/\D/g, '');
  if (!/^[1-9]\d{7,14}$/.test(digits)) throw new Error('Número inválido: informe DDI e 8 a 15 dígitos.');
  return digits;
}
function jid(value) {
  if (typeof value === 'string' && (/^\d+(?:-\d+)?@g\.us$/.test(value) || /^\d+(?::\d+)?@(?:s\.whatsapp\.net|lid)$/.test(value))) return value;
  return `${number(value)}@s.whatsapp.net`;
}
const envelope = (kind, data) => ({ kind, data });
const keyOf = (message) => message.key;
const MEDIA_LIMIT = 8 * 1024 * 1024;
async function readMedia(filename) {
  const handle = await open(filename, 'r');
  try {
    const stat = await handle.stat();
    if (!stat.isFile() || stat.size <= 0 || stat.size > MEDIA_LIMIT)
      throw new Error('Mídia precisa ser um arquivo regular de até 8 MiB.');
    const buffer = Buffer.alloc(stat.size + 1);
    let offset = 0;
    while (offset < buffer.length) {
      const { bytesRead } = await handle.read(buffer, offset, buffer.length - offset, null);
      if (!bytesRead) break;
      offset += bytesRead;
    }
    if (offset !== stat.size) throw new Error('Arquivo mudou durante a leitura da mídia.');
    return buffer.subarray(0, offset);
  } finally { await handle.close(); }
}

export class SessionAdapter {
  constructor(name, { createSocket, downloadMedia, renderQr, restartRequired = 515, loggedOut = 401 }) {
    this.name = name;
    this.createSocket = createSocket;
    this.downloadMedia = downloadMedia;
    this.renderQr = renderQr;
    this.restartRequired = restartRequired;
    this.loggedOut = loggedOut;
    this.connectionAbort = null;
    this.qr = null;
    this.state = 'criado';
    this.socket = null;
    this.connecting = null;
    this.contacts = new Map();
    this.messages = new Map();
    this.events = [];
    this.subscribers = new Map();
    this.sequence = 0;
  }
  event(type, value) {
    this.events.push({ id: ++this.sequence, type, value });
    if (this.events.length > 1024) this.events.shift();
  }
  subscribe(id) {
    if (!id) return 0; // Compatibility for older HTTP clients.
    if (typeof id !== 'string' || !/^[a-zA-Z0-9_-]{1,64}$/.test(id)) throw new Error('Identificador de assinante inválido.');
    const now = Date.now();
    const existing = this.subscribers.get(id);
    if (existing) { existing.seen = now; return existing.baseline; }
    for (const [key, entry] of this.subscribers) {
      if (now - entry.seen > 600000) this.subscribers.delete(key);
    }
    if (this.subscribers.size >= 64) throw new Error('Limite de assinantes de eventos atingido.');
    const qr = this.qr ? this.events.findLast(event => event.type === 'qr') : null;
    const baseline = qr ? qr.id - 1 : this.sequence;
    this.subscribers.set(id, { baseline, seen: now });
    return baseline;
  }
  poll(cursor, subscriber) {
    if (!Number.isSafeInteger(cursor) || cursor < 0) throw new Error('Cursor de eventos inválido.');
    const after = Math.max(cursor, this.subscribe(subscriber));
    if (after > this.sequence) throw new Error('A ponte reiniciou; crie outro cliente local.');
    if (this.events.length && after < this.events[0].id - 1) throw new Error('Fila de eventos excedida; reconecte o cliente.');
    return { cursor: this.sequence, events: this.events.filter(event => event.id > after), state: this.state };
  }
  message(raw) {
    if (!raw?.key?.id) throw new Error('Mensagem sem identificador.');
    const id = raw.key.id;
    const wire = raw.message?.ephemeralMessage?.message ?? raw.message;
    const body = wire?.viewOnceMessage?.message ?? wire ?? {};
    const type = Object.keys(body).find(k => k !== 'messageContextInfo') ?? 'unknown';
    const timestamp = Number(raw.messageTimestamp ?? Date.now() / 1000);
    const date = new Date(timestamp * 1000);
    const from = raw.key.participant ?? raw.key.remoteJid ?? '';
    const phoneJid = [from, raw.key.participantAlt, raw.key.participant ? null : raw.key.remoteJidAlt]
      .find(value => value?.endsWith('@s.whatsapp.net'));
    const phone = phoneJid?.split('@')[0].split(':')[0] ?? '';
    this.messages.set(id, raw);
    if (this.messages.size > 2048) this.messages.delete(this.messages.keys().next().value);
    return envelope('message', { id, numero: phone, number: phone,
      texto: body.conversation ?? body.extendedTextMessage?.text ?? body[type]?.caption ?? '',
      text: body.conversation ?? body.extendedTextMessage?.text ?? body[type]?.caption ?? '',
      tipo: type, type, data: date.toISOString().slice(0,10), date: date.toISOString().slice(0,10),
      hora: date.toISOString().slice(11,19), time: date.toISOString().slice(11,19),
      minha: Boolean(raw.key.fromMe), mine: Boolean(raw.key.fromMe), grupo: raw.key.remoteJid?.endsWith('@g.us') ?? false,
      group: raw.key.remoteJid?.endsWith('@g.us') ?? false, jid: raw.key.remoteJid });
  }
  connect() {
    if (this.state === 'conectado') return Promise.resolve(true);
    if (this.connecting) return this.connecting;
    this.state = 'conectando';
    const controller = new AbortController();
    this.connectionAbort = controller;
    const deadline = setTimeout(() => controller.abort(new Error('Autenticação expirou após 120 segundos.')), 120000);
    this.connecting = this.openSession(controller.signal).catch(error => {
      if (this.state === 'conectando' || this.state === 'aguardando_qr') {
        this.state = 'erro';
        this.event('error', error.message);
      }
      throw error;
    }).finally(() => {
      clearTimeout(deadline);
      this.connecting = null;
      this.connectionAbort = null;
    });
    return this.connecting;
  }
  async openSession(signal) {
    // Pairing can require replacing the socket after credentials were saved.
    for (let attempt = 0; attempt < 3; attempt++) {
      signal.throwIfAborted();
      const socket = await this.createSocket(this.name);
      if (signal.aborted) {
        socket.end(signal.reason);
        throw signal.reason;
      }
      this.socket = socket;
      if (await this.waitForOpen(socket, signal) === 'open') return true;
    }
    throw new Error('O WhatsApp solicitou reinícios repetidos da sessão.');
  }
  waitForOpen(socket, signal) {
    return new Promise((resolve, reject) => {
      let opened = false;
      const active = () => this.socket === socket;
      const abort = () => {
        if (active()) this.socket = null;
        this.qr = null;
        socket.end(signal.reason);
        reject(signal.reason);
      };
      signal.addEventListener('abort', abort, { once: true });
      const finish = () => signal.removeEventListener('abort', abort);
      socket.ev.on('connection.update', update => {
        if (!active()) return;
        if (update.qr) {
          this.qr = update.qr;
          this.state = 'aguardando_qr';
          this.event('qr', update.qr);
        }
        if (update.connection === 'open' && !opened) {
          opened = true;
          this.qr = null;
          this.state = 'conectado';
          finish();
          this.event('authenticated', socket.user ?? {});
          this.event('ready', socket.user ?? {});
          resolve('open');
        }
        if (update.connection !== 'close') return;
        this.socket = null;
        this.qr = null;
        finish();
        const error = update.lastDisconnect?.error;
        const code = error?.output?.statusCode;
        if (!opened && code === this.restartRequired) {
          this.state = 'conectando';
          resolve('restart');
          return;
        }
        const loggedOut = code === this.loggedOut;
        this.state = loggedOut ? 'falha_autenticacao' : 'desconectado';
        const reason = error?.message ?? 'Conexão encerrada.';
        this.event(loggedOut ? 'authFailure' : 'disconnected', reason);
        reject(new Error(reason));
      });
      socket.ev.on('messages.upsert', ({ messages, type }) => {
        if (!active() || (type && type !== 'notify')) return;
        for (const raw of messages ?? []) {
          try { this.event('message', this.message(raw)); }
          catch (error) { this.event('error', error.message); }
        }
      });
      const ingestContacts = contacts => {
        if (!active()) return;
        for (const contact of contacts ?? []) {
          if (contact.id) this.contacts.set(contact.id, { ...this.contacts.get(contact.id), ...contact });
        }
      };
      socket.ev.on('messaging-history.set', ({ contacts }) => ingestContacts(contacts));
      socket.ev.on('contacts.upsert', ingestContacts);
      socket.ev.on('contacts.update', ingestContacts);
      socket.ev.on('call', calls => {
        if (active()) for (const call of calls ?? []) this.event('call', call);
      });
    });
  }
  async stop() {
    const pending = this.connecting;
    const socket = this.socket;
    this.state = 'desconectado';
    this.qr = null;
    const reason = new Error('Cliente encerrado por parar().');
    if (this.connectionAbort) this.connectionAbort.abort(reason);
    if (this.socket === socket && socket) {
      this.socket = null;
      socket.end(reason);
    }
    if (pending) await pending.catch(() => {});
    return true;
  }
  requireSocket() {
    if (this.state !== 'conectado' || !this.socket) throw new Error('Cliente não conectado; aguarde conectar() e a autenticação.');
    return this.socket;
  }
  async contact(id) {
    const socket = this.requireSocket();
    const remote = jid(id);
    return this.contactSnapshot(remote, new Set(await socket.fetchBlocklist()));
  }
  contactSnapshot(remote, blocked) {
    const saved = this.contacts.get(remote);
    const name = saved?.name ?? saved?.notify ?? '';
    const phone = remote.endsWith('@s.whatsapp.net') ? remote.split('@')[0].split(':')[0] : '';
    return envelope('contact', { id: remote, nome: name, name, numero: phone, number: phone,
      salvo: Boolean(saved?.name), saved: Boolean(saved?.name), bloqueado: blocked.has(remote), blocked: blocked.has(remote) });
  }
  async group(id) {
    if (!/^\d+(?:-\d+)?@g\.us$/.test(id)) throw new Error('Identificador de grupo inválido.');
    const meta = await this.requireSocket().groupMetadata(id);
    return this.groupSnapshot(meta);
  }
  groupSnapshot(meta) {
    const participants = meta.participants ?? [];
    return envelope('group', { id: meta.id, nome: meta.subject, name: meta.subject, descricao: meta.desc ?? '', description: meta.desc ?? '',
      participantes: participants, participants });
  }
  async rpc({ target = 'client', id = '', method, args = [] }) {
    if (target === 'root' && method === 'showQr') return this.renderQr(args[0]);
    if (target === 'client' && method === 'connect') return this.connect();
    if (target === 'client' && method === 'stop') return this.stop();
    if (target === 'client' && method === 'restart') { await this.stop(); return this.connect(); }
    const socket = this.requireSocket();
    const send = async (to, content, options) => this.message(await socket.sendMessage(jid(to), content, options));
    if (target === 'client') {
      switch (method) {
        case 'profile': return socket.user;
        case 'sendMessage': return send(args[0], { text: args[1] });
        case 'sendImage': case 'sendVideo': case 'sendAudio': case 'sendFile': {
          const file = await readMedia(args[1]);
          const key = { sendImage: 'image', sendVideo: 'video', sendAudio: 'audio', sendFile: 'document' }[method];
          const extension = path.extname(args[1]).toLowerCase();
          const mime = { '.mp3': 'audio/mpeg', '.ogg': 'audio/ogg; codecs=opus', '.wav': 'audio/wav',
            '.m4a': 'audio/mp4', '.mp4': 'video/mp4', '.3gp': 'video/3gpp', '.png': 'image/png',
            '.jpg': 'image/jpeg', '.jpeg': 'image/jpeg', '.webp': 'image/webp', '.txt': 'text/plain',
            '.pdf': 'application/pdf' }[extension];
          if (key === 'audio' && !mime?.startsWith('audio/')) throw new Error('Áudio requer .mp3, .ogg, .wav ou .m4a; converta usando #audio.');
          return send(args[0], { [key]: file, fileName: path.basename(args[1]), ...(mime ? { mimetype: mime } : {}) });
        }
        case 'sendLocation': {
          if (!Number.isFinite(args[1]) || Math.abs(args[1]) > 90 || !Number.isFinite(args[2]) || Math.abs(args[2]) > 180) throw new Error('Latitude/longitude inválidas.');
          return send(args[0], { location: { degreesLatitude: args[1], degreesLongitude: args[2] } });
        }
        case 'sendContact': {
          const contact = args[1];
          const phone = number(contact.numero ?? contact.number);
          const name = String(contact.nome ?? contact.name ?? phone).replace(/[\r\n:;]/g, ' ');
          return send(args[0], { contacts: { displayName: name, contacts: [{ vcard: `BEGIN:VCARD\nVERSION:3.0\nFN:${name}\nTEL;waid=${phone}:+${phone}\nEND:VCARD` }] } });
        }
        case 'contact': return this.contact(args[0]);
        case 'contacts': {
          const blocked = new Set(await socket.fetchBlocklist());
          return [...this.contacts.keys()].map(id => this.contactSnapshot(id, blocked));
        }
        case 'exists': return Boolean((await socket.onWhatsApp(number(args[0])))[0]?.exists);
        case 'group': return this.group(args[0]);
        case 'groups': return Object.values(await socket.groupFetchAllParticipating()).map(meta => this.groupSnapshot(meta));
        case 'createGroup': return this.groupSnapshot(await socket.groupCreate(args[0], args[1].map(jid)));
        case 'typing': case 'stopTyping': case 'recording': case 'stopRecording':
          await socket.sendPresenceUpdate({ typing: 'composing', stopTyping: 'paused', recording: 'recording', stopRecording: 'paused' }[method], jid(args[0])); return true;
      }
    }
    if (target === 'message') {
      const raw = this.messages.get(id);
      if (!raw) throw new Error('Mensagem não disponível no cache da sessão (limite: 2048).');
      const remote = raw.key.remoteJid;
      switch (method) {
        case 'reply': return send(remote, { text: args[0] }, { quoted: raw });
        case 'edit': if (!raw.key.fromMe) throw new Error('Só é possível editar mensagens próprias.'); return send(remote, { text: args[0], edit: keyOf(raw) });
        case 'delete': return send(remote, { delete: keyOf(raw) });
        case 'react': case 'removeReaction': return send(remote, { react: { text: method === 'react' ? args[0] : '', key: keyOf(raw) } });
        case 'contact': return this.contact(raw.key.participant ?? remote);
        case 'download': {
          const stream = await this.downloadMedia(raw, 'stream', {});
          const chunks = [];
          let size = 0;
          for await (const chunk of stream) {
            size += chunk.length;
            if (size > MEDIA_LIMIT) throw new Error('Download excede 8 MiB.');
            chunks.push(chunk);
          }
          return envelope('bytes', Buffer.concat(chunks, size).toString('base64'));
        }
        case 'forward': return send(args[0], { forward: raw });
      }
    }
    if (target === 'contact') {
      if (method === 'photo') return (await socket.profilePictureUrl(id, 'image')) ?? null;
      if (method === 'block' || method === 'unblock') { await socket.updateBlockStatus(id, method); return true; }
    }
    if (target === 'group') {
      if (method === 'sendMessage') return send(id, { text: args[0] });
      if (['add', 'remove', 'promote', 'demote'].includes(method)) return socket.groupParticipantsUpdate(id, [jid(args[0])], method);
      if (method === 'leave') { await socket.groupLeave(id); return true; }
    }
    throw new Error(`Operação WhatsApp desconhecida: ${target}.${method}`);
  }
}
