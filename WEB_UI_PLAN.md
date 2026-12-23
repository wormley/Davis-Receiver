# Minimal web UI and persistent settings

Both receivers now provide a small web UI during **normal station operation**, as
well as through the fallback captive portal. It is intentionally separate from
the radio and UDP protocols and does not require a serial adapter or an MQTT
broker for basic operation.

## Pages

- `/` — current decoded Davis wind/rain/temperature/humidity/UV/solar values when
  available, optional BME280 temperature/humidity/pressure, RSSI, packet and
  loss counters, last-packet description, and destination summary.
- `/config` — editable settings for all three SSID/PSK entries, WeeWX UDP IPv4
  address and port, MQTT enablement/broker/port/client credentials/base
  topic/keepalive/retry, and BME280 enablement. The Heltec form also retains the
  existing Davis TXID setting.
- `/status` — the Heltec status route currently presents the same live status
  dashboard as `/`.

The normal station address is the address assigned by the station network. The
portal address remains `http://192.168.4.1/` when the setup AP is active. The
Pico uses a native raw-TCP HTTP server; the Heltec uses ESP-IDF's HTTP server.
Both use self-contained HTML with no external assets.

## Saving and persistence

Saving validates the form, writes the settings, and reboots the receiver so the
Wi-Fi, UDP, MQTT, radio, and sensor paths all start with one consistent
configuration.

The settings schema version is stored with the settings and compared with the
version in `config.h` at boot:

- **Same version:** saved on-device settings are loaded and remain in use across
  reboots and ordinary firmware flashes.
- **Different version:** the compile-time defaults in `config.h` replace the
  saved settings and the new defaults are persisted.
- **Heltec:** settings use the existing `davis` NVS namespace. The original
  SSID/PSK/WeeWX/TXID layout is migrated once without discarding it.
  `HELTEC_SETTINGS_VERSION` in `main/config.h` is the override version.
- **Pico:** settings use a CRC-protected record in the final flash sector.
  `DAVIS_SETTINGS_VERSION` in `pico2w/config.h` is the override version. Do not
  perform a full-chip erase when you want to retain the record; ordinary UF2
  firmware flashing does not intentionally erase that reserved sector.

Password fields are masked by the browser. As with the previous setup form, an
empty PSK denotes an open Wi-Fi network.

## Portal behavior

The fallback AP, DHCP, DNS, and portal timing behavior described in the board
READMEs is unchanged. The same live UI is available while that AP is active.
Automatic portal mode still retries the station list when nobody has connected,
uses the five-minute post-user inactivity timeout, and supports the five-minute
manual BOOTSEL/PGM override.

## Hardware validation checklist

1. Connect to a working station network and open the station-assigned address;
   verify that the dashboard appears without joining the setup AP.
2. Verify current Davis and, when fitted, BME280 values against the OLED/UDP
   data. Confirm that the page continues to update after new packets arrive.
3. Change each SSID/PSK, UDP address/port, MQTT field, and BME280 checkbox; save
   and verify the reboot and the corresponding network/sender behavior.
4. Reboot or flash ordinary firmware without changing the schema version and
   confirm that the on-device values remain. Increment the version in
   `config.h`, rebuild, and confirm that compile-time defaults override them.
5. Repeat the dashboard/configuration checks through the fallback AP and verify
   that automatic and manual portal transitions still preserve radio reception.
6. Confirm that disabling MQTT or BME280 does not disable direct WeeWX UDP or
   Davis reception.
