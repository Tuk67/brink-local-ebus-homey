'use strict';

const assert = require('node:assert/strict');
const http = require('node:http');
const test = require('node:test');
const { BrinkClient, BrinkHttpError } = require('../lib/BrinkClient');

async function withServer(handler, run) {
  const server = http.createServer(handler);
  await new Promise((resolve) => server.listen(0, '127.0.0.1', resolve));
  try {
    await run(server.address().port);
  } finally {
    await new Promise((resolve) => server.close(resolve));
  }
}

test('pair sends the client token once and does not authenticate bootstrap', async () => {
  const token = 'a'.repeat(64);
  let calls = 0;
  await withServer((req, res) => {
    calls += 1;
    let body = '';
    req.on('data', (chunk) => { body += chunk; });
    req.on('end', () => {
      assert.equal(req.url, '/api/v1/brink/pair');
      assert.equal(req.headers.authorization, undefined);
      assert.deepEqual(JSON.parse(body), { token });
      res.writeHead(201, { 'Content-Type': 'application/json' });
      res.end('{"paired":true}');
    });
  }, async (port) => {
    const client = new BrinkClient({ host: '127.0.0.1', port });
    assert.deepEqual(await client.pair(token), { paired: true });
  });
  assert.equal(calls, 1);
});

test('semantic POST uses bearer and is never retried after HTTP failure', async () => {
  const token = 'b'.repeat(64);
  let calls = 0;
  await withServer((req, res) => {
    calls += 1;
    assert.equal(req.headers.authorization, `Bearer ${token}`);
    res.writeHead(500, { 'Content-Type': 'application/json' });
    res.end('{"error":"failed"}');
  }, async (port) => {
    const client = new BrinkClient({ host: '127.0.0.1', port, token });
    await assert.rejects(
      client.post('/api/v1/brink/mode', { mode: 'normal' }),
      (error) => error instanceof BrinkHttpError && error.statusCode === 500,
    );
  });
  assert.equal(calls, 1);
});

test('status reads never include the bearer token', async () => {
  await withServer((req, res) => {
    assert.equal(req.headers.authorization, undefined);
    res.writeHead(200, { 'Content-Type': 'application/json' });
    res.end('{"schema_version":1,"ready":true}');
  }, async (port) => {
    const client = new BrinkClient({ host: '127.0.0.1', port, token: 'c'.repeat(64) });
    assert.equal((await client.getStatus()).schema_version, 1);
  });
});
