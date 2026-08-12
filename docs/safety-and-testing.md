# Safety and test contract

- The build selects exactly one target slave: `0x3c` or `0x7c`.
- The ESP accepts only compiled read/write catalog entries.
- There is no generic raw-send endpoint in the semantic build.
- One transaction may be active at a time.
- A write is attempted once and followed only by read-only verification.
- Pairing and every state-changing HTTP route require authentication.
- MQTT command handling, Home Assistant discovery and legacy ESP OTA are
  disabled in the secured semantic build to avoid a second write path.
- Factory reset and other destructive/service operations are not exposed as
  normal Homey actions.

Development checks:

```bash
python -m unittest discover -s test -p "test_*.py"
cd homey-app
npm ci
npm test
npm run validate
```

Live writes should use a reversible procedure: read original value, make one
small bounded change, verify it, restore the original once, and verify again.
