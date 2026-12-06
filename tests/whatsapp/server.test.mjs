import { test } from 'node:test';
import assert from 'node:assert/strict';
import { spawn } from 'node:child_process';
import { once } from 'node:events';
import { mkdtemp, rm } from 'node:fs/promises';
import { tmpdir } from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

test('real loopback bridge protects sessions and renders a QR in the caller', { timeout: 20000 }, async () => {
  const cwd = await mkdtemp(path.join(tmpdir(), 'jls-wa-http-'));
  const token = 'jls-controlled-local-test-token';
  const child = spawn(process.execPath, [fileURLToPath(new URL('../../whatsapp-connector/server.mjs', import.meta.url))], {
    cwd,
    env: { ...process.env, JLS_WHATSAPP_TOKEN: token, JLS_WHATSAPP_PORT: '0' },
    windowsHide: true,
    stdio: ['ignore', 'pipe', 'pipe'],
  });
  const closed = once(child, 'close');
  const headers = { Authorization: `Bearer ${token}`, 'Content-Type': 'application/json' };
  try {
    const address = await new Promise((resolve, reject) => {
      let output = '';
      const timeout = setTimeout(() => reject(new Error(`Ponte não iniciou: ${output}`)), 12000);
      child.stderr.on('data', chunk => { output += chunk; });
      child.stdout.on('data', chunk => {
        output += chunk;
        const match = output.match(/http:\/\/127\.0\.0\.1:\d+/);
        if (match) { clearTimeout(timeout); resolve(match[0]); }
      });
      child.once('close', code => { clearTimeout(timeout); reject(new Error(`Ponte encerrou com ${code}: ${output}`)); });
    });
    assert.deepEqual(await (await fetch(`${address}/health`)).json(), { ok: true, protocol: 2 });
    assert.equal((await fetch(`${address}/v2/events`)).status, 401);
    const state = await fetch(`${address}/v2/events?session=test`, { headers });
    assert.deepEqual(await state.json(), { cursor: 0, events: [], state: 'criado' });
    assert.equal((await fetch(`${address}/v2/events?session=..%2Ftest`, { headers })).status, 400);
    assert.equal((await fetch(`${address}/v2/events`, { headers: { ...headers, Origin: 'https://example.invalid' } })).status, 403);
    const qr = await fetch(`${address}/v2/rpc`, { method: 'POST', headers, body: JSON.stringify({
      session: 'test', target: 'root', method: 'showQr', args: ['controlled-qr-test'],
    }) });
    assert.equal(qr.status, 200);
    assert.match(await qr.json(), /[█▀▄]/);
  } finally {
    if (child.exitCode === null) child.kill();
    await closed;
    await rm(cwd, { recursive: true });
  }
});
