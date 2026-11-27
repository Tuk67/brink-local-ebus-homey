# Brink Homey app

Homey Apps SDK v3, local Homey Pro integration for Renovent Excellent300/400.
See [installation](../docs/HOMEY_INSTALLATION.md) and
[release scope](../docs/RELEASE_HOMEY_0.5.2.md).

Development: `npm ci`, `npm test`, `npm run validate`.
Before packaging, obtain the pinned Excellent400 release artifact and place it
at `firmware/excellent400.bin`, then run `npm run check:firmware`. Binaries are
release assets, not committed source. The 300 automatic installer is disabled.

Do not place credentials, installation addresses or maintenance/test APIs in a
published package. Homey creates and retains pairing credentials at runtime.
