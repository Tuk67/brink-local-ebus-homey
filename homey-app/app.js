'use strict';

const Homey = require('homey');
const { FirmwareInstaller } = require('./lib/FirmwareInstaller');
const { BrinkClient } = require('./lib/BrinkClient');
const { LegacyFirmwareClient } = require('./lib/LegacyFirmwareClient');
const { releaseFor } = require('./lib/firmwareRelease');

module.exports = class Brink400App extends Homey.App {
  async onInit() {
    this.adapterDiscovery = this.homey.discovery.getStrategy('brink-adapters');
    this.adapterDiscovery.on('result', () => {});
    this.firmwareInstaller = new FirmwareInstaller({
      settings: this.homey.settings,
      legacyClient: host => new LegacyFirmwareClient({ host }),
      semanticClient: host => new BrinkClient({ host }),
      releaseFor,
      devices: () => this.homey.drivers.getDriver('brink400').getDevices(),
    });
    this.log('Brink 400 Local initialized');
  }
};
