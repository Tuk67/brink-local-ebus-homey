# Notices

## Firmware

The firmware is derived from
[`danielkucera/esp-arduino-ebus`](https://github.com/danielkucera/esp-arduino-ebus)
and retains its Git history in this repository. That upstream URL now redirects
to [`esp-ebus/esp-ebus-firmware`](https://github.com/esp-ebus/esp-ebus-firmware).
Upstream added a GPLv3 license and `GPL-3.0-or-later` source headers on
1 November 2026 in commit
[`bd88107d1e4940cee3282eb0aa887c4dd2fcc51b`](https://github.com/esp-ebus/esp-ebus-firmware/commit/bd88107d1e4940cee3282eb0aa887c4dd2fcc51b).
Verified on 26 November 2026; the earlier snapshot's missing-license note is
superseded by this upstream evidence. The unmodified upstream license text is
included at `licenses/upstream-firmware-GPL-3.0.txt`.

Firmware binary releases must include access to their corresponding source,
build configuration and these notices. This notice does not assign a blanket
license to the separate Homey application or third-party assets.

## eBUS library

`lib/ebus-brinkfix` is a modified, vendored copy of
[`yuhu-/ebus`](https://github.com/yuhu-/ebus). Its GNU GPL version 3 license is
included at `lib/ebus-brinkfix/LICENSE`.

## Homey app

The `homey-app` directory is shared as experimental source for testing and
collaboration. It is not an official Homey App Store package and carries no
warranty.
