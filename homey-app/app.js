'use strict';

const Homey = require('homey');

module.exports = class Brink400App extends Homey.App {
  async onInit() {
    this.log('Brink 400 Local initialized');
  }
};
