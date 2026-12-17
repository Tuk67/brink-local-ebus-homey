'use strict';
const { test } = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');

test('installation confirmation belongs to the pairing session and discovered MAC', async () => {
  const context = { module: { exports: {} }, require: name => name === 'homey'
    ? { Driver: class {} } : require(path.resolve(__dirname, '../drivers/brink400', name)) };
  vm.runInNewContext(fs.readFileSync(path.join(__dirname, '../drivers/brink400/driver.js'), 'utf8'), context);
  const driver = new context.module.exports(); let uploads = 0;
  const result = { address: '192.168.1.20', mac: '38:44:be:00:00:02', lastSeen: new Date() };
  driver.getDevices = () => [];
  driver.homey = { __: key => key,
    discovery: { getStrategy: () => ({ getDiscoveryResults: () => ({ result }) }) },
    app: { firmwareInstaller: {
      inspect: async input => ({ host: input.host, family: input.family, mac: input.expectedMac, sha256: 'digest' }),
      install: async () => { uploads++; },
    } },
  };
  const session = () => ({ handlers: {}, setHandler(key, fn) { this.handlers[key] = fn; } });
  const a = session(), b = session(); await driver.onPair(a); await driver.onPair(b);
  const input = { host: result.address, family: 'Excellent400', password: 'private', sha256: 'digest' };
  await a.handlers.firmware_prepare(input);
  await assert.rejects(b.handlers.firmware_install(input), /confirmation_required/);
  result.mac = '38:44:be:00:00:04';
  await assert.rejects(a.handlers.firmware_install(input), /confirmation_required/);
  assert.equal(uploads, 0);
  await a.handlers.firmware_prepare(input);
  await a.handlers.firmware_install(input);
  await assert.rejects(a.handlers.firmware_install(input), /confirmation_required/);
  assert.equal(uploads, 1);
});

for (const family of ['Excellent300', 'Excellent400']) {
  test('pinned installation package for ' + family, async () => {
    const {releaseFor} = require('../lib/firmwareRelease');
    const file = family.toLowerCase() + '.bin';
    const entry = require('../firmware/manifest.json')[family];
    assert.equal(entry.file, file);
    assert.equal(entry.family, family);
    assert.equal(entry.version.endsWith('-300'), family === 'Excellent300');
    if (!fs.existsSync(path.join(__dirname, '../firmware', file))) {
      await assert.rejects(releaseFor(family), {code:'ENOENT'});
      return;
    }
    const release = await releaseFor(family);
    assert.equal(release.family, family);
    assert.ok(release.image.length <= 0x140000);
    assert.ok(release.image.includes(Buffer.from(entry.version + '\0')));
  });
}
test('unknown models are blocked', async () => {
  const {releaseFor} = require('../lib/firmwareRelease');
  for (const name of ['', 'Excellent500', '__proto__'])
    await assert.rejects(releaseFor(name), /firmware_unavailable/);
});
