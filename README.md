# Davis weather-station receiver

Human note: At present this is 100% AI coded, I have not yet had
a chance to test it on real hardware.
Ultimately all this work comes from years of other projects including
a bit I did with the Feather and RFM69.

Here begins the AI:

This project receives weather readings from a Davis Vantage weather station and
makes them available to **WeeWX**, an open-source weather logging and charting
program. The receiver listens to the station's radio transmissions, so it does
not need a serial cable or a Davis console connected to the computer.

Two firmware versions are included:

- **Pico 2 W / RP2350** with an RFM69 radio.
- **Heltec WiFi LoRa 32 V3 / ESP32-S3** with an SX1262 radio and OLED display.

Both can send observations directly to WeeWX over UDP, optionally publish them
to an MQTT broker, and provide a small web page for current readings and
configuration. The repository also includes the WeeWX input driver and a Podman
container for building either firmware without installing a toolchain on your
computer.

## Repository contents

This directory is the clean, source-only project bundle intended for Git upload.
It contains native firmware for the RP2350/Pico 2 W and Heltec WiFi LoRa 32 V3
(ESP32-S3), plus the WeeWX input helper and a shared build container.

## Upload this directory

Upload **`/root/code/Davis-Receiver/`** as the repository root. Do not upload
`/root/code/` itself: that directory also contains unrelated projects, complete
WeeWX checkouts, and local build artifacts.

## Layout

```text
Davis-Receiver/
├── README.md                 # this file
├── pico/                     # RP2350/Pico 2 W native firmware and Feather-M0 source
│   ├── CMakeLists.txt
│   ├── build-pico2w.sh
│   ├── pico2w/               # Pico SDK radio, Wi-Fi, MQTT, portal, settings, web UI
│   ├── src/                  # original Feather-M0/Arduino radio implementation
│   ├── platformio.ini        # original Arduino build support
│   └── RP2350.md
├── esp32/                    # native ESP-IDF Heltec WiFi LoRa 32 V3 firmware
│   ├── CMakeLists.txt
│   ├── build-heltec.sh
│   ├── main/                 # SX1262, OLED, BME280, Wi-Fi, MQTT, settings, web UI
│   ├── sdkconfig.defaults
│   ├── dependencies.lock
│   └── README.md
├── weewx/                    # WeeWX helper and optional MQTTSubscribe example
│   ├── bin/user/davisudp.py
│   ├── examples/tests/test_davisudp.py
│   ├── davisudp.conf         # configuration stanzas to merge into weewx.conf
│   ├── mqttsubscribe.davis.conf
│   └── DAVISUDP.md
└── container/                # shared Podman build environment
    ├── Containerfile         # Pico SDK + ESP-IDF container definition
    ├── build.sh              # image build/push helper
    ├── rp2350-build.sh       # project-directory runner
    └── README.md             # container build and manual build instructions
```

Build directories, managed dependency checkouts, and local SDK configurations
are intentionally not duplicated. ESP-IDF fetches the pinned RadioLib component
during its normal build.

## Build with Podman

No host compiler toolchain is required. First create the shared image (the
first build can take some time and requires network access):

```sh
cd /root/code/Davis-Receiver/container
./build.sh
```

The image is tagged `davis-receiver-build:latest` locally; no registry is
required. If you later have a registry available, set `IMAGE` to a
registry-qualified tag and use `PUSH=1 ./build.sh` to push it explicitly.

Then build either target or both:

```sh
cd /root/code/Davis-Receiver
./pico/build-pico2w.sh       # Pico 2 W / RP2350
./esp32/build-heltec.sh      # Heltec ESP32-S3
```

Outputs:

- `pico/build-container/feather_davis_pico2w.uf2`
- `esp32/build-esp-idf/heltec_davis_receiver.bin`

See `container/README.md` for direct Podman commands, image versions, manual
CMake/ESP-IDF invocations, and the container smoke test. The container has no
USB device access; flash the resulting images from the host.

## Firmware configuration

Edit the defaults before building:

- Pico: `pico/pico2w/config.h` — Wi-Fi credentials, WeeWX UDP endpoint, MQTT
  broker, radio wiring/band/station, portal timing, and BME280 default.
- ESP32: `esp32/main/config.h` — corresponding Heltec settings and pinout.

Both targets provide a live web UI during normal station operation and through
the fallback portal. `/config` can change SSID, UDP, MQTT, and BME280 settings
on the device. Settings persist across reboots and ordinary firmware flashes;
increment `DAVIS_SETTINGS_VERSION` or `HELTEC_SETTINGS_VERSION` in the relevant
`config.h` to make the compile-time defaults override the saved settings.

The original Feather-M0 Arduino implementation remains in `pico/src/` and
`pico/platformio.ini`; the native Pico SDK implementation is separate.

## WeeWX helper

Install `weewx/bin/user/davisudp.py` into the live WeeWX `bin/user/` directory,
merge the stanzas in `weewx/davisudp.conf` into `weewx.conf`, set the station
type to `DavisUdp`, and restart WeeWX. The default UDP listener is
`0.0.0.0:9753`; the firmware must use the WeeWX host's numeric address and the
same port. See `weewx/DAVISUDP.md` for frame format, channel mapping, firewall,
and testing notes.

The optional MQTT consumer example is `weewx/mqttsubscribe.davis.conf`. It
targets current `weewx-mqtt/subscribe` 3.x syntax and remains disabled until the
user installs that package and its Paho MQTT prerequisite, reviews the broker
settings, validates the file, and enables the service. MQTT is an additional
output; direct WeeWX UDP remains independent and unchanged.

Run the helper tests against a WeeWX installation with its Python dependencies:

```sh
PYTHONPATH=/path/to/weewx/lib/python3.9/site-packages:/path/to/weewx/bin \
  python3 /root/code/Davis-Receiver/weewx/examples/tests/test_davisudp.py -v
```

## Documentation and upstream notices

- `pico/README.md` and `pico/RP2350.md` — Pico build, wiring, portal, MQTT, and
  upstream provenance.
- `esp32/README.md` and `esp32/THIRD_PARTY_NOTICES.md` — Heltec build, pinout,
  RadioLib/ESP-IDF details, and licenses.
- `container/README.md` — container creation and build instructions.
- `weewx/DAVISUDP.md` — WeeWX deployment and testing.
- `pico/LICENSE`, `esp32/LICENSE`, and `weewx/LICENSE` — the GPLv3 license for
  the original code in each directory. Each directory also has a
  `THIRD_PARTY_NOTICES.md` file describing the retained upstream licenses.

The projects retain the notices of the Feather-Davis/VPTools/DavisRFM69
heritage, gsa700/davis-rx, RadioLib, Raspberry Pi Pico SDK/examples, lwIP,
ESP-IDF, Heltec hardware documentation, and weewx-mqtt/subscribe. Consult the
individual source headers and the notices in the board directories.

## Licenses

The original code in each sender and helper directory is licensed under GPLv3.
Upstream components are not relicensed: their original license and copyright
notices remain in place, including the inherited CC-BY-SA 3.0 material in the
DavisRFM69 sources and frequency data. The complete GPLv3 text is included in
each of `pico/LICENSE`, `esp32/LICENSE`, and `weewx/LICENSE`; component-specific
terms are documented in the corresponding `THIRD_PARTY_NOTICES.md` files.
