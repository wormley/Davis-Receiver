#pragma once

// Change these values for the installation. Empty SSID entries are ignored.
// Increment this when config.h defaults should replace settings saved on the
// device. The stored schema version is checked during boot.
#define HELTEC_SETTINGS_VERSION 1

#define HELTEC_WIFI_SSID_1 "change-me"
#define HELTEC_WIFI_PSK_1 "change-me"
#define HELTEC_WIFI_SSID_2 ""
#define HELTEC_WIFI_PSK_2 ""
#define HELTEC_WIFI_SSID_3 ""
#define HELTEC_WIFI_PSK_3 ""

// The fallback access point is used when no station can connect, or when all
// configured SSID entries are empty. The values must satisfy WPA2 password rules.
#define HELTEC_PORTAL_SSID "Davis-Setup"
#define HELTEC_PORTAL_PASSWORD "davis1234"

// Automatic portal timing. A portal with no client ever connected retries the
// configured station list every 45 seconds. After a client has connected, the
// portal remains available for five minutes after the last client disconnects.
#define HELTEC_PORTAL_RECHECK_MS 45000
#define HELTEC_PORTAL_INACTIVITY_MS 300000
#define HELTEC_PORTAL_MANUAL_MS 300000
#define HELTEC_LONG_PRESS_MS 5000

#define HELTEC_WEEWX_IP "192.168.1.100"
#define HELTEC_WEEWX_PORT 9753

// Optional MQTT publisher, independent of the WeeWX UDP destination.
#define HELTEC_MQTT_ENABLED 0
#define HELTEC_MQTT_HOST "192.168.1.100"
#define HELTEC_MQTT_PORT 1883
#define HELTEC_MQTT_CLIENT_ID "davis-heltec"
#define HELTEC_MQTT_USERNAME ""
#define HELTEC_MQTT_PASSWORD ""
#define HELTEC_MQTT_BASE_TOPIC "davis/heltec"
#define HELTEC_MQTT_KEEPALIVE 60
#define HELTEC_MQTT_RETRY_MS 15000

#define HELTEC_EXPECTED_TXID 2
#define HELTEC_STATION_TYPE 0x10 // 0x10 = Vue; 0x00 = ISS/other supported types
// 0=US, 1=AU, 2=EU, 3=NZ. Select the band used by the Davis console.
#define HELTEC_FREQUENCY_BAND 0

// Heltec WiFi LoRa 32 V3 (ESP32-S3) board wiring.
#define HELTEC_PIN_VEXT 36
#define HELTEC_PIN_LED 35
#define HELTEC_PIN_OLED_RST 21
#define HELTEC_PIN_I2C_SDA 17
#define HELTEC_PIN_I2C_SCL 18
#define HELTEC_PIN_PRG 0
#define HELTEC_PIN_RADIO_CS 8
#define HELTEC_PIN_RADIO_SCK 9
#define HELTEC_PIN_RADIO_MOSI 10
#define HELTEC_PIN_RADIO_MISO 11
#define HELTEC_PIN_RADIO_RST 12
#define HELTEC_PIN_RADIO_BUSY 13
#define HELTEC_PIN_RADIO_DIO1 14
#define HELTEC_RADIO_DIO2 -1
#define HELTEC_RADIO_DIO3 -1
#define HELTEC_BME280_ENABLED 1
#define HELTEC_BME280_I2C_ADDRESS 0x76
#define HELTEC_OLED_I2C_ADDRESS 0x3c
