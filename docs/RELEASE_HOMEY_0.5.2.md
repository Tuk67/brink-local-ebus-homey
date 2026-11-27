# Homey 0.5.2 release candidate

Local Homey Pro integration for Brink Renovent Excellent300 and Excellent400.
This is an independent eBUS integration, separate from the Brink Home portal and
eModule. App Store certification is pending.

## Changes

- Guided Excellent400 installation from stock v7.1.1 on ESP32-C3 adapter HW7.0.
- Preserved Wi-Fi/PWM configuration and original stock OTA partition layout.
- Correct OTA boot confirmation, so installed firmware survives a hardware reset.
- Secure first pairing, model/MAC checks, address repair and reversible control
  disconnection on supporting firmware. Existing Homey identities are retained.
- Persistent installation state; an uncertain upload is never automatically repeated.
- MAC discovery plus a fresh address-to-MAC check before upload.
- EN/NL setup screens and corrected visibility of inactive controls.

## Verification already completed

Both firmware variants build and fit the original OTA slots. The 400 installation
and new-device pairing were completed through the phone UI, followed by a hardware
reset and authenticated verification. The original devices and eleven existing
Flows were preserved. The owner subsequently confirmed normal operation after
reconnecting the adapter to the ventilation unit; no additional runtime test was
requested or performed. 55 app tests, 33 firmware policy tests and publish-level
package validation passed during preparation.

Automatic stock migration for Excellent300 is not enabled. The corrected screen
visibility has not yet received a second phone visual review. Interrupted-upload
recovery fails closed; automatic recovery after an IP change during installation
is not claimed. Reserve the adapter address before starting installation.

## Firmware artifact

Excellent400 version: `v8.0-brink-standalone.11-onboard2`.
Image: 1,310,128 bytes; stock slot capacity 1,310,720 bytes.
SHA256: `60c4621305fd0b32cedaad692ec07388ac143e4654c38e095b20805f408f3896`.
The margin is only592bytes; CI rejects oversized future builds. This is the exact
image used by the demonstrated phone installation. The version suffix is retained
to preserve artifact identity rather than renaming an untested rebuild.

Compact builds disable enterprise Wi-Fi, outbound HTTPS and MQTT TLS. The local
Homey connection remains available. Firmware binaries are release artifacts,
not committed Git files; copy the matching `excellent400.bin` into
`homey-app/firmware/` and run `npm run check:firmware` before packaging. The pinned
manifest rejects a different image. Source builds are not claimed byte-identical
across build directories; the published artifact hash is authoritative.

See HOMEY_INSTALLATION.md for setup and NOTICE.md for upstream and eBUS licenses.
