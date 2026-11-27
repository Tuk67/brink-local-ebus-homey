'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const { normalizeHost, prepareDevice, storedTarget } = require('../lib/pairing');
const adapter = { WIFI: { MAC_Address: '02:11:22:33:44:55' } };
const caps = { schema_version: 1, target_family: 'Excellent400', target_slave: '7c' };
function options(overrides = {}) {
  return { host: '192.168.10.40', family: 'Excellent400', devices: [],
    createClient: () => ({ getAuthStatus: async () => ({ paired: false, initial_pairing_available: true }),
      getAdapterStatus: async () => adapter, getCapabilities: async () => caps, pair: () => { throw Error('unexpected POST'); } }), ...overrides };
}
test('pairing accepts only explicit private IPv4 addresses', () => {
  for (const host of ['10.0.0.20', '172.16.5.20', '192.168.10.40']) assert.equal(normalizeHost(host), host);
  for (const host of ['', null, 'http://192.168.1.2', '192.168.1.2:80', '127.0.0.1', '8.8.8.8',
    '169.254.1.2', '192.168.1.255', '192.168.1.0', '192.168.001.2', 'adapter.local']) {
    assert.throws(() => normalizeHost(host), /invalid_address/);
  }
});
test('connection check is read-only and produces isolated tokens', async () => {
  const first = await prepareDevice(options());
  const second = await prepareDevice(options());
  assert.match(first.store.token, /^[a-f0-9]{64}$/);
  assert.notEqual(first.store.token, second.store.token);
  assert.equal(first.store.needsPairing, true);
  assert.equal(first.store.targetSlave, '7c');
  assert.equal(first.data.id, second.data.id);
  const device = { getStoreValue: key => first.store[key], getData: () => first.data };
  assert.equal(storedTarget(device).id, first.data.id);
});
test('model mismatch, malformed auth, closed window and paired adapter fail before any POST', async () => {
  const cases = [
    [{ paired: false, initial_pairing_available: true }, {...caps, target_slave: '3c'}, 'wrong_model'],
    [{ paired: false, initial_pairing_available: true }, {...caps, schema_version: 2}, 'wrong_model'],
    [{}, caps, 'invalid_adapter'],
    [{ paired: true, initial_pairing_available: false }, caps, 'already_paired'],
    [{ paired: false, initial_pairing_available: false }, caps, 'pairing_closed'],
  ];
  for (const [auth, capabilities, expected] of cases) {
    await assert.rejects(prepareDevice(options({ createClient: () => ({
      getAdapterStatus: async () => adapter, getAuthStatus: async () => auth, getCapabilities: async () => capabilities,
      pair: () => { throw Error('unexpected POST'); },
    }) })), new RegExp(expected));
  }
  await assert.rejects(prepareDevice(options({family: 'Flair400'})), /wrong_model/);
});
test('duplicate adapter fails before network access; legacy target remains unchanged', async () => {
  await assert.rejects(prepareDevice(options({ devices: [{getStoreValue: () => '192.168.10.40'}],
    createClient: () => { throw Error('unexpected network access'); } })), /already_added/);
  const legacy = { id: 'original-device-id', host: '192.168.10.40' };
  assert.equal(storedTarget({getStoreValue: () => undefined}, legacy), legacy);
});
test('two pairing sessions keep candidates separate; a failed recheck clears the old candidate', async () => {
  const posted = [];
  class Client {
    constructor({host}) { this.host = host; }
    async getAuthStatus() { return { paired: false, initial_pairing_available: true }; }
    async getCapabilities() { return caps; }
    async getAdapterStatus() { return adapter; }
    async pair() { posted.push(this.host); }
  }
  const context = { module: { exports: {} }, require: name => {
    if (name === 'homey') return {Driver: class {}};
    if (name.endsWith('/BrinkClient')) return {BrinkClient: Client};
    return require(path.resolve(__dirname, '../drivers/brink400', name));
  }};
  vm.runInNewContext(fs.readFileSync(path.join(__dirname, '../drivers/brink400/driver.js'), 'utf8'), context);
  const driver = new context.module.exports();
  driver.homey = { __: key => key }; driver.getDevices = () => [];
  const session = () => ({ handlers: {}, setHandler(key, fn) { this.handlers[key] = fn; } });
  const a = session(), b = session(); await driver.onPair(a); await driver.onPair(b);
  await a.handlers.configure_adapter({host:'192.168.10.40', family:'Excellent400'});
  await b.handlers.configure_adapter({host:'192.168.10.41', family:'Excellent400'});
  assert.equal((await a.handlers.list_devices())[0].store.host, '192.168.10.40');
  assert.equal((await b.handlers.list_devices())[0].store.host, '192.168.10.41');
  assert.equal(posted.length, 0);
  await assert.rejects(a.handlers.configure_adapter({host:'invalid', family:'Excellent400'}));
  await assert.rejects(a.handlers.list_devices(), /configure_first/);
});

test('existing private-installation identity survives migration without recreating its device', () => {
  const store = { host: '192.168.10.40', targetFamily: 'Excellent400', targetSlave: '7c' };
  const device = { getStoreValue: key => store[key], getData: () => ({ id: 'original-private-id' }) };
  assert.deepEqual(storedTarget(device), { host: store.host, family: 'Excellent400', slave: '7c', id: 'original-private-id' });
  store.targetSlave = '3c';
  assert.throws(() => storedTarget(device), /wrong_model/);
});
