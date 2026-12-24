# WeeWX helper

This directory contains only the Davis-specific WeeWX files; it is not a full
WeeWX installation.

- `bin/user/davisudp.py` — UDP input driver for the firmware's CRC-protected
  Davis and BME280 frames.
- `davisudp.conf` — `[Station]` and `[DavisUdp]` stanzas to merge into the live
  `weewx.conf`.
- `mqttsubscribe.davis.conf` — optional current MQTTSubscribe 3.x service
  example for the firmware's independent MQTT publisher.
- `examples/tests/test_davisudp.py` — host-side driver/UDP tests.
- `DAVISUDP.md` — deployment, protocol, channel, and testing details.

Copy `bin/user/davisudp.py` into the live WeeWX `bin/user/` directory, merge
`davisudp.conf`, set `station_type = DavisUdp`, allow UDP/9753 through the host
firewall, and restart WeeWX. The firmware's WeeWX UDP destination must use the
same numeric host address and port.

The MQTT sample augments rather than replaces `DavisUdp`. Install the current
`weewx-mqtt/subscribe` package and Paho MQTT dependency, register
`user.mqttsubscribe.MQTTSubscribeService`, validate the sample, and only then
set `enable = true`.

Run the tests with the live WeeWX Python paths, for example:

```sh
PYTHONPATH=/path/to/weewx/lib/python3.9/site-packages:/path/to/weewx/bin \
  python3 /root/code/Davis-Receiver/weewx/examples/tests/test_davisudp.py -v
```

See `DAVISUDP.md` for the complete protocol and deployment notes.

## License

The Davis UDP helper and tests are distributed under GPLv3; see `LICENSE`.
`THIRD_PARTY_NOTICES.md` records the WeeWX, Rtldavis, and MQTTSubscribe notices
and the licenses of separately deployed dependencies.
