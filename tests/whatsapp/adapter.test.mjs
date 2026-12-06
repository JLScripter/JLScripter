import { test } from 'node:test';
import assert from 'node:assert/strict';
import { EventEmitter } from 'node:events';
import { mkdtemp, readFile, writeFile, rm } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import path from 'node:path';
import { SessionAdapter, number } from '../../whatsapp-connector/adapter.mjs';

function fixture() {
  const calls = [];
  const socket = { ev: new EventEmitter(), user: { id: '5511999999999@s.whatsapp.net', name: 'Controlled adapter' },
    sendMessage: async (remoteJid, message, options) => { calls.push({ remoteJid, message, options }); return { key: { id: `id${calls.length}`, remoteJid, fromMe: true }, message, messageTimestamp: 1700000000 }; },
    end: () => {}, fetchBlocklist: async () => [], onWhatsApp: async () => [{ exists: true }],
    profilePictureUrl: async () => 'https://example.invalid/photo', updateBlockStatus: async (...a) => { calls.push(a); },
    groupMetadata: async id => ({ id, subject: 'Grupo', desc: 'Descrição', participants: [] }),
    groupFetchAllParticipating: async () => ({ '123456789@g.us': { id: '123456789@g.us', subject: 'Grupo', participants: [] } }), groupCreate: async () => ({ id: '123456789@g.us', subject: 'Grupo', participants: [] }),
    groupParticipantsUpdate: async (...a) => { calls.push(a); return [{ status: '200' }]; }, groupLeave: async id => calls.push(id),
    sendPresenceUpdate: async (...a) => calls.push(a),
  };
  const adapter = new SessionAdapter('test', { createSocket: async () => socket, downloadMedia: async () => [Buffer.from([1,2,3])], renderQr: async () => true });
  const connect = async () => { const ready = adapter.connect(); await new Promise(resolve => setImmediate(resolve)); socket.ev.emit('connection.update', { qr: 'real-transport-test-data' }); assert.equal(adapter.state, 'aguardando_qr'); socket.ev.emit('connection.update', { connection: 'open' }); await ready; };
  return { socket, calls, adapter, connect };
}
test('number validation never silently drops letters', () => {
  assert.equal(number('+55 (11) 99999-9999'), '5511999999999');
  for (const invalid of ['abc', '01199999999', 'https://example.org', '1']) assert.throws(() => number(invalid), /inválido/);
});
test('connection resolves only after open, events have monotonic cursor', async () => {
  const { adapter, connect } = fixture(); await connect();
  assert.equal(adapter.state, 'conectado');
  assert.deepEqual(adapter.poll(0).events.map(e => e.type), ['qr', 'authenticated', 'ready']);
  assert.equal(adapter.poll(3).events.length, 0);
  await adapter.rpc({ method: 'stop' }); assert.equal(adapter.state, 'desconectado');
  await assert.rejects(adapter.rpc({ method: 'sendMessage', args: ['5511999999999','oi'] }), /não conectado/);
});
test('messages, async reply, edit, reactions, download and forwarding use socket', async () => {
  const { adapter, socket, calls, connect } = fixture(); await connect();
  socket.ev.emit('messages.upsert', { messages: [
    { key: { id: 'incoming', remoteJid: '5511888888888@s.whatsapp.net' }, message: { conversation: 'Olá' }, messageTimestamp: 1700000000 },
    { key: { id: 'second', remoteJid: '5511888888888@s.whatsapp.net' }, message: { conversation: '!ping' } },
  ] });
  assert.equal(adapter.poll(3).events.length, 2);
  const sent = await adapter.rpc({ method: 'sendMessage', args: ['5511999999999','texto'] });
  assert.equal(sent.kind, 'message');
  await adapter.rpc({ target: 'message', id: 'incoming', method: 'reply', args: ['Pong'] });
  assert.equal(calls.at(-1).options.quoted.key.id, 'incoming');
  await assert.rejects(adapter.rpc({ target: 'message', id: 'incoming', method: 'edit', args: ['x'] }), /próprias/);
  for (const [method,args] of [['edit',['novo']],['delete',[]],['react',['👍']],['removeReaction',[]],['forward',['5511888888888']]])
    await adapter.rpc({ target: 'message', id: sent.data.id, method, args });
  assert.deepEqual(await adapter.rpc({ target: 'message', id: 'incoming', method: 'download' }), { kind: 'bytes', data: 'AQID' });
});
test('contacts, groups, call and presence expose actual adapter results', async () => {
  const { adapter, socket, calls, connect } = fixture(); await connect();
  socket.ev.emit('contacts.upsert', [{ id: '5511999999999@s.whatsapp.net', name: 'Lucas' }]);
  const contact = await adapter.rpc({ method: 'contact', args: ['5511999999999'] });
  assert.equal(contact.data.nome, 'Lucas'); assert.equal(contact.data.salvo, true);
  assert.equal((await adapter.rpc({ method: 'contacts' })).length, 1);
  assert.equal(await adapter.rpc({ method: 'exists', args: ['5511999999999'] }), true);
  for (const method of ['photo','block','unblock']) await adapter.rpc({ target: 'contact', id: contact.data.id, method });
  const group = await adapter.rpc({ method: 'createGroup', args: ['Grupo',['5511999999999']] });
  assert.equal(group.data.nome, 'Grupo'); assert.equal((await adapter.rpc({ method: 'groups' })).length, 1);
  for (const method of ['add','remove','promote','demote']) await adapter.rpc({ target: 'group', id: group.data.id, method, args: ['5511999999999'] });
  await adapter.rpc({ target: 'group', id: group.data.id, method: 'sendMessage', args: ['oi'] });
  await adapter.rpc({ target: 'group', id: group.data.id, method: 'leave' });
  for (const method of ['typing','stopTyping','recording','stopRecording']) await adapter.rpc({ method, args: ['5511999999999'] });
  assert.deepEqual(calls.at(-1), ['paused','5511999999999@s.whatsapp.net']);
  socket.ev.emit('call', [{ id: 'call1' }]); assert.equal(adapter.poll(3).events.at(-1).type, 'call');
});
test('media reads real temporary files, geographic validation and contacts', async () => {
  const { adapter, calls, connect } = fixture(); await connect();
  const directory = await mkdtemp(path.join(tmpdir(),'jls-wa-'));
  try {
    for (const [method, filename, key] of [
      ['sendImage','image.png','image'], ['sendVideo','video.mp4','video'],
      ['sendAudio','tone.mp3','audio'], ['sendFile','document.txt','document'],
    ]) {
      const bytes = await readFile(new URL(`../fixtures/whatsapp/${filename}`, import.meta.url));
      const file = path.join(directory, `mídia-${filename}`);
      await writeFile(file, bytes);
      await adapter.rpc({ method, args: ['5511999999999',file] });
      assert.equal(calls.at(-1).message.fileName, `mídia-${filename}`);
      assert.deepEqual(calls.at(-1).message[key], bytes);
    }
    await adapter.rpc({ method: 'sendLocation', args: ['5511999999999',-23,-46] });
    await assert.rejects(adapter.rpc({ method: 'sendLocation', args: ['5511999999999',91,0] }), /inválidas/);
    await adapter.rpc({ method: 'sendContact', args: ['5511999999999',{ nome: 'Lucas', numero: '5511888888888' }] });
    assert.match(calls.at(-1).message.contacts.contacts[0].vcard,/TEL;waid=5511888888888/);
  } finally { await rm(directory,{recursive:true}); }
});
test('authentication failure is not reported as a successful connection', async () => {
  const { adapter, socket } = fixture(); const pending = adapter.connect();
  await new Promise(resolve => setImmediate(resolve));
  socket.ev.emit('connection.update',{connection:'close',lastDisconnect:{error:Object.assign(new Error('logged out'),{output:{statusCode:401}})}});
  await assert.rejects(pending,/logged out/); assert.equal(adapter.state,'falha_autenticacao');
  assert.equal(adapter.poll(0).events[0].type,'authFailure');
});

test('pairing restart uses a fresh socket and only then resolves connect', async () => {
  const sockets = [];
  const adapter = new SessionAdapter('pairing', {
    createSocket: async () => {
      const socket = { ev: new EventEmitter(), end() {} };
      sockets.push(socket);
      return socket;
    },
  });
  const pending = adapter.connect();
  await new Promise(resolve => setImmediate(resolve));
  sockets[0].ev.emit('connection.update', { qr: 'controlled-pairing' });
  sockets[0].ev.emit('connection.update', { connection: 'close', lastDisconnect: {
    error: Object.assign(new Error('restart required'), { output: { statusCode: 515 } }),
  } });
  await new Promise(resolve => setImmediate(resolve));
  assert.equal(sockets.length, 2);
  assert.equal(adapter.state, 'conectando');
  sockets[0].ev.emit('connection.update', { connection: 'open' });
  assert.equal(adapter.state, 'conectando');
  sockets[1].ev.emit('connection.update', { connection: 'open' });
  assert.equal(await pending, true);
  assert.deepEqual(adapter.poll(0).events.map(event => event.type), ['qr', 'authenticated', 'ready']);
  await adapter.stop();
});

test('stop cancels a pending connection and ignores late socket events', async () => {
  const { adapter, socket } = fixture();
  const pending = adapter.connect();
  const rejected = assert.rejects(pending, /parar/);
  await new Promise(resolve => setImmediate(resolve));
  await adapter.stop();
  await rejected;
  socket.ev.emit('connection.update', { connection: 'open' });
  assert.equal(adapter.state, 'desconectado');
});

test('a new subscriber sees only live messages and a pending pairing QR', async () => {
  const { adapter, connect, socket } = fixture();
  await connect();
  socket.ev.emit('messages.upsert', { messages: [{ key: { id: 'old', remoteJid: '5511999999999@s.whatsapp.net' }, message: { conversation: 'old' } }] });
  const initial = adapter.poll(0, 'new-client');
  assert.deepEqual(initial.events, []);
  socket.ev.emit('messages.upsert', { messages: [{ key: { id: 'live', remoteJid: '5511999999999@s.whatsapp.net' }, message: { conversation: 'live' } }] });
  assert.deepEqual(adapter.poll(initial.cursor, 'new-client').events.map(event => event.value.data.id), ['live']);
  await adapter.stop();

  const waiting = fixture();
  const pending = waiting.adapter.connect();
  await new Promise(resolve => setImmediate(resolve));
  waiting.socket.ev.emit('connection.update', { qr: 'awaiting-scan' });
  assert.equal(waiting.adapter.poll(0, 'new-client').events[0].value, 'awaiting-scan');
  const rejected = assert.rejects(pending, /parar/);
  await waiting.adapter.stop();
  await rejected;
});
