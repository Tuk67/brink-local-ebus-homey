'use strict';

const { normalizeHost, validateTarget, adapterIdentity } = require('./pairing');
const { LegacyFirmwareClient } = require('./LegacyFirmwareClient');

// One app-wide instance. Persist intent before sending bytes. A lost response or
// restarted app can only reconcile; it must never silently repeat an upload.
class FirmwareInstaller {
  constructor({ settings, legacyClient, semanticClient, releaseFor, devices }) {
    Object.assign(this, { settings, legacyClient, semanticClient, releaseFor, devices });
    this.busy = new Set();
  }

  key(host) { return `firmware-install:${host}`; }
  state(host) { return this.settings.get(this.key(normalizeHost(host))) || null; }
  save(host, state) { this.settings.set(this.key(host), state); return state; }
  guard(host) {
    if (this.devices().some(device => device.getStoreValue('host') === host))
      throw new Error('already_added');
  }

  async inspect({ host: input, family, password, expectedMac }) {
    const host = normalizeHost(input);
    const mac = adapterIdentity({ WIFI: { MAC_Address: expectedMac } });
    this.guard(host);
    const release = await this.releaseFor(family);
    LegacyFirmwareClient.validateImage(release.image, release);
    if (release.family !== family) throw new Error('wrong_model');
    const client = this.legacyClient(host);
    const source = await client.inspect();
    await client.authenticate(password);
    return { host, family, mac, source, version: release.version, sha256: release.sha256 };
  }

  async install({ host: input, family, password, confirmedSha256, expectedMac }) {
    const host = normalizeHost(input);
    if (this.busy.has(host) || this.state(host)) throw new Error('installation_pending');
    this.busy.add(host);
    try {
      const inspected = await this.inspect({ host, family, password, expectedMac });
      if (confirmedSha256 !== inspected.sha256) throw new Error('confirmation_required');
      const release = await this.releaseFor(family);
      if (release.sha256 !== inspected.sha256 || release.family !== family ||
          release.version !== inspected.version) throw new Error('firmware_changed');
      this.guard(host);
      // Do not persist passwords, images, raw responses or exception messages.
      this.save(host, { host, family, mac: inspected.mac, version: release.version, sha256: release.sha256,
        phase: 'upload_started', startedAt: new Date().toISOString() });
      try {
        await this.legacyClient(host).upload({ image: release.image, release,
          password, expected: inspected.source });
        this.save(host, { ...this.state(host), phase: 'waiting_for_restart' });
      } catch (_) {
        this.save(host, { ...this.state(host), phase: 'outcome_unknown' });
      }
      return this.state(host);
    } finally {
      this.busy.delete(host);
    }
  }

  async reconcile(input) {
    const host = normalizeHost(input);
    if (this.busy.has(host)) return this.state(host);
    const state = this.state(host);
    if (!state) throw new Error('installation_missing');
    const client = this.semanticClient(host);
    try {
      const [status, capabilities, auth] = await Promise.all([
        client.getAdapterStatus(), client.getCapabilities(), client.getAuthStatus(),
      ]);
      validateTarget(capabilities, state.family);
      const mac = adapterIdentity(status);
      if (status.Firmware?.Version !== state.version) throw new Error('firmware_mismatch');
      if (state.mac && state.mac !== mac) throw new Error('identity_mismatch');
      if (this.devices().some(device => device.getStoreValue('adapterMac') === mac))
        throw new Error('already_added');
      if (auth?.paired !== false || auth.initial_pairing_available !== true)
        throw new Error('pairing_unavailable');
      return this.save(host, { ...state, mac, phase: 'ready_to_pair' });
    } catch (_) {
      // Read-only recovery remains possible even after a previously good read.
      return this.save(host, { ...state, phase: 'verification_pending' });
    }
  }
}

module.exports = { FirmwareInstaller };
