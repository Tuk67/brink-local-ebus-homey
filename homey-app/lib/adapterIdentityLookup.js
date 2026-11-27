'use strict';
const { normalizeHost, adapterIdentity } = require('./pairing');

async function resolveAdapterIdentity(homey, input) {
  const host = normalizeHost(input);
  if (homey.arp && typeof homey.arp.getMAC === 'function') {
    // Resolve the exact address again before confirmation and before upload.
    // A failed fresh lookup must not fall back to a stale discovery identity.
    try {
      return adapterIdentity({ WIFI: { MAC_Address: await homey.arp.getMAC(host) } });
    } catch (_) { throw new Error('identity_missing'); }
  }
  const matches = Object.values(homey.discovery.getStrategy('brink-adapters').getDiscoveryResults())
    .filter(result => result.address === host && Date.now() - new Date(result.lastSeen).getTime() >= 0 &&
      Date.now() - new Date(result.lastSeen).getTime() <= 120000);
  if (matches.length !== 1) throw new Error('identity_missing');
  return adapterIdentity({ WIFI: { MAC_Address: matches[0].mac || matches[0].id } });
}
module.exports = { resolveAdapterIdentity };
