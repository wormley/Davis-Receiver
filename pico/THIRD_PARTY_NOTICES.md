# Third-party notices for the Pico directory

The original project code in this directory is distributed under GPLv3; see
`LICENSE`. The following upstream materials retain their original licenses and
copyright notices. This file does not relicense those components.

- **Feather-Davis-PIO / FeatherM0_Davis_ISS_rx**:
  https://github.com/jlf001/FeatherM0_Davis_ISS_rx/ — upstream reference for
  the legacy Arduino implementation; that sketch is not included in this
  native-only bundle.
- **VPTools / DavisRFM69**: https://github.com/kobuki/VPTools and
  https://github.com/dekay/DavisRFM69 — CC-BY-SA 3.0 notices in the inherited
  radio source and frequency files in `pico2w/`.
- **RFM69 register definitions**: Felix Rusu / LowPowerLab — GPLv2-or-later;
  see the notice in `pico2w/RFM69registers.h`.
- **gsa700/davis-rx**: https://github.com/gsa700/davis-rx — GPLv3-or-later;
  used as an upstream reference for the Davis adaptation.
- **Raspberry Pi Pico SDK**: https://github.com/raspberrypi/pico-sdk — BSD-3-Clause
  and the licenses of its bundled components. The SDK is supplied by the build
  container, not relicensed here.
- **lwIP**: https://www.nongnu.org/lwip/ — BSD-3-Clause; used for UDP, TCP,
  DNS, DHCP, and the MQTT client.
- **TinyUSB / CYW43 driver / BTstack / mbedTLS**: supplied by the Pico SDK;
  their respective upstream licenses remain applicable.
- **Raspberry Pi pico-examples**: https://github.com/raspberrypi/pico-examples —
  BSD-3-Clause; the BOOTSEL reader follows the picoboard button example.
- **MicroPython DHCP server**: https://github.com/micropython/micropython — MIT;
  see `pico2w/portal_dhcp/LICENSE`.
- **Raspberry Pi DNS server**: https://github.com/raspberrypi/pico-examples —
  BSD-3-Clause; see `pico2w/portal_dns/LICENSE`.
- **weewx-mqtt/subscribe**: https://github.com/weewx-mqtt/subscribe — GPLv3;
  the sample subscriber configuration targets its current 3.x format. The
  package itself is deployed separately in WeeWX.

See `README.md`, `RP2350.md`, and the notices in the individual source files for
additional attribution and license details.
