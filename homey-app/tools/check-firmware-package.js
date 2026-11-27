'use strict';
const { releaseFor } = require('../lib/firmwareRelease');
const manifest = require('../firmware/manifest.json');
(async () => {
  for (const family of Object.keys(manifest)) {
    const release = await releaseFor(family);
    console.log(`${family}: ${release.version}, ${release.image.length} bytes, SHA256 ${release.sha256}`);
  }
})().catch(error => { console.error(error.message); process.exitCode = 1; });
