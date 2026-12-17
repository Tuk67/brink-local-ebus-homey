# Firmware build configuration

sdkconfig.excellent400 contains the effective configuration used for the pinned
400 image. Copy it to sdkconfig.esp32-c3-brink-semantic at the repository root
before building with PlatformIO6.1.19 and the pinned platform environment.
The platform environment selects ESP-IDF5.5.3 and the ESP32-C3 target.
This snapshot does not contain network credentials. Source builds may differ in
embedded build metadata and hash; do not replace the manifest digest with an
unverified artifact. The released image is the one used by the phone trial.

The Excellent 300 firmware uses the same effective configuration. Copy sdkconfig.excellent400 to sdkconfig.esp32-c3-brink-semantic-300 and build the esp32-c3-brink-semantic-300 environment. The environment selects the model and eBUS address.
