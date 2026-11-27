'use strict';
const { test } = require('node:test');
const assert = require('node:assert/strict');
const { discoverAdapters } = require('../lib/adapterDiscovery');

test('discovery excludes stale, unrelated, paired and identity-mismatched devices', async () => {
  const now = Date.now();
  const results = {};
  for (let i = 1; i <= 5; i++) results[i] = { address: `192.168.1.${i}`, mac: `38:44:be:00:00:0${i * 2}`, lastSeen: new Date(now - (i === 5 ? 130000 : 1000)) };
  const found = await discoverAdapters({ results, devices: [], now,
    semanticClient: host => ({
      getAdapterStatus: async () => ({ WIFI: { MAC_Address: host.endsWith('.2') ? '38:44:be:00:00:08' : results[host.split('.').at(-1)].mac } }),
      getCapabilities: async () => ({ schema_version: 1, target_family: 'Excellent400', target_slave: '7c' }),
      getAuthStatus: async () => ({ paired: !host.endsWith('.1'), initial_pairing_available: true }),
    }), legacyClient: () => ({ inspect: async () => { throw new Error('unsupported'); } }),
  });
  assert.deepEqual(found.map(x => x.host), ['192.168.1.1']);
});

test('stock candidates require the exact supported firmware probe', async () => {
  const now = Date.now();
  const common = { results: { one: { address: '192.168.1.20', mac: '38:44:be:00:00:02', lastSeen: new Date(now) } }, devices: [], now,
    semanticClient: () => ({ getAdapterStatus: async () => { throw new Error('stock'); }, getCapabilities: async () => null, getAuthStatus: async () => null }),
    legacyClient: () => ({ inspect: async () => ({ version: 'v7.1.1' }) }),
  };
  assert.equal((await discoverAdapters(common))[0].kind, 'stock');
  common.legacyClient = () => ({ inspect: async () => { throw new Error('unknown'); } });
  assert.deepEqual(await discoverAdapters(common), []);
});
