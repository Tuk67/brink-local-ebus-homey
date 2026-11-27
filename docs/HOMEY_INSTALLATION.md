# Brink local ventilation: installation and use

## Before installing

This community app connects Homey Pro to a Brink Renovent Excellent 300 or 400
through a compatible ESP32-C3 eBUS Wi-Fi adapter. It does not connect to a standard
Brink Home eModule, the Brink Home portal or a Brink account. Flair support is not
claimed. No Home Assistant server or separate ebusd service is required.

The live test candidate is Homey 0.5.2, not a public Store release. It includes
an installation route for stock v7.1.1 / adapter hardware 7.0 connected to
Excellent400. Installation and first-time pairing through the phone UI were
completed successfully on 27 November 2026.
Automatic installation for Excellent300 is not enabled; that model requires the
matching secured semantic firmware already installed. Other firmware and hardware
versions are not automatically upgraded.

The compact candidate does not support enterprise Wi-Fi, outbound HTTPS or MQTT
TLS. Its firmware source and notices must accompany public binary distribution.

The adapter supplier reference is
[Elecrow / danman.eu](https://www.elecrow.com/ebus-to-wifi-adapter-module-v5-2.html).
This product page can change revision. Its URL alone does not identify or prove
compatibility with a particular hardware revision. Follow the adapter supplier's
wiring instructions; the Homey app cannot check electrical installation.

Connect Homey and the configured adapter to the same reachable local network.
Reserve the adapter's IPv4 address in your router. Keep its address available for
pairing. No cloud credentials are requested by this app.

## Add a new device

1. Start with an adapter that has not already been paired. Restart it to open its
   five-minute initial pairing window.
2. In Homey, add a device from the Brink app. Select Excellent 300 or Excellent
   400. Use **Find adapters** to select a compatible unpaired adapter, or enter
   its local IPv4 address for an already configured semantic adapter.
3. Choose **Check connection**. The app checks the model and pairing state. This
   check does not change ventilation settings or claim the adapter.
4. Select the detected device and confirm **Add Device**. Only then is the pairing
   key stored and sent to the adapter.
5. Allow time for the first measurements. The adapter gathers readings one at a
   time. A temporarily unavailable device with a waiting-for-measurements message
   is expected during initial startup.

### Stock-firmware installation (Excellent400 only)

Discover the adapter first, select Excellent400, enter its adapter password and
choose **Check installation**. Check the model and adapter identity shown before
selecting **Install Brink firmware**. Wi-Fi credentials are migrated on the
adapter; Homey does not request the Wi-Fi password. Keep adapter power connected.
After upload, wait about one minute and choose **Check installation and continue**.
Only the exact expected firmware, model and MAC with an open pairing window can
continue to Add Device. The ventilation unit is not controlled during this check.

If the upload response is lost, do not upload again. Reopen Add Device with the
same address and use the installation check. Install intent is retained across
app restarts. Reserve the adapter address before installation; automatic recovery
from an address change during installation is not yet accepted. If the five-minute
pairing window expires, restart the unpaired adapter and run the check again.

Do not delete a working Homey device to repeat this procedure. Its private key
would be lost while the adapter remains paired. Restarting an already paired
adapter does not remove its pairing. Initial setup is different from address repair.

## Daily use

Use the four mode buttons for Holiday and stands 1â€“3. The displayed mode and
airflow come from the device; the displayed airflow is not a promised setpoint.
Flows can use temperatures, fan mode and bypass state. Build Advanced Flows in
Homey's web app. Device controls and settings are also accessible on mobile.

The filter indicator reports the device's filter status. This app does not perform
a filter-service reset. Profile airflow and bypass settings affect the ventilation
installation; use values appropriate for your commissioned system.

## After a power interruption

Restore power and let the adapter reconnect. The app retries ordinary status reads
and restores availability when the required readings are valid. It does not blindly
repeat a failed control command. In one observed test, recovery took about three
minutes from the first observation: network startup followed by collection of
measurements. This is an observation, not a guaranteed timeout.

No manual Repair is normally needed after power returns. If the address is unchanged
and the adapter stays unreachable, first check power and Wi-Fi. Old displayed values
while the device is unavailable should not be treated as current measurements.

## If the IP address changed

On mobile, open the existing device's settings, then **Maintenance â†’ Try to Repair**.
The app opens **Repair connection**. Enter the new address of the same adapter and
choose **Check and repair**. The model and saved MAC address must match. This
retains the device, private key, Flows and existing capabilities. On success,
**Connection checked** stays visible; choose **Done** to close the screen.

The owner's PC interface did not show this repair route. Some other apps expose
separate maintenance buttons such as Restore capabilities on PC; those are not
the same as this app's address-repair screen.

Repair does not recover a lost key, pair a different adapter, or reset firmware.
If the key is lost, stop and use the project's support route before deleting or
resetting anything. A guided lost-key recovery procedure is not included yet.

## Support and data handling

Report issues through the repository's Issues page. Include app/firmware versions,
model, the visible error and what preceded it. Never include the private pairing
key, router passwords or an unredacted Homey backup.

The app talks directly to the adapter on the local network. It stores its address,
model, MAC and pairing key in Homey's device store. The app contains no separate
cloud-account login or telemetry service. This describes the app's own code,
not Homey's platform-wide account or data practices.


## Disconnect and reconnect control (firmware .10 and app 0.4.7)

In Maintenance / Try to Repair, supported firmware exposes Disconnect control.
Confirming blocks authenticated control on the adapter and marks the Homey device
unavailable. The ventilation unit continues its current operation. Network settings,
Homey identity, Flows and the existing recovery credential remain intact.
Choose Reconnect control in the same screen to restore access. The disconnected
state survives an adapter reboot; it does not open anonymous pairing to other users.

This is a reversible control disconnection, not credential erasure, transfer to
another Homey, or a test of first-time pairing. Do not delete the Homey device while
disconnected: that would discard the credential needed for recovery. Older firmware
keeps the existing address-repair screen without these new controls.
