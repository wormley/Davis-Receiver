# Third-party notices

The original project code in this directory is distributed under GPLv3; see
`LICENSE`. Upstream components and inherited materials retain their own
licenses. In particular, the inherited DavisRFM69 frequency data carries
CC-BY-SA 3.0 attribution and is not relicensed by this file.

- Feather-Davis-PIO and its FeatherM0_Davis_ISS_rx heritage:
  https://github.com/jlf001/FeatherM0_Davis_ISS_rx/ . The legacy Arduino sketch
  is upstream provenance and is not included in this native-only bundle. The
  inherited DavisRFM69 sources and frequency data retain their GPL/CC-BY-SA
  notices in `../pico/pico2w/` and `main/frequencies.h`.
- VPTools: https://github.com/kobuki/VPTools ; DavisRFM69:
  https://github.com/dekay/DavisRFM69 . The frequency words and packet logic
  retain their original attribution.
- gsa700/davis-rx: https://github.com/gsa700/davis-rx ; GPLv3-or-later.
- RadioLib 8.0.0: https://github.com/jgromes/RadioLib ; MIT. The component
  manager fetches the tagged source and its license into `managed_components/`.
- ESP-IDF 6.1.1: https://github.com/espressif/esp-idf ; Apache-2.0.
- Heltec WiFi LoRa 32 V3 documentation: https://wiki.heltec.org/ ; board
  documentation is acknowledgment, not a code license grant.
- Bosch BME280 and SSD1306 data sheets: compensation equations and display
  commands are implemented natively in `main/bme280.cpp` and `main/display.cpp`.
- lwIP MQTT client: https://www.nongnu.org/lwip/ ; BSD-3-Clause. The Pico SDK
  and ESP-IDF lwIP copies provide the MQTT 3.1.1 client used by `mqtt_sender.cpp`.
- weewx-mqtt/subscribe: https://github.com/weewx-mqtt/subscribe ; GPLv3.
  The sample subscriber configuration targets its current 3.x configuration
  format; the package and its Paho MQTT Python prerequisite are deployed
  separately in WeeWX.
