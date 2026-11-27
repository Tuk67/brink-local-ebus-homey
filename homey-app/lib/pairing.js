'use strict';
const net = require('node:net');
const crypto = require('node:crypto');
const FAMILIES = Object.freeze({ Excellent300: '3c', Excellent400: '7c' });

function normalizeHost(value) {
  const host = typeof value === 'string' ? value.trim() : '';
  if (net.isIP(host) !== 4) throw new Error('invalid_address');
  const parts = host.split('.').map(Number);
  if (!(parts[0] === 10 || (parts[0] === 172 && parts[1] >= 16 && parts[1] <= 31) ||
      (parts[0] === 192 && parts[1] === 168)) || parts[3] === 0 || parts[3] === 255) {
    throw new Error('invalid_address');
  }
  return host;
}

function validateTarget(capabilities, family) {
  if (!FAMILIES[family] || !capabilities || capabilities.schema_version !== 1 ||
      capabilities.target_family !== family || capabilities.target_slave !== FAMILIES[family]) {
    throw new Error('wrong_model');
  }
}

function adapterIdentity(status) {
  const mac = status && status.WIFI && status.WIFI.MAC_Address;
  if (typeof mac !== 'string' || !/^(?:[0-9a-f]{2}:){5}[0-9a-f]{2}$/i.test(mac) ||
      /^(00:){5}00$|^(ff:){5}ff$/i.test(mac) || (parseInt(mac.slice(0, 2), 16) & 1)) {
    throw new Error('invalid_adapter');
  }
  return mac.toLowerCase();
}

async function inspectAdapter(client, family) {
  const [capabilities, status] = await Promise.all([client.getCapabilities(), client.getAdapterStatus()]);
  validateTarget(capabilities, family);
  return adapterIdentity(status);
}

async function checkRepair({host: input, family, expectedMac, createClient}) {
  const host = normalizeHost(input);
  if (!expectedMac) throw new Error('identity_missing');
  // Public reads only: never disclose the saved bearer to an unverified address.
  const client = createClient(host);
  const mac = await inspectAdapter(client, family);
  if (mac !== expectedMac) throw new Error('identity_mismatch');
  const auth = await client.getAuthStatus();
  if (!auth || (auth.paired !== true && !(auth.reconnect_supported === true && auth.disconnected === true))) throw new Error('credential_missing');
  return {host, mac, disconnected: auth.disconnected === true};
}

async function prepareDevice({ host: input, family, devices, createClient }) {
  const host = normalizeHost(input);
  if (!FAMILIES[family]) throw new Error('wrong_model');
  if (devices.some(device => device.getStoreValue('host') === host)) throw new Error('already_added');
  const client = createClient(host);
  const [auth, capabilities] = await Promise.all([client.getAuthStatus(), client.getCapabilities()]);
  validateTarget(capabilities, family);
  const mac = adapterIdentity(await client.getAdapterStatus());
  if (devices.some(device => device.getStoreValue('adapterMac') === mac)) throw new Error('already_added');
  if (!auth || typeof auth.paired !== 'boolean') throw new Error('invalid_adapter');
  if (auth.paired) throw new Error('already_paired');
  if (auth.initial_pairing_available !== true) throw new Error('pairing_closed');
  return {
    name: family === 'Excellent300' ? 'Brink Excellent 300' : 'Brink Excellent 400',
    data: { id: `brink-${family.toLowerCase()}-${mac.replaceAll(':', '')}` },
    store: { host, targetFamily: family, targetSlave: FAMILIES[family],
      pairingVersion: 2, adapterMac: mac, token: crypto.randomBytes(32).toString('hex'), needsPairing: true },
    settings: { poll_interval_seconds: 15 },
  };
}

function storedTarget(device, legacyTarget) {
  const version = device.getStoreValue('pairingVersion');
  if (!device.getStoreValue('targetFamily')) {
    // The first 400 release saved only host/token, with model and MAC in data.id.
    const id = device.getData ? device.getData().id : '';
    const match = /^brink-excellent(300|400)-([0-9a-f]{12})$/i.exec(id);
    if (!match) return legacyTarget;
    const family = `Excellent${match[1]}`;
    return {host: normalizeHost(device.getStoreValue('host')), family, slave: FAMILIES[family],
      id, expectedMac: match[2].toLowerCase().match(/../g).join(':')};
  }
  const host = normalizeHost(device.getStoreValue('host'));
  const family = device.getStoreValue('targetFamily');
  const slave = device.getStoreValue('targetSlave');
  if (!FAMILIES[family] || slave !== FAMILIES[family]) throw new Error('wrong_model');
  // The Homey identity is immutable. Earlier versions used an IP-derived ID;
  // keep that ID across address repair rather than breaking existing Flows.
  const id = device.getData().id;
  if (version === 2) {
    const mac = adapterIdentity({WIFI: {MAC_Address: device.getStoreValue('adapterMac')}});
    if (id !== `brink-${family.toLowerCase()}-${mac.replaceAll(':', '')}`) throw new Error('identity_mismatch');
  }
  return { host, family, slave, id };
}
module.exports = { normalizeHost, validateTarget, prepareDevice, storedTarget, adapterIdentity, inspectAdapter, checkRepair };
