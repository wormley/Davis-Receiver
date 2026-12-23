#pragma once

#include <stddef.h>
#include <stdint.h>
#include "data_types.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "esp_netif.h"
#include "esp_http_server.h"
#include "nvs.h"

class WifiManager {
public:
    WifiManager() = default;
    bool init();
    void run();
    void request_portal(uint32_t duration_ms);
    bool connected() const { return connected_; }
    void status(WifiStatus *destination);
    int expected_txid() const { return expected_txid_; }
    const char *weewx_address() const { return weewx_ip_; }
    uint16_t weewx_port() const { return weewx_port_; }

private:
    struct Credential {
        char ssid[33] = {};
        char psk[65] = {};
        bool open = false;
    };

    static constexpr EventBits_t connected_bit = 1 << 0;
    static constexpr EventBits_t failed_bit = 1 << 1;
    static constexpr EventBits_t portal_request_bit = 1 << 2;

    Credential credentials_[3];
    size_t credential_count_ = 0;
    size_t current_credential_ = 0;
    size_t failed_attempts_ = 0;
    EventGroupHandle_t events_ = nullptr;
    esp_netif_t *sta_netif_ = nullptr;
    esp_netif_t *ap_netif_ = nullptr;
    httpd_handle_t server_ = nullptr;
    TaskHandle_t dns_task_ = nullptr;
    portMUX_TYPE status_mux_ = portMUX_INITIALIZER_UNLOCKED;
    portMUX_TYPE portal_mux_ = portMUX_INITIALIZER_UNLOCKED;
    volatile bool connected_ = false;
    volatile bool portal_active_ = false;
    volatile bool manual_portal_requested_ = false;
    uint32_t manual_portal_duration_ms_ = 0;
    bool manual_portal_ = false;
    TickType_t portal_started_ = 0;
    TickType_t manual_started_ = 0;
    TickType_t last_ap_client_change_ = 0;
    int ap_sta_count_ = 0;
    bool ap_client_seen_ = false;
    int expected_txid_ = 2;
    char weewx_ip_[16] = "192.168.1.100";
    uint16_t weewx_port_ = 9753;
    char current_ssid_[33] = {};
    char current_ip_[16] = {};
    char portal_ssid_[33] = "Davis-Setup";

    void start_http_server();
    bool start_station(size_t index);
    void start_portal(bool manual = false);
    void stop_portal();
    bool consume_portal_request();
    void publish_status();
    void dns_loop();

    static void event_handler(void *argument, esp_event_base_t base, int32_t id, void *data);
    static esp_err_t http_root(httpd_req_t *request);
    static esp_err_t http_status(httpd_req_t *request);
    static esp_err_t http_config(httpd_req_t *request);
    static esp_err_t http_save(httpd_req_t *request);
    static void dns_entry(void *argument);
};

extern WifiManager wifi_manager;
