RP2350 / Pico 2 W and Heltec WiFi LoRa 32 V3
---------------------------------------------

A native Pico SDK port with direct UDP input to WeeWX is documented in
[RP2350.md](RP2350.md). Build it with `./build-pico2w.sh` using the supplied
`davis-receiver-build:latest` container. The original Arduino
environment remains in `platformio.ini` for the Feather M0.

The parallel native ESP-IDF implementation for the Heltec WiFi LoRa 32 V3 is in
`../esp32/`; see its README for the SX1262, OLED, BME280,
failover, portal, build, and upstream-license details. Build it with
`./build-heltec.sh` in that directory using the same container image.

Both boards provide a minimal live web UI during normal operation and through
the fallback portal. Routes, configuration fields, and versioned persistence
are documented in [WEB_UI_PLAN.md](../WEB_UI_PLAN.md).

Both firmware targets also have an optional, independently configured MQTT
publisher. See [RP2350.md](RP2350.md) and the Heltec README for broker and topic
settings; a matching subscriber example is
`../weewx/mqttsubscribe.davis.conf`.

More changes:
Add more debugging
Change AFC mode to be one-shot to not accidentally correct one station
over another.
Fix 'numStations' to properly handle multiple stations
Add 'volatile' to the enum for mode to reduce race condition
Add additional mode check to further reduce race condition
Move frequency lists into new .h to reduce compiler warnings
Fix difftime() to better handle cases when we were delayed too
long. Need more fixes still.(Original code would just hang for
hours)
Increase default pre-tune time since hop time is for the
end of transmission.
Reduce wasted time in loop() so the first station discovered
is not lost while searching for additional stations
Fix more compiler warnings in print_value()
Added monitoring of incoming serial data for hotkeys
added 'r' hotkey to reset device

Forked from: https://github.com/jlf001/FeatherM0_Davis_ISS_rx/

To add stations the only change needed is the array in the .ino file,
numStations is automatically computed based on the size of the array.

Working with 2 stations now somewhat reliably.


Intro
-----
Source modified from [kobuki's VPTools](https://github.com/kobuki/VPTools) to run on the Adafruit Feather M0 board by Alan Marchiori.

The main modification was to poll the radio rather than use a timer because timers the M0 are not yet well supported by Arduino (and/or me).

The file FeatherM0_Davis_ISS_rx.ino is based on VPTools ISSRx sketch and shows how to receive ISS packets. I did not port the other sketches by kobuki.

Indications
-----------
Led flashing rapidly = searching for a station.
One short led flash = packet received from ISS.
Led off = in sync with all stations and currently sleeping or waiting for a packet from the ISS.

Notes
-------------
The main radio poll loop was rewritten to be polled from the arduino main loop. When in sync with all stations, the radio is put into standby when possible to save power. The radio is turned on just before a station is expected to transmit. This should help reduce power consumption on battery powered systems. However, I only have one ISS so was not able to verify this works as expected with multiple stations.

License
-------
Portions of this code are GNU GPL and others are CC-BY-SA, see the individual files for details. The original project code is distributed under GPLv3; see `LICENSE` and `THIRD_PARTY_NOTICES.md` for the complete license scope and retained component notices.

The parallel Heltec port additionally acknowledges **gsa700/davis-rx**
(GPLv3-or-later), **RadioLib** (MIT), **ESP-IDF** (Apache-2.0), and the Heltec
board documentation. Full source and license links are collected in
`../esp32/README.md` and `../esp32/THIRD_PARTY_NOTICES.md`.
The optional MQTT output uses the lwIP MQTT client (BSD-3-Clause), and the
sample subscriber configuration targets **weewx-mqtt/subscribe** (GPLv3).

The Pico SoftAP portal also retains the notices of the Raspberry Pi
**pico-examples** access-point components: the DHCP server is derived from
MicroPython's `dhcpserver` (MIT; see `pico2w/portal_dhcp/LICENSE`), and the DNS
server carries the Raspberry Pi BSD-3-Clause notice in `pico2w/portal_dns/`.
Sources: https://github.com/raspberrypi/pico-examples and
https://github.com/raspberrypi/pico-sdk . The BOOTSEL reader follows the
Raspberry Pi `picoboard/button` example (BSD-3-Clause). lwIP's HTTP server is
BSD-3-Clause; its upstream notice remains with the Pico SDK.

Modified from VPTools
-------

VPTools is a Davis(TM) weather station compatible transceiver library. It is a work in progress. It can receive from multiple RF transmitters (ISS, ATK, etc.) It tries to serve as a basis for similar hobby projects. Example sketches provide simple, parseable and RAW packet output among others.

* The ISSRx sketch is a receiver with a simple interface configurable in source code.
* The AnemometerTX sketch is a simple anemometer transmitter for Davis anemometers. It's a work in progress and needs optimisations for low power operation, but can serve as a base for doing so. It can easily be adapted to emulate any Davis transmitter.
* The WxReceiver sketch is a receiver compatible with the [WeeWx driver](https://github.com/matthewwall/weewx-meteostick) written by Matthew Wall et al for the Meteostick.

Originally based on [code by DeKay](https://github.com/dekay/DavisRFM69) - for technical details on packet formats, etc. see his (now outdated) [wiki](https://github.com/dekay/DavisRFM69/wiki) and the source code of this repo.
