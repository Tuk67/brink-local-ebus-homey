'use strict';
const fs = require('node:fs/promises');
const path = require('node:path');
const manifest = require('../firmware/manifest.json');
const { LegacyFirmwareClient } = require('./LegacyFirmwareClient');

async function releaseFor(family) {
  const release = Object.hasOwn(manifest, family) && manifest[family];
  if (!['Excellent300', 'Excellent400'].includes(family) || !release || release.family !== family || release.file !== family.toLowerCase() + '.bin')
    throw new Error('firmware_unavailable');
  const image = await fs.readFile(path.join(__dirname, '../firmware', release.file));
  LegacyFirmwareClient.validateImage(image, release);
  if (!release.version || !image.includes(Buffer.from(release.version + '\0')))
    throw new Error('firmware_integrity_failed');
  return { ...release, image };
}
module.exports = { releaseFor };
