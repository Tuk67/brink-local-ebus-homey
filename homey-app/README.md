# Brink Homey app

Homey Apps SDK v3, local Homey Pro integration for Renovent Excellent300/400.
See [installation](../docs/HOMEY_INSTALLATION.md) and
[release scope](../docs/RELEASE_HOMEY_0.5.3.md).

Development: `npm ci`, `npm test`, `npm run validate`.
Before packaging, place the pinned release artifacts in `firmware/excellent300.bin` and `firmware/excellent400.bin`. Run `npm run check:firmware` to verify both against the manifest.

Do not place credentials, installation addresses or maintenance/test APIs in a
published package. Homey creates and retains pairing credentials at runtime.
