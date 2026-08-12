'use strict';

const crypto = require('node:crypto');
const Homey = require('homey');
const { BrinkClient } = require('../../lib/BrinkClient');
const { TARGETS } = require('./targets');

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

  async onPairListDevices() {
    const pairedIds = new Set(this.getDevices().map((device) => device.getData().id));
    const devices = [];

    for (const target of TARGETS) {
      if (pairedIds.has(target.id)) continue;
      try {
        const client = new BrinkClient({ host: target.host });
        const [auth, capabilities] = await Promise.all([
          client.getAuthStatus(),
          client.getCapabilities(),
        ]);
        if (!auth || auth.paired || !auth.initial_pairing_available) continue;
        if (!capabilities || capabilities.schema_version !== 1 ||
            capabilities.target_slave !== target.slave ||
            capabilities.target_family !== target.family) continue;

        // Homey stores the client-generated token only after Add Device. Merely
        // opening or cancelling this list cannot pair either adapter.
        const token = crypto.randomBytes(32).toString('hex');
        devices.push({
          name: target.name,
          data: { id: target.id },
          store: {
            host: target.host,
            targetSlave: target.slave,
            targetFamily: target.family,
            token,
            needsPairing: true,
          },
          settings: { poll_interval_seconds: 15 },
        });
      } catch (error) {
        this.log(`${target.name} niet beschikbaar voor pairing: ${error.message}`);
      }
    }

    if (devices.length === 0) {
      throw new Error('Geen ongekoppelde Brink-adapter met een passend 3c/7c-doel gevonden.');
    }
    return devices;
  }
};
