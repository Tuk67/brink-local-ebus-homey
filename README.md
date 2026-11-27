# Local Brink eBUS adapter and Homey integration

Installation: [user guide](docs/HOMEY_INSTALLATION.md).
Current release candidate: **Homey 0.5.2**, with guided stock-firmware installation
for Excellent400 and support for already configured Excellent300 adapters.
See [release notes and limitations](docs/RELEASE_HOMEY_0.5.2.md).
App Store certification has not yet been completed.



Community preview for fully local control and monitoring of Brink Excellent ventilation
units using the ESP32-C3 Wi-Fi eBUS adapter. No Brink Home eModule, cloud service,
Home Assistant or separate `ebusd` process is required.

The current implementation has been tested on:

- Brink Excellent 400 (`0x7c`)
- Brink Excellent 300 (`0x3c`)
- ESP32-C3 eBUS Wi-Fi adapter hardware supported by
  [`esp-arduino-ebus`](https://github.com/danielkucera/esp-arduino-ebus)
- Homey Pro with Apps SDK v3

Both Excellent models have been tested in a real installation. The stock
v7.1.1-to-compact-firmware migration, retained Wi-Fi configuration and subsequent
power-cycle persistence have been demonstrated on Excellent400. First-time installation and new-device pairing through the phone UI passed on
27 November using a separate private test app and the existing 400 adapter.
The original production device and Flows were preserved; see the
[release notes](docs/RELEASE_HOMEY_0.5.2.md).

## What is new in the current release

- Separate firmware builds for Excellent 300 (`0x3c`) and 400 (`0x7c`).
- Four explicit fan-mode buttons in Homey. The unreliable enum picker was
  removed, so opening the device controls cannot accidentally select Holiday.
- After a successful fan-mode or profile write, firmware schedules three
  measured inlet-flow reads at approximately +5, +15 and +25 seconds. Homey
  temporarily polls the local cache so the physical airflow change appears
  sooner. Failed eBUS measurements are not automatically retried.
- Existing authenticated, allowlisted writes and forced readback remain in use.

See [the release notes](docs/RELEASE_v8.0-brink-standalone.9-secure-semantic-api.md)
for the validation scope and known limits.

## Repository layout

- `include/`, `src/`, `static/`: ESP firmware, based on `esp-arduino-ebus`
- `lib/ebus-brinkfix/`: vendored modified eBUS stack; GPLv3 license included
- `test/`: firmware policy and API tests
- `homey-app/`: Homey SDK v3 app, capabilities, Flow cards and tests
- `docs/`: API, architecture and safety notes

## Firmware targets

Two explicit PlatformIO environments prevent accidentally addressing the wrong
Brink family:

```text
esp32-c3-brink-semantic       -> Excellent 400, slave 0x7c
esp32-c3-brink-semantic-300   -> Excellent 300, slave 0x3c
```

Build one target at a time:

```bash
pio run -e esp32-c3-brink-semantic
pio run -e esp32-c3-brink-semantic-300
```

The firmware exposes a cached semantic HTTP API. HTTP status reads do not cause
eBUS traffic. Writes are allowlisted, bounded, authenticated and never blindly
retried. See [docs/semantic-api.md](docs/semantic-api.md).

> **Hardware warning:** only use supported eBUS adapter hardware. Do not power
> the board through the eBUS terminals from an external supply; that can damage
> the transmit circuit.

## Homey development setup

1. Reserve the adapter IPv4 address in your router. No source-code edits are needed.
2. Flash the matching 300 or 400 firmware image.
3. Reboot the adapter to open its five-minute initial pairing window.
4. Install the development app and enter the model and IP address when adding a device.

```bash
cd homey-app
npm ci
npm test
npm run validate
npx homey app run
```

Homey creates a random 256-bit bearer token during pairing. The ESP stores only
its SHA-256 hash. A write consists of one POST followed by read-only command
status polling and a targeted cache refresh.

## Current Homey surface

- fan mode and physical bypass state
- inside/outside temperature
- inlet and exhaust airflow
- filter notification
- profile 0-3 airflow settings (profile 0 is read-only)
- bypass temperature and hysteresis
- Flow triggers for changed mode, bypass and outside temperature
- Flow conditions for mode, bypass and temperature relationships
- Flow actions for mode, profile airflow and bypass settings

## Project status and feedback

This has been tested on two installed units, but Brink firmware revisions and
accessories vary. Start with monitoring, confirm the reported slave/family, and
make reversible configuration changes only. Please use
[GitHub Issues](https://github.com/Tuk67/brink-local-ebus-homey/issues) for
hardware details, test results and reproducible problems. Contributions are
welcome; keep the Excellent 300 and 400 targets explicit and preserve the
authenticated, bounded, no-blind-write-retry policy.

## Provenance and licensing

The firmware history is based on Daniel Kucera's
[`esp-arduino-ebus`](https://github.com/danielkucera/esp-arduino-ebus). The
modified eBUS library originated from
[`yuhu-/ebus`](https://github.com/yuhu-/ebus) and is included under GPLv3 in
`lib/ebus-brinkfix/LICENSE`.

Upstream added GPLv3 text and GPL-3.0-or-later source headers in November 2026.
The license text and provenance are included in [NOTICE.md](NOTICE.md). Firmware
binary releases are accompanied by the corresponding source and build settings.

Brink is a trademark of its respective owner. This is an independent community
project and is not affiliated with Brink Climate Systems.
