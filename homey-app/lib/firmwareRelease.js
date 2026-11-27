'use strict';
const fs = require('node:fs/promises');
const path = require('node:path');
const manifest = require('../firmware/manifest.json');
const { LegacyFirmwareClient } = require('./LegacyFirmwareClient');

async function releaseFor(family) {
  const release = Object.hasOwn(manifest, family) && manifest[family];
  if (!release || release.family !== family || !/^excellent(300|400)\.bin$/.test(release.file))
    throw new Error('firmware_unavailable');
  const image = await fs.readFile(path.join(__dirname, '../firmware', release.file));
  LegacyFirmwareClient.validateImage(image, release);
  return { ...release, image };
}
module.exports = { releaseFor };
