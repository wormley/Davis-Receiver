#include <math.h>
#include <stdint.h>
#include <string.h>

#include "pico/stdlib.h"
#include "pico/cyw43_arch.h"
#include "hardware/watchdog.h"

#include "DavisRFM69.h"
#include "pico2w/bme280.h"
#include "pico2w/bootsel.h"
#include "pico2w/mqtt_observation.h"
#include "pico2w/mqtt_sender.h"
#include "pico2w/pico_compat.h"
#include "pico2w/portal.h"
#include "pico2w/settings.h"
#include "pico2w/udp_protocol.h"
#include "pico2w/udp_sender.h"
#include "pico2w/web_server.h"

namespace {

Station stations[1] = {
    {DAVIS_STATION_ID, DAVIS_STATION_TYPE, true, 0}
};

DavisRFM69 radio(SPI_CS, RF69_IRQ_PIN, RF69_IRQ_NUM);
UdpSender udp;
DavisPortal portal(udp);
MqttSender mqtt;
davis_mqtt_observation::Observation mqtt_observation;
MqttConfig mqtt_config;

Bme280 bme(DAVIS_BME280_I2C, DAVIS_BME280_SDA_PIN,
           DAVIS_BME280_SCL_PIN, DAVIS_BME280_ADDRESS);
bool bme_ready = false;

uint8_t sequence = 0;
bool led_state = false;
uint32_t blink_counter = 0;

uint32_t millis_since_boot(void) {
    return to_ms_since_boot(get_absolute_time());
}

void set_status_led(bool on) {
#if defined(PICO_CYW43_SUPPORTED) && PICO_CYW43_SUPPORTED
    if (!udp.initialized()) return;
    cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, on);
#else
    gpio_put(DAVIS_STATUS_LED_PIN, on);
#endif
    led_state = on;
}

void put_float_le(uint8_t *destination, float value) {
    static_assert(sizeof(float) == 4, "UDP protocol requires 32-bit float");
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    davis_put_u32(destination, bits);
}

void send_davis_packet(RadioData *rd) {
    byte *packet = rd->packet;
    const byte id = packet[0] & 0x07;
    const int station_index = radio.findStation(id);
    if (station_index < 0) return;

    const uint32_t packets = radio.stations[station_index].packets;
    const uint32_t lost = radio.stations[station_index].lostPackets;
    uint8_t frame[DAVIS_UDP_DAVIS_FRAME_SIZE];
    memcpy(frame + DAVIS_UDP_HEADER_SIZE, packet, DAVIS_PACKET_LEN);

    // RadioData::rssi is the positive magnitude used by the original sketch;
    // the wire protocol carries conventional signed dBm.
    davis_put_u16(frame + 18, (uint16_t)(-(int16_t)rd->rssi));
    davis_put_u32(frame + 20, packets);
    davis_put_u32(frame + 24, lost);
    frame[28] = rd->channel;
    frame[29] = 0;
    davis_udp_finish_frame(frame, DAVIS_UDP_TYPE_DAVIS,
                           (packet[0] & 0x08) ? DAVIS_UDP_FLAG_BATTERY_LOW : 0,
                           DAVIS_UDP_DAVIS_PAYLOAD_SIZE, sequence++);

    if (udp.ready()) udp.send(frame, sizeof(frame));

    mqtt_observation.update(packet, DAVIS_PACKET_LEN, DAVIS_STATION_TYPE);
    char description[32] = {};
    snprintf(description, sizeof(description), "RX %02X %02X %02X", packet[0], packet[1], packet[2]);
    davis_web_state_davis(mqtt_observation, -(int)rd->rssi, packets, lost, description);
    if (mqtt.enabled()) {
        char payload[512] = {};
        char packet_hex[DAVIS_PACKET_LEN * 2 + 1] = {};
        for (uint8_t i = 0; i < DAVIS_PACKET_LEN; ++i)
            snprintf(packet_hex + i * 2, 3, "%02X", packet[i]);
        davis_mqtt_observation::append(
            payload, sizeof(payload),
            "txid=%u,rssi=%d,packets=%lu,lost=%lu,channel=%u,packet=%s",
            static_cast<unsigned>(id), -(int)rd->rssi,
            static_cast<unsigned long>(packets), static_cast<unsigned long>(lost),
            static_cast<unsigned>(rd->channel), packet_hex);
        mqtt_observation.append_keyword(payload, sizeof(payload));
        mqtt.publish("/davis", payload);
    }

#if DAVIS_SERIAL_RAW
    // Keep a USB diagnostic compatible with the old rfmdavis.py input format.
    printf("%lu: ", (unsigned long)(time_us_64() / 1000));
    for (uint8_t i = 0; i < DAVIS_PACKET_LEN; ++i) printf("%02X", packet[i]);
    printf(" %lu %lu %.2f %d %s msg.ID=%u\n",
           (unsigned long)packets, (unsigned long)lost,
           (packets + lost) ? 100.0 * packets / (packets + lost) : 0.0,
           -(int)rd->rssi, (packet[0] & 0x08) ? "err" : "ok", id);
#endif
}

void send_bme_reading(void) {
    float temperature;
    float humidity;
    float pressure;
    if (!bme_ready || !davis_settings().bme_enabled || !bme.read(temperature, humidity, pressure)) return;
    davis_web_state_environment(temperature, humidity, pressure);

    uint8_t frame[DAVIS_UDP_BME280_FRAME_SIZE];
    put_float_le(frame + 8, temperature);
    put_float_le(frame + 12, humidity);
    put_float_le(frame + 16, pressure);
    davis_udp_finish_frame(frame, DAVIS_UDP_TYPE_BME280, 0,
                           DAVIS_UDP_BME280_PAYLOAD_SIZE, sequence++);
    if (udp.ready()) udp.send(frame, sizeof(frame));
    if (mqtt.enabled()) {
        char payload[256] = {};
        davis_mqtt_observation::append(
            payload, sizeof(payload), "extraTemp1=%.2f,extraHumid1=%.1f,pressure=%.2f",
            temperature, humidity, pressure);
        mqtt.publish("/environment", payload);
    }
}

void service_radio_queue(void) {
    while (radio.qLen > 0) {
        --radio.qLen;
        RadioData *rd = &radio.packetFifo[radio.packetOut];
        if (++radio.packetOut == FIFO_SIZE) radio.packetOut = 0;
        send_davis_packet(rd);
    }
}

// Try the complete station list after a portal closes. Portal retries use a
// shorter connection timeout so a bad credential cannot keep the AP absent for
// an entire normal failover cycle.
bool retry_wifi_after_portal(UdpSender &sender, size_t &credential_index) {
    const size_t count = davis_wifi_credential_count();
    if (count == 0) return false;
    for (size_t i = 0; i < count; ++i) {
        const size_t index = (credential_index + i) % count;
        const DavisWifiCredential *credential = davis_wifi_credential_at(index);
        if (credential != NULL &&
            sender.begin(*credential, DAVIS_PORTAL_RETRY_CONNECT_TIMEOUT_MS)) {
            credential_index = index;
            davis_web_server().start();
            printf("Wi-Fi connected to %s after portal; WeeWX UDP endpoint %s:%d\n",
                   credential->ssid, davis_settings().weewx_address, davis_settings().weewx_port);
            return true;
        }
        printf("Wi-Fi connection failed for %s during portal retry\n",
               credential ? credential->ssid : "(invalid credential)");
    }
    return false;
}

} // namespace

int main(void) {
    stdio_init_all();
    sleep_ms(1000);
    if (!davis_settings_load())
        printf("Using compile-time settings; persistent settings were unavailable or version changed\n");

#if !defined(PICO_CYW43_SUPPORTED) || !PICO_CYW43_SUPPORTED
    gpio_init(DAVIS_STATUS_LED_PIN);
    gpio_set_dir(DAVIS_STATUS_LED_PIN, GPIO_OUT);
#endif
    set_status_led(false);

    DavisRFM69::stations = stations;
    DavisRFM69::numStations = sizeof(stations) / sizeof(Station);
    DavisRFM69::debug = DAVIS_DEBUG;
    radio.initialize(DAVIS_FREQ_BAND);
    radio.setBandwidth(RF69_DAVIS_BW_WIDE);

    if (davis_settings().bme_enabled) {
        bme_ready = bme.begin();
        if (!bme_ready) printf("BME280 not found; continuing without it\n");
    } else printf("BME280 disabled by settings\n");

    printf("Feather-Davis RP2350 receiver started\n");
    uint32_t last_wifi_attempt = 0;
    uint32_t last_bme_reading = 0;
    uint32_t last_bootsel_poll = 0;
    uint32_t bootsel_pressed_at = 0;
    size_t wifi_credential_index = 0;
    size_t wifi_failures = 0;
    bool wifi_was_connected = false;
    bool mqtt_started = false;
    bool bootsel_previous = false;
    bool bootsel_long_handled = false;
    bool portal_request = false;
    bool reboot_pending = false;
    uint32_t reboot_started = 0;

    const DavisSettings &settings = davis_settings();
    mqtt_config.enabled = settings.mqtt_enabled;
    mqtt_config.host = settings.mqtt_host;
    mqtt_config.port = settings.mqtt_port;
    mqtt_config.client_id = settings.mqtt_client_id;
    mqtt_config.username = settings.mqtt_username;
    mqtt_config.password = settings.mqtt_password;
    mqtt_config.base_topic = settings.mqtt_base_topic;
    mqtt_config.keepalive = settings.mqtt_keepalive;
    mqtt_config.retry_ms = settings.mqtt_retry_ms;
    if (!udp.configure(settings.weewx_address, settings.weewx_port))
        printf("Invalid WeeWX UDP destination; using sender defaults\n");
    if (!udp.initialize()) printf("Wi-Fi initialization failed\n");
    else if (!davis_web_server().start()) printf("Web server initialization failed\n");

    while (true) {
        const uint32_t now = millis_since_boot();
        if (davis_web_server().reboot_requested() && !reboot_pending) {
            reboot_pending = true;
            reboot_started = now;
        }
        if (reboot_pending && now - reboot_started >= 1000) watchdog_reboot(0, 0, 0);
        // BOOTSEL is sampled slowly because reading it briefly floats the
        // flash CS pin and disables interrupts. Do not sample during an active
        // RF receive window; this keeps the radio path ahead of portal work.
        if (now - last_bootsel_poll >= DAVIS_BOOTSEL_POLL_MS &&
            radio.mode != SM_RECEIVING) {
            last_bootsel_poll = now;
            const bool pressed = davis_bootsel_pressed();
            if (pressed && !bootsel_previous) {
                bootsel_pressed_at = now;
                bootsel_long_handled = false;
            }
            if (pressed && !bootsel_long_handled &&
                now - bootsel_pressed_at >= DAVIS_LONG_PRESS_MS) {
                portal_request = true;
                bootsel_long_handled = true;
            }
            // A press can cross the threshold between two slow samples. Catch
            // that case on the release edge instead of losing the gesture.
            if (!pressed && bootsel_previous && !bootsel_long_handled &&
                now - bootsel_pressed_at >= DAVIS_LONG_PRESS_MS) {
                portal_request = true;
                bootsel_long_handled = true;
            }
            bootsel_previous = pressed;
        }

        if (portal_request) {
            portal_request = false;
            if (portal.start(true, now, DAVIS_PORTAL_MANUAL_MS)) {
                wifi_was_connected = false;
                wifi_failures = 0;
                last_wifi_attempt = now;
            }
        }

        bool close_portal = false;
        if (portal.active()) {
            portal.poll(now);
            close_portal = portal.manual_expired() || portal.inactivity_expired() ||
                (davis_wifi_credential_count() > 0 && portal.retry_requested() &&
                 !portal.client_connected());
        }
        if (close_portal) {
            portal.stop();
            wifi_was_connected = false;
            wifi_failures = 0;
            last_wifi_attempt = 0;
            if (retry_wifi_after_portal(udp, wifi_credential_index)) {
                wifi_was_connected = true;
            } else {
                // No configured network, or every retry failed: resume the AP.
                if (!portal.start(false, now, DAVIS_PORTAL_MANUAL_MS))
                    printf("Pico portal restart failed\n");
            }
            last_wifi_attempt = now;
        }

        const bool wifi_retry_due = last_wifi_attempt == 0 ||
            now - last_wifi_attempt >= DAVIS_UDP_RETRY_MS;
        if (!portal.active() && wifi_retry_due && (!udp.ready() || !udp.link_up())) {
            last_wifi_attempt = now;
            const size_t count = davis_wifi_credential_count();
            if (count == 0) {
                printf("No Wi-Fi SSIDs configured; starting captive portal\n");
                if (!portal.start(false, now, DAVIS_PORTAL_MANUAL_MS))
                    printf("Pico portal start failed\n");
            } else {
                if (wifi_was_connected) {
                    // A previously working network is lost: try the next
                    // credential before returning to the first one.
                    wifi_credential_index = (wifi_credential_index + 1) % count;
                    wifi_failures = 0;
                }
                const DavisWifiCredential *credential =
                    davis_wifi_credential_at(wifi_credential_index);
                if (credential != NULL && udp.begin(*credential)) {
                    davis_web_server().start();
                    printf("Wi-Fi connected to %s; WeeWX UDP endpoint %s:%d\n",
                           credential->ssid, davis_settings().weewx_address, davis_settings().weewx_port);
                    wifi_was_connected = true;
                    wifi_failures = 0;
                } else {
                    printf("Wi-Fi connection failed for %s; trying next credential\n",
                           credential ? credential->ssid : "(invalid credential)");
                    wifi_was_connected = false;
                    wifi_credential_index = (wifi_credential_index + 1) % count;
                    if (++wifi_failures >= count) {
                        wifi_failures = 0;
                        if (!portal.start(false, now, DAVIS_PORTAL_MANUAL_MS))
                            printf("Pico portal start failed\n");
                    }
                }
            }
        }
        // Wi-Fi initialization is shared by UdpSender and the portal. Allocate
        // the MQTT client only after initialization and a usable link exist.
        if (!mqtt_started && udp.link_up())
            mqtt_started = mqtt.begin(mqtt_config);
        udp.poll();
        mqtt.poll(udp.link_up());

        service_radio_queue();

        if (radio.mode == SM_RECEIVING) {
            set_status_led(true);
        } else if (radio.mode == SM_SEARCHING) {
            if (++blink_counter % 100 == 0) set_status_led(!led_state);
        } else {
            set_status_led(false);
        }

        if (bme_ready && davis_settings().bme_enabled &&
            (last_bme_reading == 0 || now - last_bme_reading >= 2000)) {
            last_bme_reading = now;
            send_bme_reading();
        }

        radio.loop();
    }
}
