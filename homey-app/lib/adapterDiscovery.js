'use strict';
const { normalizeHost, adapterIdentity, validateTarget } = require('./pairing');

// OUI discovery is only a candidate list, never proof that an ESP is an eBUS
// adapter. Probe supported public APIs before presenting it to the owner.
async function discoverAdapters({ results, devices, semanticClient, legacyClient, now = Date.now() }) {
  const candidates = Object.values(results).filter(result => {
    const age = now - new Date(result.lastSeen).getTime();
    return Number.isFinite(age) && age >= 0 && age <= 120000;
  }).slice(0, 32);
  const found = [];
  async function probe(result) {
    try {
      const host = normalizeHost(result.address);
      const mac = adapterIdentity({ WIFI: { MAC_Address: result.mac || result.id } });
      if (devices.some(d => d.getStoreValue('host') === host || d.getStoreValue('adapterMac') === mac)) return;
      const client = semanticClient(host);
      try {
        const [status, caps, auth] = await Promise.all([
          client.getAdapterStatus(), client.getCapabilities(), client.getAuthStatus(),
        ]);
        validateTarget(caps, caps.target_family);
        if (adapterIdentity(status) !== mac || auth?.paired !== false || auth.initial_pairing_available !== true) return;
        found.push({ host, mac, family: caps.target_family, kind: 'ready' });
      } catch (_) {
        await legacyClient(host).inspect();
        found.push({ host, mac, family: null, kind: 'stock' });
      }
    } catch (_) { /* Unrelated or unavailable LAN devices are not results. */ }
  }
  // Bound network fan-out on Homey.
  for (let i = 0; i < candidates.length; i += 4)
    await Promise.all(candidates.slice(i, i + 4).map(probe));
  return found.sort((a, b) => a.mac.localeCompare(b.mac));
}
module.exports = { discoverAdapters };
