# Firmware `.9` and Homey app 0.3.11

This release adds explicit Excellent 300/400 firmware targets and short,
bounded follow-up measurements after a fan-mode or profile change.

## Firmware

- `esp32-c3-brink-semantic`: Excellent 400, eBUS slave `0x7c`.
- `esp32-c3-brink-semantic-300`: Excellent 300, eBUS slave `0x3c`.
- Status and capability responses expose the compiled target family and slave.
- A successful fan-mode or profile write schedules measured
  `ActualInletFlow` reads after approximately 5, 15 and 25 seconds.
- A mode change detected in the normal read cycle starts the same bounded
  sequence. Initial cache population does not start it.
- Failed measurements are consumed and are not retried. A newer mode/profile
  write replaces pending follow-up work. Normal polling is unchanged.

No bearer-token policy, pairing window, write allowlist, actuator setting or
target mapping was loosened. The firmware never substitutes a requested airflow
value for a measured one.

## Homey app

Version 0.3.11 removes the mode picker and provides four stateless buttons:
Holiday, Reduced, Normal and High. The picker caused an unwanted Holiday write
on the tested mobile UI merely by opening it. The actual mode remains visible
as read-only state.

After a successful mode/profile command, Homey polls the firmware cache every
three seconds for at most twelve samples. These reads do not create eBUS
telegrams. Existing devices keep their sensor capabilities and Insights data.

## Validation

- 32 Python firmware policy/API tests.
- 13 Homey Node tests and Homey manifest validation.
- Successful ESP-IDF/PlatformIO builds for both explicit targets.
- Live mode-button and airflow-refresh checks on an Excellent 300 and 400.
- In the live checks, the first new measured airflow reached Homey in about
  5–6 seconds; fan ramp-up/ramp-down continued across later measurements.

Reference binaries used for the live checks were built outside this repository:

- Excellent 400: SHA-256
  `2790a74c240b8c87154ad35c1aae826a8646f43e67dcc41f6b8d5445aed34d93`
- Excellent 300: SHA-256
  `fe927ab76fb650498ac268c0a0fa4eaa4d4369d7465f02cbf02d903e388846eb`

No firmware binaries are attached here. Build the matching target from source
and review [NOTICE.md](../NOTICE.md) before redistribution.
