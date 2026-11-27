# Homey reviewer notes - 0.5.2

This independent community integration connects Homey Pro locally to Brink
Renovent Excellent300/400 through an ESP32-C3 eBUS adapter. It does not use the
Brink Home portal, account or eModule. This hardware/connection distinction is
why it is separate from the existing Brink-Home integration. No code from that
app is included, and no claim about its maintenance status is made.

App ID: com.local.brink400. Display name: Brink. Requested publisher: Tuk67.
Keeping the app ID preserves the existing development installation's devices.
No cloud demonstration account exists; access requires the supported hardware.

The package contains one pinned Excellent400 firmware image. Automatic migration
is restricted to stock v7.1.1 / adapter HW7.0 and requires explicit owner
confirmation plus the adapter password. First phone installation and new-device
pairing were completed on27November2026. Already-configured Excellent300 devices
are supported, but automatic300firmware migration is not offered.

Communication is local. A random256-bit pairing key is stored on Homey; the
adapter retains its hash. Mutation endpoints require the key. Writes are bounded
and allowlisted, with no automatic retry after uncertain results. Installation
state survives app restart. Reconnection to a previously paired device preserves
its identity and Flows.

55app tests,33firmware policy tests and publish-level validation passed during
preparation. A hardware reset retained firmware and pairing; the owner confirmed
operation after returning to the ventilation unit. Test-only apps/endpoints have
been removed. Existing eleven Flows and both production device identities remain
unchanged. These observations do not claim support for other Brink families or
unlimited endurance testing.

Corresponding firmware source and upstream GPLv3 notices are in the source
repository. See HOMEY_INSTALLATION.md and RELEASE_HOMEY_0.5.2.md for installation
scope and limitations. The corrected hidden-control layout still awaits a second
phone visual review; this draft is not a certification approval.
