# v8.0-brink-standalone.8-secure-semantic-api

Status: offline build accepted; not deployed.

## Changes from `.7`

- Client-generated trust-on-first-use pairing accepts a random 256-bit bearer
  token during the first five minutes of an unpaired boot and stores only its
  SHA-256 hash in the separate `brink-auth` NVS namespace.
- After pairing, token rotation requires the existing bearer token. Because
  the client generates and retains the token, a lost HTTP response cannot
  strand the adapter with an unknown credential.
- All semantic writes, HTTP OTA, config access/reset, restart, ADC mutation,
  statistics reset and command-store mutations require the bearer token.
- Legacy unauthenticated ESPOTA, MQTT command processing and Home Assistant
  discovery are disabled in this build, avoiding parallel write paths.
- Physical factory reset clears both regular configuration and the pairing
  credential.
- Bypass writes receive at most twelve read-only `BypassStatus` refreshes over
  roughly 35 seconds and stop early at terminal `Open`/`Closed`. Writes are
  still attempted exactly once and are never retried.

## API additions

- `GET /api/v1/brink/auth/status`
- `POST /api/v1/brink/pair`
- `Authorization: Bearer <token>` on every protected endpoint

Status and capabilities remain public and do not generate eBUS traffic.

## Verification

- 30 Python policy/API tests pass.
- `git diff --check` passes apart from repository line-ending notices.
- Full PlatformIO ESP-IDF 5.5.3 build passes.
- RAM: 48,300 / 327,680 bytes (14.7%).
- Flash: 1,664,066 / 1,966,080 bytes (84.6%).
- Firmware binary: 1,664,464 bytes.
- SHA-256: `ABADF92749A4BAA4BDB95E3703967E7F30F5111EFBC740C23448236BFEFFDF86`.
- Espressif checksum: `29` (valid).
- Espressif validation hash:
  `db1ab71b4fb9175d16723b284c804763f66c4c43d54d619b20a5bd196a194c7c`
  (valid).

No LAN or eBUS device was contacted during this offline gate.

## Remaining live gate

Deploy only to Excellent400 and pair immediately inside the controlled initial
window. Verify 401/no-bus behavior without a token, verify all protected
maintenance routes, and repeat only the minimal reversible semantic checks.
The board photos show no suitable pushbutton and unknown jumper J4 is not used.
Excellent300 remains out of scope.
