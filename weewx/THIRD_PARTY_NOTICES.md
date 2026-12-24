# Third-party notices for the WeeWX helper

The Davis UDP helper and its tests are distributed under GPLv3; see `LICENSE`.
The following upstream materials retain their original licenses.

- **WeeWX**: https://github.com/weewx/weewx — GPLv3. The helper is intended for
  installation into a WeeWX installation and reuses WeeWX driver interfaces.
- **Rtldavis / weewx-sdr / weewx-meteostick**:
  https://github.com/bemasher/rtldavis,
  https://github.com/matthewwall/weewx-sdr, and
  https://github.com/matthewwall/weewx-meteostick — GPLv3 notices in the
  upstream driver. `davisudp.py` reuses `RtldavisDriver` decoding behavior.
- **weewx-mqtt/subscribe**: https://github.com/weewx-mqtt/subscribe — GPLv3;
  `mqttsubscribe.davis.conf` is a sample configuration for its current 3.x
  service format. The package and its Paho MQTT dependency are deployed
  separately and are not relicensed by this directory.

See `DAVISUDP.md` and `README.md` for deployment and testing instructions.
