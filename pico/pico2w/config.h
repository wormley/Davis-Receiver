// User configuration for the Pico 2 W / RP2350 receiver.
// Copy this file and change the values for your network and wiring.
#ifndef DAVIS_PICO2W_CONFIG_H
#define DAVIS_PICO2W_CONFIG_H

#include <stddef.h>

// Increment when compile-time defaults should replace on-device settings.
#define DAVIS_SETTINGS_VERSION 1

// Wi-Fi and the WeeWX UDP listener. Use the numeric address of the WeeWX host;
// no DNS server is required. The port must match [DavisUdp] in weewx.conf.
#ifndef DAVIS_WIFI_SSID
#define DAVIS_WIFI_SSID                 "change-me"
#endif
#ifndef DAVIS_WIFI_PASSWORD
#define DAVIS_WIFI_PASSWORD             "change-me"
#endif
#ifndef DAVIS_WIFI_OPEN
#define DAVIS_WIFI_OPEN                 0
#endif
// The original single-network settings remain the first credential. Add
// DAVIS_WIFI_SSID_2/3 and matching PSK/open macros for ordered failover.
#ifndef DAVIS_WIFI_SSID_1
#define DAVIS_WIFI_SSID_1               DAVIS_WIFI_SSID
#endif
#ifndef DAVIS_WIFI_PASSWORD_1
#define DAVIS_WIFI_PASSWORD_1           DAVIS_WIFI_PASSWORD
#endif
#ifndef DAVIS_WIFI_OPEN_1
#define DAVIS_WIFI_OPEN_1               DAVIS_WIFI_OPEN
#endif
#ifndef DAVIS_WIFI_SSID_2
#define DAVIS_WIFI_SSID_2               ""
#endif
#ifndef DAVIS_WIFI_PASSWORD_2
#define DAVIS_WIFI_PASSWORD_2           ""
#endif
#ifndef DAVIS_WIFI_OPEN_2
#define DAVIS_WIFI_OPEN_2               0
#endif
#ifndef DAVIS_WIFI_SSID_3
#define DAVIS_WIFI_SSID_3               ""
#endif
#ifndef DAVIS_WIFI_PASSWORD_3
#define DAVIS_WIFI_PASSWORD_3           ""
#endif
#ifndef DAVIS_WIFI_OPEN_3
#define DAVIS_WIFI_OPEN_3               0
#endif
#define DAVIS_WIFI_CONNECT_TIMEOUT_MS   20000

typedef struct DavisWifiCredential {
    const char *ssid;
    const char *password;
    int open;
} DavisWifiCredential;

static const DavisWifiCredential davis_wifi_credential_slots[] = {
    {DAVIS_WIFI_SSID_1, DAVIS_WIFI_PASSWORD_1, DAVIS_WIFI_OPEN_1},
    {DAVIS_WIFI_SSID_2, DAVIS_WIFI_PASSWORD_2, DAVIS_WIFI_OPEN_2},
    {DAVIS_WIFI_SSID_3, DAVIS_WIFI_PASSWORD_3, DAVIS_WIFI_OPEN_3},
};

// Implemented by settings.cpp using the persistent runtime credential list.
size_t davis_wifi_credential_count(void);
const DavisWifiCredential *davis_wifi_credential_at(size_t index);
#define DAVIS_WEEWX_ADDRESS             "192.168.1.100"
#define DAVIS_WEEWX_PORT                9753
#define DAVIS_UDP_RETRY_MS              15000

// SoftAP captive portal and button timing. Automatic mode retries all station
// credentials after 45 seconds when nobody has joined the portal. After a
// client has joined, it leaves five minutes after the last client disconnects.
#ifndef DAVIS_PORTAL_SSID
#define DAVIS_PORTAL_SSID               "Davis-Setup"
#endif
#ifndef DAVIS_PORTAL_PASSWORD
#define DAVIS_PORTAL_PASSWORD           "davis1234"
#endif
#ifndef DAVIS_PORTAL_RECHECK_MS
#define DAVIS_PORTAL_RECHECK_MS         45000
#endif
#ifndef DAVIS_PORTAL_INACTIVITY_MS
#define DAVIS_PORTAL_INACTIVITY_MS      300000
#endif
#ifndef DAVIS_PORTAL_MANUAL_MS
#define DAVIS_PORTAL_MANUAL_MS          300000
#endif
#ifndef DAVIS_PORTAL_CLIENT_POLL_MS
#define DAVIS_PORTAL_CLIENT_POLL_MS     1000
#endif
#ifndef DAVIS_PORTAL_RETRY_CONNECT_TIMEOUT_MS
#define DAVIS_PORTAL_RETRY_CONNECT_TIMEOUT_MS 5000
#endif
// BOOTSEL is not a GPIO button. It is sampled through the flash CS pin once
// per second, and only while the RFM69 is not actively receiving a packet.
#ifndef DAVIS_BOOTSEL_POLL_MS
#define DAVIS_BOOTSEL_POLL_MS           1000
#endif
#ifndef DAVIS_LONG_PRESS_MS
#define DAVIS_LONG_PRESS_MS             5000
#endif

// Optional MQTT publisher. This destination is independent of the WeeWX UDP
// listener above. Set DAVIS_MQTT_ENABLED to 1 to use it. The broker may be a
// numeric IPv4 address or a DNS name; username/password may remain empty.
#ifndef DAVIS_MQTT_ENABLED
#define DAVIS_MQTT_ENABLED              0
#endif
#ifndef DAVIS_MQTT_HOST
#define DAVIS_MQTT_HOST                 "192.168.1.100"
#endif
#ifndef DAVIS_MQTT_PORT
#define DAVIS_MQTT_PORT                 1883
#endif
#ifndef DAVIS_MQTT_CLIENT_ID
#define DAVIS_MQTT_CLIENT_ID            "davis-pico2w"
#endif
#ifndef DAVIS_MQTT_USERNAME
#define DAVIS_MQTT_USERNAME             ""
#endif
#ifndef DAVIS_MQTT_PASSWORD
#define DAVIS_MQTT_PASSWORD             ""
#endif
#ifndef DAVIS_MQTT_BASE_TOPIC
#define DAVIS_MQTT_BASE_TOPIC           "davis/pico2w"
#endif
#ifndef DAVIS_MQTT_KEEPALIVE
#define DAVIS_MQTT_KEEPALIVE            60
#endif
#ifndef DAVIS_MQTT_RETRY_MS
#define DAVIS_MQTT_RETRY_MS             15000
#endif

// RFM69 connected to SPI0. These are Pico GPIO numbers, not Arduino D-pins.
// SCK=GPIO2, MOSI=GPIO3, MISO=GPIO4, CS=GPIO5, DIO0/IRQ=GPIO6.
#define DAVIS_RFM69_SPI                 spi0
#define DAVIS_RFM69_SCK_PIN             2
#define DAVIS_RFM69_MOSI_PIN            3
#define DAVIS_RFM69_MISO_PIN            4
#define DAVIS_RFM69_CS_PIN              5
#define DAVIS_RFM69_IRQ_PIN             6

// Optional BME280 on I2C1: SDA=GPIO10, SCL=GPIO11. Set the enable macro to
// zero for boards without a BME280; the radio and UDP receiver still work.
#define DAVIS_BME280_ENABLED            1
#define DAVIS_BME280_I2C                i2c1
#define DAVIS_BME280_SDA_PIN            10
#define DAVIS_BME280_SCL_PIN            11
#define DAVIS_BME280_ADDRESS            0x76

// Station ID is the value in bits 0..2 of the first Davis byte. The existing
// station uses ID 2 (WeeWX channel 3), Vue wind decoding, and the US band.
#define DAVIS_STATION_ID                2
#define DAVIS_STATION_TYPE              0x10
#define DAVIS_FREQ_BAND                 0

// 0 disables radio debug; 1 enables normal debug; 2 enables verbose debug.
#ifndef DAVIS_DEBUG
#define DAVIS_DEBUG                     0
#endif
// Print the original serial-style raw line on USB as well as sending UDP.
#ifndef DAVIS_SERIAL_RAW
#define DAVIS_SERIAL_RAW                0
#endif

// PICO_DEFAULT_LED_PIN is used on non-W boards. Pico W uses its Wi-Fi LED.
#ifdef PICO_DEFAULT_LED_PIN
#define DAVIS_STATUS_LED_PIN            PICO_DEFAULT_LED_PIN
#else
#define DAVIS_STATUS_LED_PIN            25
#endif

#endif // DAVIS_PICO2W_CONFIG_H
