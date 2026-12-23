#include <stdio.h>
#include <string.h>
#include "app_state.h"
#include "bme280.h"
#include "config.h"
#include "davis_receiver.h"
#include "display.h"
#include "i2c_bus.h"
#include "mqtt_observation.h"
#include "mqtt_sender.h"
#include "settings.h"
#include "uart_log.h"
#include "udp_sender.h"
#include "udp_protocol.h"
#include "wifi_manager.h"
#include "driver/gpio.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"

static DavisReceiver receiver;
static UdpSender udp_sender;
static MqttSender mqtt_sender;
static MqttConfig mqtt_config;
static OledDisplay display;
static Bme280 bme280;
static i2c_master_bus_handle_t i2c_bus = nullptr;
static bool bme_available = false;
static bool display_available = false;

static void radio_task(void *) {
    receiver.run(&udp_sender, &mqtt_sender, wifi_manager.expected_txid());
    vTaskDelete(nullptr);
}

static void wifi_task(void *) {
    wifi_manager.run();
    vTaskDelete(nullptr);
}

static void mqtt_task(void *) {
    for (;;) {
        mqtt_sender.poll(wifi_manager.connected());
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

static void send_bme_udp(const Bme280Reading &reading) {
    uint8_t frame[DAVIS_UDP_BME280_FRAME_SIZE] = {};
    const float values[] = {reading.temperature_c, reading.humidity, reading.pressure_hpa};
    for (size_t i = 0; i < 3; ++i) {
        uint32_t bits;
        memcpy(&bits, &values[i], sizeof(bits));
        davis_put_u32(frame + DAVIS_UDP_HEADER_SIZE + i * 4, bits);
    }
    davis_udp_finish_frame(frame, DAVIS_UDP_TYPE_BME280, 0,
                           DAVIS_UDP_BME280_PAYLOAD_SIZE, state_next_sequence());
    udp_sender.send(frame, sizeof(frame));
    if (mqtt_sender.enabled()) {
        char payload[256] = {};
        davis_mqtt_observation::append(
            payload, sizeof(payload), "extraTemp1=%.2f,extraHumid1=%.1f,pressure=%.2f",
            reading.temperature_c, reading.humidity, reading.pressure_hpa);
        mqtt_sender.publish("/environment", payload);
    }
}

static void display_task(void *) {
    bool previous_button = false;
    bool long_press_handled = false;
    bool status_page = false;
    TickType_t button_pressed_at = 0;
    TickType_t last_toggle = 0;
    TickType_t last_bme = 0;
    for (;;) {
        const TickType_t now = xTaskGetTickCount();
        const bool button = gpio_get_level(static_cast<gpio_num_t>(HELTEC_PIN_PRG)) == 0;
        if (button && !previous_button) {
            button_pressed_at = now;
            long_press_handled = false;
        }
        if (button && !long_press_handled &&
            now - button_pressed_at >= pdMS_TO_TICKS(HELTEC_LONG_PRESS_MS)) {
            // A long PGM press is a portal request, not another page toggle.
            // WifiManager interrupts any station attempt and keeps this AP for
            // the configured manual interval regardless of station state.
            wifi_manager.request_portal(HELTEC_PORTAL_MANUAL_MS);
            long_press_handled = true;
        }
        // Catch a press whose threshold elapsed between two display-task
        // samples; the release edge must not turn it into a page toggle.
        if (!button && previous_button && !long_press_handled &&
            now - button_pressed_at >= pdMS_TO_TICKS(HELTEC_LONG_PRESS_MS)) {
            wifi_manager.request_portal(HELTEC_PORTAL_MANUAL_MS);
            long_press_handled = true;
        }
        if (!button && previous_button && !long_press_handled &&
            now - last_toggle > pdMS_TO_TICKS(300)) {
            // Short presses still switch pages, now on release so holding the
            // button for the portal gesture does not also change the page.
            status_page = !status_page;
            last_toggle = now;
        }
        previous_button = button;

        if (bme_available && now - last_bme >= pdMS_TO_TICKS(2000)) {
            Bme280Reading reading;
            if (bme280.read(&reading)) {
                state_set_environment(reading.temperature_c, reading.humidity, reading.pressure_hpa);
                send_bme_udp(reading);
            }
            last_bme = now;
        }
        ReadingData readings;
        WifiStatus wifi;
        state_readings(&readings);
        wifi_manager.status(&wifi);
        if (display_available) {
            if (status_page) display.status_page(readings, wifi);
            else display.readings_page(readings, wifi);
        }
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}

extern "C" void app_main(void) {
    esp_err_t nvs_result = nvs_flash_init();
    if (nvs_result == ESP_ERR_NVS_NO_FREE_PAGES || nvs_result == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        nvs_result = nvs_flash_init();
    }
    ESP_ERROR_CHECK(nvs_result);
    state_reset_readings();
    if (!heltec_settings_load()) log_line("Using compile-time settings; NVS is unavailable");

    // Vext is active low on the Heltec WiFi LoRa 32 V3 and powers the onboard
    // OLED. An external BME280 uses the board's 3.3 V rail instead. The SX1262
    // is independently powered.
    gpio_reset_pin(static_cast<gpio_num_t>(HELTEC_PIN_VEXT));
    gpio_set_direction(static_cast<gpio_num_t>(HELTEC_PIN_VEXT), GPIO_MODE_OUTPUT);
    gpio_set_level(static_cast<gpio_num_t>(HELTEC_PIN_VEXT), 0);
    gpio_reset_pin(static_cast<gpio_num_t>(HELTEC_PIN_LED));
    gpio_set_direction(static_cast<gpio_num_t>(HELTEC_PIN_LED), GPIO_MODE_OUTPUT);
    gpio_set_level(static_cast<gpio_num_t>(HELTEC_PIN_LED), 0);
    gpio_set_direction(static_cast<gpio_num_t>(HELTEC_PIN_PRG), GPIO_MODE_INPUT);
    gpio_set_pull_mode(static_cast<gpio_num_t>(HELTEC_PIN_PRG), GPIO_PULLUP_ONLY);

    display_available = i2c_bus_create(&i2c_bus) && display.begin(i2c_bus);
    if (!display_available) log_line("SSD1306 initialization failed");
    if (i2c_bus != nullptr && heltec_settings().bme_enabled) {
        bme_available = bme280.begin(i2c_bus, HELTEC_BME280_I2C_ADDRESS);
        log_line("BME280 %s", bme_available ? "found" : "not found");
    } else if (!heltec_settings().bme_enabled) {
        log_line("BME280 disabled by settings");
    }

    const bool wifi_initialized = wifi_manager.init();
    if (!wifi_initialized) {
        log_line("WiFi manager initialization failed");
    } else if (!udp_sender.configure(wifi_manager.weewx_address(), wifi_manager.weewx_port())) {
        log_line("UDP destination configuration failed");
    }

    const HeltecSettings &settings = heltec_settings();
    mqtt_config.enabled = settings.mqtt_enabled;
    mqtt_config.host = settings.mqtt_host;
    mqtt_config.port = settings.mqtt_port;
    mqtt_config.client_id = settings.mqtt_client_id;
    mqtt_config.username = settings.mqtt_username;
    mqtt_config.password = settings.mqtt_password;
    mqtt_config.base_topic = settings.mqtt_base_topic;
    mqtt_config.keepalive = settings.mqtt_keepalive;
    mqtt_config.retry_ms = settings.mqtt_retry_ms;
    mqtt_sender.begin(mqtt_config);

    xTaskCreate(radio_task, "davis-radio", 8192, nullptr, 10, nullptr);
    if (wifi_initialized) xTaskCreate(wifi_task, "davis-wifi", 4096, nullptr, 5, nullptr);
    if (wifi_initialized && mqtt_sender.enabled())
        xTaskCreate(mqtt_task, "davis-mqtt", 4096, nullptr, 4, nullptr);
    // The task also services BME280 when no OLED is fitted.
    xTaskCreate(display_task, "davis-display", 4096, nullptr, 3, nullptr);
    log_line("Heltec Davis receiver application started");
}
