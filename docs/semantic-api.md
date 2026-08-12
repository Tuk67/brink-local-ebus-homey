# Secured Brink semantic API

The ESP owns the raw eBUS details. Homey consumes only semantic JSON values and
actions; it never constructs raw telegrams.

## Read endpoints

- `GET /api/v1/brink/status`: one cached snapshot with values and `_age_ms`
  fields. This request itself does not generate eBUS traffic.
- `GET /api/v1/brink/capabilities`: target identity, actions and bounds.
- `GET /api/v1/brink/auth/status`: pairing state and remaining initial window.
- `GET /api/v1/brink/command`: status of the single active or last command.

The status includes fan mode, bypass state, inside/outside temperature, actual
inlet/exhaust flow, filter state, device model, profile flow settings, bypass
temperature and bypass hysteresis.

## Pairing and authentication

During the first five minutes of an unpaired boot, a client can send:

```http
POST /api/v1/brink/pair
Content-Type: application/json

{"token":"<64 hexadecimal characters>"}
```

The adapter stores only the SHA-256 hash. Protected endpoints require:

```http
Authorization: Bearer <token>
```

Missing or invalid authorization returns HTTP 401 before any command is queued.

## Write endpoints

- `POST /api/v1/brink/mode` — `holiday`, `reduced`, `normal`, `high`
- `POST /api/v1/brink/profile` — profiles 1-3, 50-400 m3/h, step 5
- `POST /api/v1/brink/bypass` — `auto`, `closed`, `open`
- `POST /api/v1/brink/bypass/temperature` — 15-35 C, step 0.5
- `POST /api/v1/brink/bypass/hysteresis` — 0-5 C, step 0.5

An accepted action returns HTTP 202. The firmware allows one transaction at a
time and makes one write attempt only. It schedules a targeted read afterwards;
an ambiguous or failed write is never automatically repeated.

## Polling

Fast values are read round-robin, one parameter every 10 seconds. Slow model and
configuration values are read one parameter every 60 seconds. The Homey app
usually reads the aggregate HTTP cache every 15 seconds.
