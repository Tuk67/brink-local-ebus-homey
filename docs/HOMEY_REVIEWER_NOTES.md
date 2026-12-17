# Homey reviewer notes - 0.5.3

The revised listing shows the unit and adapter in a home setting. The Dutch listing and upload message now use UTF-8.

This independent community integration connects Homey Pro locally to Brink
Renovent Excellent 300/400 through an ESP32-C3 eBUS adapter. It does not use the
Brink Home portal, account or eModule. This hardware/connection distinction is
why it is separate from the existing Brink-Home integration. No code from that
app is included, and no claim about its maintenance status is made.

App ID: com.local.brink400. Display name: Brink Local eBUS. Requested publisher: Tuk67.
Keeping the app ID preserves the existing development installation's devices.
No cloud demonstration account exists; access requires the supported hardware.

The package includes separate firmware images for Excellent 300 and 400. Guided installation requires stock v7.1.1, hardware 7.0, the adapter password and explicit confirmation of the model. The adapter identity is checked before upload.

Communication is local. A random 256-bit pairing key is stored on Homey; the
adapter retains its hash. Mutation endpoints require the key. Writes are bounded
and allowlisted, with no automatic retry after uncertain results. Installation
state survives app restart. Reconnection to a previously paired device preserves
its identity and Flows.

Phone installation and pairing were tested with separate private apps on Excellent 400 (27 November 2026) and Excellent 300 (17 December 2026). Both provided live measurements. The combined model selector was verified on a phone. The driver is now named Brink Excellent for a shorter device tile.

See HOMEY_INSTALLATION.md and RELEASE_HOMEY_0.5.3.md for scope and limitations.
