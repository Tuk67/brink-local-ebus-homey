'use strict';
const { test } = require('node:test');
const assert = require('node:assert/strict');
const { resolveAdapterIdentity } = require('../lib/adapterIdentityLookup');

test('fresh ARP lookup validates the exact local host and normalizes MAC', async () => {
  const calls = [];
  const homey = { arp: { getMAC: async host => { calls.push(host); return '38:44:BE:00:00:02'; } } };
  assert.equal(await resolveAdapterIdentity(homey, ' 192.168.1.20 '), '38:44:be:00:00:02');
  await assert.rejects(resolveAdapterIdentity(homey, '8.8.8.8'), /invalid_address/);
  assert.deepEqual(calls, ['192.168.1.20']);
});

test('failed or invalid fresh ARP never substitutes cached identity', async () => {
  for (const getMAC of [async () => { throw Error('offline'); }, async () => '00:00:00:00:00:00']) {
    const homey = { arp: { getMAC }, discovery: { getStrategy: () => { throw Error('Unexpected fallback'); } } };
    await assert.rejects(resolveAdapterIdentity(homey, '192.168.1.20'), /identity_missing/);
  }
});
