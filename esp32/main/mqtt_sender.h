#pragma once

#include <stddef.h>
#include <stdint.h>
#include "lwip/apps/mqtt.h"
#include "lwip/ip_addr.h"
#ifdef ESP_PLATFORM
#include "freertos/semphr.h"
#endif

struct MqttConfig {
    bool enabled = false;
    const char *host = nullptr;
    uint16_t port = 1883;
    const char *client_id = nullptr;
    const char *username = nullptr;
    const char *password = nullptr;
    const char *base_topic = nullptr;
    uint16_t keepalive = 60;
    uint32_t retry_ms = 15000;
};

class MqttSender {
public:
    MqttSender();
    ~MqttSender();

    bool begin(const MqttConfig &config);
    void poll(bool link_up);
    bool publish(const char *suffix, const char *payload);
    bool connected() const { return connected_; }
    bool enabled() const { return enabled_; }

private:
    MqttConfig config_;
    mqtt_client_t *client_;
    bool enabled_;
    volatile bool connected_;
    uint32_t last_attempt_ms_;
    bool attempt_made_;
#ifdef ESP_PLATFORM
    SemaphoreHandle_t mutex_;
#endif

    bool connect();
    void disconnect();
    bool resolve(const char *host, ip_addr_t *address);
    uint32_t now_ms() const;
    void lock();
    void unlock();

    static void connection_callback(mqtt_client_t *client, void *arg,
                                    mqtt_connection_status_t status);
    static void dns_callback(const char *name, const ip_addr_t *address, void *arg);
};
