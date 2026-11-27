'use strict';

const Homey = require('homey');
const { BrinkClient } = require('../../lib/BrinkClient');
const { prepareDevice } = require('../../lib/pairing');
const { LegacyFirmwareClient } = require('../../lib/LegacyFirmwareClient');
const { discoverAdapters } = require('../../lib/adapterDiscovery');
const { resolveAdapterIdentity } = require('../../lib/adapterIdentityLookup');

module.exports = class Brink400Driver extends Homey.Driver {
  async onInit() {
    this.bypassChangedTrigger = this.homey.flow.getDeviceTriggerCard('bypass_changed');
    this.fanModeChangedTrigger = this.homey.flow.getDeviceTriggerCard('fan_mode_changed');
    this.outsideTemperatureChangedTrigger =
      this.homey.flow.getDeviceTriggerCard('outside_temperature_changed');

    this.homey.flow.getConditionCard('bypass_is_open')
      .registerRunListener(({ device }) => device.isBypassOpen());
    this.homey.flow.getConditionCard('fan_mode_is')
      .registerRunListener(({ device, mode }) => device.getCapabilityValue('brink_fan_mode') === mode);
    this.homey.flow.getConditionCard('inside_temperature_above')
      .registerRunListener(({ device, temperature }) => device.isInsideAbove(temperature));
    this.homey.flow.getConditionCard('outside_temperature_above')
      .registerRunListener(({ device, temperature }) => device.isOutsideAbove(temperature));
    this.homey.flow.getConditionCard('outside_cooler_than_inside')
      .registerRunListener(({ device, difference }) => device.isOutsideCoolerThanInside(difference));

    this.homey.flow.getActionCard('set_fan_mode')
      .registerRunListener(({ device, mode }) => device.setFanMode(mode));
    this.homey.flow.getActionCard('set_profile_flow')
      .registerRunListener(({ device, profile, flow }) => device.setProfileFlow(profile, flow));
    this.homey.flow.getActionCard('set_bypass_mode')
      .registerRunListener(({ device, mode }) => device.setBypassMode(mode));
    this.homey.flow.getActionCard('set_bypass_temperature')
      .registerRunListener(({ device, temperature }) => device.setBypassTemperature(temperature));
    this.homey.flow.getActionCard('set_bypass_hysteresis')
      .registerRunListener(({ device, hysteresis }) => device.setBypassHysteresis(hysteresis));
  }

  async onRepair(session, device) {
    session.setHandler('repair_details', async () => ({host: device.getStoreValue('host')}));
    session.setHandler('connection_state', async () => device.getConnectionState());
    session.setHandler('connection_enabled', async input => device.setConnectionEnabled(input && input.enabled));
    session.setHandler('repair_address', async (input) => {
      const host = input && input.host;
      if (this.getDevices().some(other => other !== device && other.getStoreValue('host') === host)) {
        throw new Error(this.homey.__('pair.errors.already_added'));
      }
      try { return await device.repairAddress(host); }
      catch (error) {
        const known = ['invalid_address', 'wrong_model', 'invalid_adapter', 'identity_missing',
          'identity_mismatch', 'credential_missing'];
        throw new Error(this.homey.__(`repair.errors.${known.includes(error.message) ? error.message : 'failed'}`));
      }
    });
  }

  async onPair(session) {
    // State belongs to this pairing session; two open sessions cannot share a token.
    let candidate = null;
    let firmwarePrepared = null;
    const installationError = error => new Error(this.homey.__(`install.errors.${[
      'firmware_unavailable', 'adapter_password_invalid', 'already_added',
      'installation_pending', 'confirmation_required', 'identity_missing',
    ].includes(error.message) ? error.message : 'failed'}`));
    const discoveredIdentity = host => resolveAdapterIdentity(this.homey, host);
    session.setHandler('firmware_prepare', async input => {
      firmwarePrepared = null;
      try {
        firmwarePrepared = await this.homey.app.firmwareInstaller.inspect({
          host: input?.host, family: input?.family, password: input?.password,
          expectedMac: await discoveredIdentity(input?.host),
        });
        return firmwarePrepared;
      } catch (error) { throw installationError(error); }
    });
    session.setHandler('firmware_install', async input => {
      try {
        const mac = await discoveredIdentity(input?.host);
        if (!firmwarePrepared || firmwarePrepared.host !== input?.host ||
            firmwarePrepared.family !== input?.family || firmwarePrepared.sha256 !== input?.sha256 ||
            firmwarePrepared.mac !== mac)
          throw new Error('confirmation_required');
        firmwarePrepared = null;
        return await this.homey.app.firmwareInstaller.install({
          host: input?.host, family: input?.family, password: input?.password,
          confirmedSha256: input?.sha256, expectedMac: mac,
        });
      } catch (error) { throw installationError(error); }
    });
    session.setHandler('firmware_state', async input => {
      try {
        const installer = this.homey.app.firmwareInstaller;
        return installer.state(input?.host) ? await installer.reconcile(input.host) : null;
      } catch (error) { throw installationError(error); }
    });
    session.setHandler('discover_adapters', async () => discoverAdapters({
      results: this.homey.discovery.getStrategy('brink-adapters').getDiscoveryResults(),
      devices: this.getDevices(),
      semanticClient: host => new BrinkClient({ host, timeoutMs: 2000 }),
      legacyClient: host => new LegacyFirmwareClient({ host, timeoutMs: 2000 }),
    }));
    session.setHandler('configure_adapter', async (input) => {
      candidate = null;
      try {
        candidate = await prepareDevice({
          host: input && input.host, family: input && input.family,
          devices: this.getDevices(),
          createClient: (host) => new BrinkClient({ host }),
        });
      } catch (error) {
        const known = ['invalid_address', 'wrong_model', 'already_added', 'invalid_adapter',
          'already_paired', 'pairing_closed'];
        throw new Error(this.homey.__(`pair.errors.${known.includes(error.message) ? error.message : 'unreachable'}`));
      }
      return true;
    });
    session.setHandler('list_devices', async () => {
      if (!candidate) throw new Error(this.homey.__('pair.errors.configure_first'));
      if (this.getDevices().some(device => device.getStoreValue('host') === candidate.store.host)) {
        throw new Error(this.homey.__('pair.errors.already_added'));
      }
      return [candidate];
    });
  }
};
