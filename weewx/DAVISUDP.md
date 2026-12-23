# Direct Davis UDP input for WeeWX

`bin/user/davisudp.py` is the WeeWX console driver for the RP2350/Pico W
Feather-Davis receiver. It replaces the serial `rfmdavis.py` → `rtldavis`
chain; MQTT is not required.

## Configuration

Set the station type and add/update the matching stanza in `weewx.conf`:

```ini
[Station]
    station_type = DavisUdp

[DavisUdp]
    driver = user.davisudp
    bind = 0.0.0.0
    port = 9753
    iss_channel = 3
    anemometer_channel = 0
    leaf_soil_channel = 0
    temp_hum_1_channel = 0
    temp_hum_2_channel = 0
    rain_bucket_type = 0
    log_humidity_raw = False
```

The channel numbers are the Davis console channels (station ID plus one), not
the zero-based ID in the first radio byte. `rain_bucket_type = 0` selects the
0.01-inch bucket used by the existing station; use `1` for a 0.2 mm bucket.
Optional `sensor_map` entries use the same format as `[Rtldavis]`.

The Pico configuration must use the WeeWX host's numeric IP address and the
same UDP port. Permit inbound UDP/9753 in the host firewall. Restart WeeWX after
installing the driver or changing its configuration.

## Input behavior

The driver accepts only version-1 frames with the expected payload length and
a valid UDP header CRC. Davis payloads also undergo the original Davis CRC
check, including the optional repeater CRC form. Invalid datagrams are logged
and discarded. Repeated datagrams are suppressed so a retransmit does not
create a second rain delta.

Davis observations use the existing `RtldavisDriver` conversion routines and
therefore retain its field names, units, wind calculations, and rain handling.
BME280 frames produce `extraTemp1` (degrees C), `extraHumid1` (percent), and
`pressure` (hPa). `signal1` is the received-packet percentage and `signal2` is
RSSI in dBm.

## Optional MQTT input with MQTTSubscribe

The firmware can additionally publish to an MQTT broker without changing this
UDP driver. See `../pico/RP2350.md` and `../esp32/README.md` for the independent broker
and topic settings. A current MQTTSubscribe 3.x service example is provided in
`mqttsubscribe.davis.conf` in this directory.

That example augments the `DavisUdp` loop packets rather than replacing the
UDP driver. Install the current `weewx-mqtt/subscribe` package and its Paho MQTT
prerequisite, register `user.mqttsubscribe.MQTTSubscribeService` in
`[Services] restful_services`, review the broker and topic settings, and validate
the file before setting `enable = true`. The sample uses server timestamps and
metric units matching the firmware payloads. The older `user.mqtt.MQTT`
publisher already present in some WeeWX configurations is a separate service
and is not required for this input path.

## Tests

From any working directory:

```sh
PYTHONPATH=/path/to/weewx/lib/python3.9/site-packages:/path/to/weewx/bin \
  python3 /root/code/Davis-Receiver/weewx/examples/tests/test_davisudp.py -v
```

The tests use the virtualenv dependencies already present in this tree and do
not require a radio, Wi-Fi network, MQTT broker, or running WeeWX daemon.
