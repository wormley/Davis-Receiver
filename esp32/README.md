# Heltec WiFi LoRa 32 V3 Davis receiver

This is a native **ESP-IDF** port for the Heltec WiFi LoRa 32 V3 (ESP32-S3).
It receives the Davis ISS/AVS frequency-hopped GFSK signal with the onboard
SX1262, displays readings on the onboard SSD1306 OLED, optionally reads an
external BME280, and sends observations directly to WeeWX over UDP. It does not
use Arduino, PlatformIO, a serial adapter, `rfmdavis.py`, or `rtldavis`.
The RP2350/Pico 2 W native port is in `../pico/`. This bundle does not require
an Arduino or PlatformIO project.

## Features

- RadioLib 8.0.0 SX1262 GFSK reception with the Davis 19.2 kbps, 9.9 kHz
  deviation, 50 kHz receive bandwidth, `CB 89` sync word, and Davis CRC checks.
- US, AU, EU, and NZ frequency tables converted from the upstream RFM69 FRF
  words. Select the band for the installation in `main/config.h`.
- Ordered Wi-Fi SSID/PSK failover (three compile-time entries; empty entries
  are ignored), including open networks. A working station is retained and the
  next station is tried after a link loss.
- Fallback AP and configuration portal when no station can connect, or when all
  SSID entries are empty. While no portal user has connected, the complete SSID
  list is retried every 45 seconds; after a user disconnects, the portal closes
  after five minutes of inactivity. A PGM long press opens a fixed five-minute
  manual portal regardless of station state. The portal stores the complete
  settings set in NVS and reboots after saving.
- A live readings/status web UI during normal station operation, with `/config`
  for SSID/PSK, UDP, MQTT, TXID, and BME280 settings. Settings persist in NVS
  unless `HELTEC_SETTINGS_VERSION` is incremented to request compile-time
  defaults.
- Native ESP-IDF SSD1306 and BME280 drivers. A short PRG/USER button press
  (GPIO0) switches between readings and status pages on release; holding it for
  five seconds requests the manual portal instead.
- The same CRC-protected UDP protocol as the Pico port, consumed by WeeWX's
  `user.davisudp` driver.
- An optional, independently configured MQTT publisher with keyword observation
  payloads and a matching `weewx-mqtt/subscribe` service example.

The minimal readings/status web UI is available on both devices during normal
operation and through their fallback portals. The shared design, persistence
rules, and validation checklist are in
`../WEB_UI_PLAN.md`.

## Pinout

All numbers below are ESP32-S3 GPIO numbers.

| Function | GPIO | Notes |
|---|---:|---|
| PRG / USER button | 0 | Active low, internal pull-up |
| Vext enable | 36 | Active low; powers the onboard OLED |
| OLED reset | 21 | Onboard SSD1306 |
| OLED / external I2C SDA | 17 | I2C0 |
| OLED / external I2C SCL | 18 | I2C0 |
| Status LED | 35 | Board LED |
| SX1262 CS | 8 | SPI |
| SX1262 SCK | 9 | SPI |
| SX1262 MOSI | 10 | SPI |
| SX1262 MISO | 11 | SPI |
| SX1262 reset | 12 | |
| SX1262 BUSY | 13 | |
| SX1262 DIO1 | 14 | RX interrupt; some headers label this DIO0 |

The SX1262 uses the board's 1.8 V TCXO configuration (`Voltage1V8` in
RadioLib). Do not substitute an XTAL-only module without changing that setting.

For an external BME280, connect SDA to GPIO17, SCL to GPIO18, and ground to
GND. Power the sensor from the board's **3.3 V supply rail**, not from an
assumed Vext output; verify the header voltage on the specific board revision.
The default 7-bit address is `0x76`; change `HELTEC_BME280_I2C_ADDRESS` to
`0x77` if the SDO pin selects that address. The OLED remains at `0x3c`, so the
devices can share the bus. External I2C pull-ups are recommended even though
the ESP32 internal pull-ups are enabled.

## Configuration

Edit `main/config.h`:

- `HELTEC_WIFI_SSID_1`/`HELTEC_WIFI_PSK_1` and entries 2 and 3 provide ordered
  failover. Leave an SSID empty to skip it. An empty PSK denotes an open network.
- `HELTEC_WEEWX_IP` and `HELTEC_WEEWX_PORT` must match the WeeWX `[DavisUdp]`
  listener (default `192.168.1.100:9753`). A numeric address avoids a DNS
  dependency.
- `HELTEC_EXPECTED_TXID` is the raw Davis ID in bits 0..2 of byte zero. The
  default `2` corresponds to WeeWX `iss_channel = 3`.
- `HELTEC_STATION_TYPE` selects the upstream wind-direction decoding variant;
  the default `0x10` is Vue, while `0x00` uses the ISS formula.
- `HELTEC_FREQUENCY_BAND`: `0` US, `1` AU, `2` EU, `3` NZ.
- `HELTEC_PORTAL_SSID` and `HELTEC_PORTAL_PASSWORD` configure the fallback AP.
  The default is `Davis-Setup` / `davis1234`.
- `HELTEC_PORTAL_RECHECK_MS` (default 45000), `HELTEC_PORTAL_INACTIVITY_MS`
  (default 300000), and `HELTEC_PORTAL_MANUAL_MS` (default 300000) configure
  automatic retry, post-user inactivity, and manual portal durations. Hold PGM
  for `HELTEC_LONG_PRESS_MS` (default 5000 ms) to request the manual portal.
- `HELTEC_SETTINGS_VERSION`: increment to replace saved on-device settings with
  the compile-time defaults. `HELTEC_BME280_ENABLED` sets the default BME280
  state; both can subsequently be changed from `/config`.

During normal station operation, open `http://<station-ip>/` for current
readings and `http://<station-ip>/config` for settings. When the fallback portal
is active, join its Wi-Fi and open `http://192.168.4.1/` instead. DNS queries
are answered by a small native UDP DNS responder so captive-portal detection can
also find the page. Saving writes the complete settings set to the `davis` NVS
namespace and restarts the board.

With the same `HELTEC_SETTINGS_VERSION`, saved settings are loaded after reboot
or ordinary firmware flashing. Incrementing that macro makes the compile-time
defaults replace the saved settings. The original NVS layout is migrated once;
a full NVS/flash erase is only needed if you intentionally want to discard all
saved configuration.

With no portal client ever connected, automatic mode stops the AP and tries all
configured station credentials every recheck interval. If every attempt fails,
it starts a fresh portal. Once a client has connected, automatic SSID rechecking
is paused; after the last client disconnects, the five-minute inactivity timer
closes the portal and resumes station operation. A manual PGM request instead
keeps the portal for the full manual interval, even if a station becomes
available or a client leaves earlier. A new manual request can interrupt an
in-progress station connection.

## Build and flash

Use Podman; no compiler or ESP toolchain needs to be installed locally. The
shared image contains both the Pico SDK and pinned ESP-IDF 6.1.1/ESP32-S3 tools:

```sh
cd /root/code/Davis-Receiver/esp32
./build-heltec.sh
```

The script runs the image `davis-receiver-build:latest` through
`../container/rp2350-build.sh`. Equivalent manual invocation:

```sh
R=../container/rp2350-build.sh
$R -- /bin/bash -lc 'source /opt/esp-idf/export.sh >/dev/null 2>&1; \
  idf.py -B build-esp-idf set-target esp32s3; \
  idf.py -B build-esp-idf build'
```

Outputs are in `build-esp-idf/`, principally
`heltec_davis_receiver.bin` and `heltec_davis_receiver.elf`. The build uses
`CONFIG_FREERTOS_HZ=1000`, required for accurate RadioLib ESP-IDF HAL timing.
Flash with a device-visible ESP-IDF environment, for example:

```sh
idf.py -B build-esp-idf -p /dev/ttyUSB0 flash
```

The default runner intentionally has no USB device access; add an appropriate
Podman `--device` mount or flash from the host.

## WeeWX

Install `../weewx/bin/user/davisudp.py` in the live WeeWX `bin/user/`
directory (or use the live WeeWX tree), select `station_type = DavisUdp`,
and configure `[DavisUdp]` with `driver = user.davisudp`, `bind = 0.0.0.0`, and
`port = 9753`. See `../weewx/DAVISUDP.md` for the complete deployment notes.
The receiver sends type-1 Davis frames and type-2 BME280 frames directly to
that listener; there is no separate serial/UDP bridge process.

## Optional MQTT publisher

MQTT is disabled by default and has a destination independent of WeeWX UDP.
Set `HELTEC_MQTT_ENABLED` to `1` in `main/config.h` and configure
`HELTEC_MQTT_HOST`, `HELTEC_MQTT_PORT`, `HELTEC_MQTT_CLIENT_ID`, optional
`HELTEC_MQTT_USERNAME`/`HELTEC_MQTT_PASSWORD`, `HELTEC_MQTT_BASE_TOPIC`
(default `davis/heltec`), `HELTEC_MQTT_KEEPALIVE`, and
`HELTEC_MQTT_RETRY_MS`. The default broker is `192.168.1.100:1883`; hostnames
and numeric IPv4 addresses are supported. These are compile-time defaults;
`/config` can change them on the device, with persistence governed by
`HELTEC_SETTINGS_VERSION`.

The ESP32 uses lwIP's MQTT client with QoS 0 over ordinary TCP, a dedicated
polling task, and reconnect attempts after Wi-Fi or broker loss. lwIP core
locking is enabled in `sdkconfig.defaults` to serialize raw-API calls from the
MQTT, radio, and UI tasks. It does not require MQTT for radio reception or
WeeWX UDP delivery. The topics beneath the
base topic are:

* `/davis`: `txid`, `rssi`, `packets`, `lost`, `channel`, hexadecimal `packet`,
  and available decoded `windSpeed`, `windDir`, `rainRate`, `outTemp`,
  `outHumidity`, `UV`, and `radiation` keyword fields.
* `/environment`: BME280 `extraTemp1`, `extraHumid1`, and `pressure` fields.

The payloads use metric units and can be consumed by any MQTT client. A matching
current MQTTSubscribe 3.x service example is at
`/root/code/Davis-Receiver/weewx/mqttsubscribe.davis.conf`; its wildcard topics cover both
this board and the Pico. The sample starts with `enable = false` and documents
the required service registration.

## Tests and hardware validation

The shared WeeWX tests cover UDP delivery, Davis and repeater CRCs, BME280
frames, and duplicate suppression:

```sh
PYTHONPATH=/path/to/weewx/lib/python3.9/site-packages:/path/to/weewx/bin \
  python3 /root/code/Davis-Receiver/weewx/examples/tests/test_davisudp.py -v
```

Both firmware targets can be rebuilt with `./build-pico2w.sh` in
`../pico/` and `./build-heltec.sh` here. A successful compile is
not a substitute for hardware validation. Before relying on a installation,
check:

1. SX1262 initialization and the selected regional band with a known Davis
   transmitter; verify bit order, sync word, CRC, and repeater packets.
2. OLED presence/address and PRG button page switching.
3. BME280 address, supply voltage, I2C pull-ups, and plausible compensated
   temperature/humidity/pressure values.
4. Both Wi-Fi credentials by making the first unavailable, then removing the
   active network to confirm failover and fallback portal behavior.
5. Portal timing on hardware: let an unused portal reach the SSID recheck
   interval, connect and disconnect a phone, verify the five-minute inactivity
   exit, and hold PGM for more than five seconds while station Wi-Fi is both up
   and down. Confirm that Davis packets continue during all transitions.
6. Open the station-assigned `/` and `/config` pages during normal operation,
   change settings, reboot or flash without changing the schema version, and
   verify persistence. Increment `HELTEC_SETTINGS_VERSION` and verify that the
   compile-time defaults override the saved values.
7. WeeWX receipt of Davis and BME280 datagrams and correct channel/unit
   conversion. UDP is intentionally unacknowledged, so packet loss is possible.

## Upstream sources and licenses

The original project code is distributed under GPLv3; see `LICENSE`. The
component-specific terms are collected in `THIRD_PARTY_NOTICES.md`.

This project retains the notices of the sources from which its behavior and
tables were derived:

- **Feather-Davis-PIO / FeatherM0_Davis_ISS_rx**, originally from
  `https://github.com/jlf001/FeatherM0_Davis_ISS_rx/`, with modifications from
  `https://github.com/kobuki/VPTools` and `https://github.com/dekay/DavisRFM69`.
  The legacy Arduino sketch was upstream provenance and is not included in this
  native-only bundle. The inherited DavisRFM69 sources retain their GPL and
  CC-BY-SA notices in `../pico/pico2w/`.
- **gsa700/davis-rx**, `https://github.com/gsa700/davis-rx`, GPLv3-or-later;
  used as an upstream reference for the Davis receiver adaptation. Its license
  and copyright notices remain applicable to derived material.
- **RadioLib**, `https://github.com/jgromes/RadioLib`, MIT license, pinned to
  8.0.0 as an ESP-IDF component. Its license is included in the fetched component.
- **ESP-IDF**, Espressif, Apache-2.0; the build image pins 6.1.1.
- **lwIP MQTT client**, https://www.nongnu.org/lwip/ , BSD-3-Clause; used by
  the optional publisher on both firmware targets.
- **weewx-mqtt/subscribe**, https://github.com/weewx-mqtt/subscribe , GPLv3;
  the sample subscriber configuration targets its current 3.x format.
- **Heltec WiFi LoRa 32 V3 hardware documentation**, Heltec,
  `https://wiki.heltec.org/docs/devices/open-source-hardware/esp32-series/lora-32/wifi-lora-32-v3/`;
  used for the board pinout and power/TCXO requirements.
- **Bosch BME280 datasheet** compensation equations and **SSD1306** command
  set; the drivers here are native implementations and do not require an
  Adafruit display or sensor library.

See `THIRD_PARTY_NOTICES.md` for a compact provenance list.
