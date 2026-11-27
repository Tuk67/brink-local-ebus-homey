'use strict';
const { test } = require('node:test');
const assert = require('node:assert/strict');
const crypto = require('node:crypto');
const { FirmwareInstaller } = require('../lib/FirmwareInstaller');

function fixture() {
  const image = Buffer.alloc(32); image[0] = 0xe9; image.writeUInt16LE(5, 12);
  const release = { image, family: 'Excellent400', version: 'test-release',
    sha256: crypto.createHash('sha256').update(image).digest('hex') };
  const saved = new Map(); let uploads = 0;
  const legacy = { inspect: async () => ({ version: 'v7.1.1', hardware: '7.0', pwm: 130 }),
    authenticate: async () => {}, upload: async () => { uploads++; } };
  const semantic = {
    getAdapterStatus: async () => ({ WIFI: { MAC_Address: '38:44:be:00:00:02' }, Firmware: { Version: release.version } }),
    getCapabilities: async () => ({ schema_version: 1, target_family: 'Excellent400', target_slave: '7c' }),
    getAuthStatus: async () => ({ paired: false, initial_pairing_available: true }),
  };
  const options = { settings: { get: k => saved.get(k), set: (k,v) => saved.set(k, v) },
    legacyClient: () => legacy, semanticClient: () => semantic, releaseFor: async () => release,
    devices: () => [] };
  const input = { host: '192.168.1.20', family: 'Excellent400', expectedMac: '38:44:be:00:00:02', password: 'private-password', confirmedSha256: release.sha256 };
  return { installer: new FirmwareInstaller(options), options, input, saved, legacy, semantic, uploads: () => uploads };
}

test('concurrent clicks and app restart cannot repeat the upload', async () => {
  const f = fixture();
  const results = await Promise.allSettled([f.installer.install(f.input), f.installer.install(f.input)]);
  assert.equal(results.filter(r => r.status === 'fulfilled').length, 1);
  assert.equal(f.uploads(), 1);
  const restarted = new FirmwareInstaller(f.options);
  await assert.rejects(restarted.install(f.input), /installation_pending/);
  assert.equal((await restarted.reconcile(f.input.host)).phase, 'ready_to_pair');
  assert.equal(f.uploads(), 1);
  assert.ok(!JSON.stringify([...f.saved]).includes(f.input.password));
});

test('lost upload response is persisted and recovery only reads', async () => {
  const f = fixture();
  f.legacy.upload = async () => { throw new Error('secret transport response'); };
  assert.equal((await f.installer.install(f.input)).phase, 'outcome_unknown');
  assert.ok(!JSON.stringify([...f.saved]).includes('secret'));
  assert.equal((await f.installer.reconcile(f.input.host)).phase, 'ready_to_pair');
  f.semantic.getAdapterStatus = async () => { throw new Error('offline'); };
  assert.equal((await f.installer.reconcile(f.input.host)).phase, 'verification_pending');
});

test('wrong model, changed version and already paired firmware cannot pass recovery', async () => {
  for (const kind of ['model', 'version', 'paired', 'identity']) {
    const f = fixture(); await f.installer.install(f.input);
    if (kind === 'model') f.semantic.getCapabilities = async () => ({ target_family: 'Excellent300' });
    if (kind === 'version') f.semantic.getAdapterStatus = async () => ({ WIFI: { MAC_Address: '38:44:be:00:00:02' }, Firmware: { Version: 'wrong' } });
    if (kind === 'paired') f.semantic.getAuthStatus = async () => ({ paired: true });
    if (kind === 'identity') f.semantic.getAdapterStatus = async () => ({ WIFI: { MAC_Address: '38:44:be:00:00:04' }, Firmware: { Version: 'test-release' } });
    assert.equal((await f.installer.reconcile(f.input.host)).phase, 'verification_pending');
  }
});

test('confirmation, source authentication and durable intent are required before uploading', async () => {
  for (const kind of ['confirmation', 'auth', 'storage']) {
    const f = fixture();
    if (kind === 'confirmation') f.input.confirmedSha256 = 'wrong';
    if (kind === 'auth') f.legacy.authenticate = async () => { throw new Error('bad_password'); };
    if (kind === 'storage') f.options.settings.set = () => { throw new Error('storage_failed'); };
    await assert.rejects(f.installer.install(f.input));
    assert.equal(f.uploads(), 0);
  }
});
