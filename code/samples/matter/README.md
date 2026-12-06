# b-parasite Matter over Thread

Matter-over-Thread sensor node for the b-parasite (nRF52840, Rev 2.0.0). It is a Thread
minimal thread device with ICD (sleepy end device) support. Only `bparasite@2.0.0/nrf52840` is
supported, Matter does not fit into the flash of the nRF52833. `prstlib` and the board definition
are used unchanged; everything specific to Matter lives in this sample.

Built with nRF Connect SDK **v3.4.3**, which is independent of the v3.3.0 west workspace used by the
Zigbee sample.

## Data model

| Endpoint | Device type | Cluster | Value / unit |
|----------|-------------|---------|--------------|
| 0 | Root Node | Power Source (battery) | `BatVoltage` in mV, `BatPercentRemaining` in 0.5 % |
| 1 | Temperature Sensor (0x0302) | Temperature Measurement | 0.01 degC |
| 2 | Humidity Sensor (0x0307) | Relative Humidity Measurement | 0.01 % |
| 3 | Light Sensor (0x0106) | Illuminance Measurement | `10000 * log10(lux) + 1` |
| 4 | Soil Sensor (0x0045) | Soil Measurement (0x0430, Matter 1.5, provisional) | `SoilMoistureMeasuredValue` in % |

Sensors are read every `CONFIG_PRST_MATTER_SLEEP_DURATION_SEC` seconds (default 60). Every sensor
endpoint has an Identify cluster that blinks the LED.

## Build (WSL / Linux)

The build needs the NCS v3.4.3 toolchain environment (`west`, `cmake`, `ninja`, arm-zephyr-eabi).
Inside the toolchain shell (`nrfutil sdk-manager toolchain launch --ncs-version v3.4.3 --shell`) or
the nRF Connect extension:

```sh
# Debug build with RTT logging
west build -p -b bparasite@2.0.0/nrf52840 -d b/matter code/samples/matter -- \
  -DBOARD_ROOT=$PWD/code/prstlib

# Release build: no logging, watchdog, RAM power down
west build -p -b bparasite@2.0.0/nrf52840 -d b/matter_release code/samples/matter -- \
  -DBOARD_ROOT=$PWD/code/prstlib -DCONF_FILE=prj_release.conf
```

There is no bootloader, so the image to flash is `b/<dir>/matter/zephyr/zephyr.hex` (there is no
`merged.hex`). The flash layout (see `boards/bparasite_nrf52840.overlay`) is:

| Range | Content |
|-------|---------|
| `0x000000 - 0x0F6FFF` | application (988 KB) |
| `0x0F7000 - 0x0F7FFF` | factory data (unused, test credentials) |
| `0x0F8000 - 0x0FFFFF` | settings storage |

Footprint (NCS v3.4.3): debug build 707 KB flash / 161 KB RAM, release build 575 KB flash / 159 KB RAM.

## Flash and RTT from WSL

The WSL has no access to the J-Link. Build in the WSL and flash from Windows (J-Link installed on
Windows), for example with J-Link Commander:

```
JLink.exe -device NRF52840_XXAA -if SWD -speed 4000
  loadfile \\wsl.localhost\Ubuntu\home\<user>\repos\b-parasite-fork\b\matter\matter\zephyr\zephyr.hex
  r
  g
```

or with J-Flash Lite / `nrfutil device program --firmware <hex>`. Use the J-Link RTT Viewer on
Windows for the log of the debug build.

## Commissioning

The device uses the Matter test credentials: passcode `20202021`, discriminator `3840`. The QR code
and the manual pairing code are printed on the RTT log at boot. In Home Assistant use
"Add device" > "Add Matter device" (Matter server and an OpenThread border router are required).
The LED blinks while the device advertises over BLE, and is off once it is commissioned.

SW1: hold the button to factory reset (default Nrf::Board button handler).

## Regenerating the data model

`src/default_zap/b_parasite.zap` is the source of truth. Edit it with `west zap-gui` (works with
WSLg) and regenerate with `west zap-generate` into a scratch directory (it deletes everything in
the output directory!):

```sh
west zap-generate -z code/samples/matter/src/default_zap/b_parasite.zap -o b/zapout
cp b/zapout/* code/samples/matter/src/default_zap/zap-generated/
```

The `.matter` file is written next to the `.zap` file. The relative package paths inside the `.zap`
point to the NCS checkout and are fixed by ZAP when saved from the GUI.

## Soil Measurement

The Soil Measurement cluster is code-driven and marked `provisional` in the SDK. It is not created
by the generated code; `app_task.cpp` instantiates `SoilMeasurementCluster` and registers it for
endpoint 4. Home Assistant 2026.12 shows it as a separate entity; if it does not appear, check the
Matter server log.

## OTA / firmware updates

OTA is not supported. The release image (575 KB) is above the roughly 560 KB that two slots on the
nRF52840 can hold together with MCUboot, factory data and storage (compressed secondary slot
variant). Firmware updates are therefore done via SWD, as for the Zigbee sample.

## Notes

- Power consumption has not been measured yet. Use a PPK2 on the release build and compare with the
  Zigbee sample (about 2 uA sleep current).
- The Zigbee and BLE samples are not touched by this sample.
