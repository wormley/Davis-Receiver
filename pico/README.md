# RP2350 / Pico 2 W

This directory contains the native **Pico SDK** firmware for the RP2350/Pico 2 W.
It receives Davis ISS packets through an RFM69 radio and sends them directly to
WeeWX over UDP, with an optional independent MQTT publisher. No Arduino or
PlatformIO build is required.

Build it with `./build-pico2w.sh` using the supplied
`davis-receiver-build:latest` container. See [RP2350.md](RP2350.md) for wiring,
configuration, portal timing, persistence, and diagnostic details.

The parallel native **ESP-IDF** implementation for the Heltec WiFi LoRa 32 V3
is in `../esp32/`; build it with `./build-heltec.sh` in that directory using the
same container image.

Both firmware targets provide a live readings/configuration web UI, ordered
Wi-Fi SSID failover, a fallback setup portal, persistent settings, and optional
MQTT output. Routes and settings are documented in
[WEB_UI_PLAN.md](../WEB_UI_PLAN.md). The matching subscriber example is
`../weewx/mqttsubscribe.davis.conf`.

## Upstream notices

The native RFM69 driver is derived from **DavisRFM69/VPTools** and retains its
CC-BY-SA 3.0 notices. `pico2w/RFM69registers.h` retains its GPLv2-or-later
notice. The original **FeatherM0_Davis_ISS_rx** Arduino sketch was an upstream
reference for the legacy implementation, but that sketch is not included in
this native-only bundle.

The projects also acknowledge **gsa700/davis-rx** (GPLv3-or-later), **RadioLib**
(MIT), **ESP-IDF** (Apache-2.0), the **Raspberry Pi Pico SDK/examples**,
**lwIP**, **Heltec hardware documentation**, and **weewx-mqtt/subscribe**
(GPLv3). The optional MQTT output uses the lwIP MQTT client (BSD-3-Clause).
The Pico SoftAP portal retains the notices of the Raspberry Pi access-point
components: the DHCP server is derived from MicroPython's `dhcpserver` (MIT;
see `pico2w/portal_dhcp/LICENSE`), and the DNS server carries the Raspberry Pi
BSD-3-Clause notice in `pico2w/portal_dns/`.

Sources: https://github.com/dekay/DavisRFM69,
https://github.com/kobuki/VPTools,
https://github.com/jlf001/FeatherM0_Davis_ISS_rx/,
https://github.com/gsa700/davis-rx,
https://github.com/jgromes/RadioLib,
https://github.com/raspberrypi/pico-sdk,
https://github.com/raspberrypi/pico-examples,
https://www.nongnu.org/lwip/, https://wiki.heltec.org/, and
https://github.com/weewx-mqtt/subscribe.

The original project code is distributed under GPLv3; see `LICENSE` and
`THIRD_PARTY_NOTICES.md` for the complete license scope and retained component
notices. Additional attribution remains in the individual source files.
