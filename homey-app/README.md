# Brink Excellent Local Homey app

Experimental Homey Apps SDK v3 app for secured Excellent300 and Excellent400
adapters. The app talks only to the semantic HTTP cache/API; it never sends raw
eBUS telegrams.

Pairing currently probes only the explicit development targets in `targets.js`.
The checked-in entries use reserved documentation addresses and must be changed
for a test installation. Pairing requires the firmware-reported slave/family
combination to match: `3c` for the
Excellent300 and `7c` for the Excellent400. Pairing then checks the five-minute
initial window. Homey generates and stores the 256-bit bearer token before the
device is added, and sends it only from `device.onInit`. Cancelling the list
view therefore does not consume the adapter pairing window.

Writes are exactly one HTTP POST attempt. The app may poll the read-only command
status, but never repeats an ambiguous write. HTTP status polling does not cause
eBUS traffic because the ESP serves its local cache.

Run offline checks:

```powershell
npm install
npm run assets
npm test
npm run validate
npx homey app build
```
