#include "mqtt_sender.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "lwip/dns.h"
#include "lwip/err.h"
#ifndef ESP_PLATFORM
#include "pico/cyw43_arch.h"
#include "pico/stdlib.h"
#else
#include "esp_timer.h"
#include "freertos/task.h"
#include "lwip/tcpip.h"
#endif

namespace {
void mqtt_log(const char *format, ...) {
    va_list args;
    va_start(args, format);
    vprintf(format, args);
    va_end(args);
    putchar('\n');
}

struct DnsWait {
    ip_addr_t address;
    volatile bool done;
    bool success;
};

void mqtt_delay(uint32_t milliseconds) {
#ifdef ESP_PLATFORM
    vTaskDelay(pdMS_TO_TICKS(milliseconds));
#else
    sleep_ms(milliseconds);
    cyw43_arch_poll();
#endif
}
}

MqttSender::MqttSender()
    : client_(nullptr), enabled_(false), connected_(false),
      last_attempt_ms_(0), attempt_made_(false)
#ifdef ESP_PLATFORM
      , mutex_(nullptr)
#endif
{
}

MqttSender::~MqttSender() {
    if (client_ != nullptr) {
        lock();
        mqtt_disconnect(client_);
        mqtt_client_free(client_);
        unlock();
        client_ = nullptr;
    }
#ifdef ESP_PLATFORM
    if (mutex_ != nullptr) {
        vSemaphoreDelete(mutex_);
        mutex_ = nullptr;
    }
#endif
}

uint32_t MqttSender::now_ms() const {
#ifdef ESP_PLATFORM
    return static_cast<uint32_t>(esp_timer_get_time() / 1000);
#else
    return to_ms_since_boot(get_absolute_time());
#endif
}

void MqttSender::lock() {
#ifdef ESP_PLATFORM
    LOCK_TCPIP_CORE();
#else
    cyw43_arch_lwip_begin();
#endif
}

void MqttSender::unlock() {
#ifdef ESP_PLATFORM
    UNLOCK_TCPIP_CORE();
#else
    cyw43_arch_lwip_end();
#endif
}

bool MqttSender::begin(const MqttConfig &config) {
    if (client_ != nullptr) return false;
    config_ = config;
    enabled_ = config_.enabled;
    if (!enabled_) return true;
    if (config_.host == nullptr || config_.host[0] == '\0' ||
        config_.client_id == nullptr || config_.client_id[0] == '\0' ||
        config_.base_topic == nullptr || config_.base_topic[0] == '\0') {
        enabled_ = false;
        mqtt_log("MQTT: incomplete configuration; sender disabled");
        return false;
    }
#ifdef ESP_PLATFORM
    if (mutex_ == nullptr) {
        mutex_ = xSemaphoreCreateMutex();
        if (mutex_ == nullptr) return false;
    }
#endif
    lock();
    client_ = mqtt_client_new();
    unlock();
    if (client_ == nullptr) {
        mqtt_log("MQTT: could not allocate client");
        return false;
    }
    attempt_made_ = false;
    connected_ = false;
    mqtt_log("MQTT: configured for %s:%u, topic %s", config_.host,
             static_cast<unsigned>(config_.port), config_.base_topic);
    return true;
}

void MqttSender::dns_callback(const char *, const ip_addr_t *address, void *arg) {
    DnsWait *wait = static_cast<DnsWait *>(arg);
    if (address != nullptr) {
        wait->address = *address;
        wait->success = true;
    }
    wait->done = true;
}

bool MqttSender::resolve(const char *host, ip_addr_t *address) {
    if (ipaddr_aton(host, address)) return true;
    DnsWait wait = {};
    lock();
    const err_t result = dns_gethostbyname(host, &wait.address, dns_callback, &wait);
    unlock();
    if (result == ERR_OK) {
        *address = wait.address;
        return true;
    }
    if (result != ERR_INPROGRESS) return false;
    for (int i = 0; i < 100 && !wait.done; ++i) mqtt_delay(20);
    if (!wait.done || !wait.success) return false;
    *address = wait.address;
    return true;
}

bool MqttSender::connect() {
    if (!enabled_ || client_ == nullptr) return false;
    attempt_made_ = true;
    last_attempt_ms_ = now_ms();
    ip_addr_t address;
    if (!resolve(config_.host, &address)) {
        mqtt_log("MQTT: could not resolve %s", config_.host);
        return false;
    }
    mqtt_connect_client_info_t info;
    memset(&info, 0, sizeof(info));
    info.client_id = config_.client_id;
    info.client_user = (config_.username != nullptr && config_.username[0] != '\0')
                           ? config_.username : nullptr;
    info.client_pass = (config_.password != nullptr && config_.password[0] != '\0')
                           ? config_.password : nullptr;
    info.keep_alive = config_.keepalive;
    lock();
    const err_t result = mqtt_client_connect(client_, &address, config_.port,
                                              connection_callback, this, &info);
    unlock();
    if (result != ERR_OK) mqtt_log("MQTT: connect returned %d", result);
    return result == ERR_OK;
}

void MqttSender::connection_callback(mqtt_client_t *, void *arg,
                                     mqtt_connection_status_t status) {
    MqttSender *self = static_cast<MqttSender *>(arg);
    if (status == MQTT_CONNECT_ACCEPTED) {
        self->connected_ = true;
        mqtt_log("MQTT: connected to %s", self->config_.host);
    } else {
        self->connected_ = false;
        self->last_attempt_ms_ = self->now_ms();
        self->attempt_made_ = true;
        mqtt_log("MQTT: disconnected/status %d", static_cast<int>(status));
    }
}

void MqttSender::disconnect() {
    if (client_ != nullptr) {
        lock();
        mqtt_disconnect(client_);
        unlock();
    }
    connected_ = false;
    attempt_made_ = true;
    last_attempt_ms_ = now_ms();
}

void MqttSender::poll(bool link_up) {
    if (!enabled_ || client_ == nullptr) return;
    if (!link_up) {
        if (connected_) disconnect();
        return;
    }
    if (connected_) return;
    const uint32_t now = now_ms();
    if (!attempt_made_ || static_cast<uint32_t>(now - last_attempt_ms_) >= config_.retry_ms)
        connect();
}

bool MqttSender::publish(const char *suffix, const char *payload) {
    if (!enabled_ || client_ == nullptr || suffix == nullptr || payload == nullptr) return false;
    const size_t payload_length = strlen(payload);
    if (payload_length > 512) return false;
    char topic[192];
    const int topic_length = snprintf(topic, sizeof(topic), "%s%s", config_.base_topic, suffix);
    if (topic_length < 0 || static_cast<size_t>(topic_length) >= sizeof(topic)) return false;
#ifdef ESP_PLATFORM
    if (mutex_ == nullptr || xSemaphoreTake(mutex_, 0) != pdTRUE) return false;
#endif
    lock();
    bool result = false;
    if (mqtt_client_is_connected(client_)) {
        const err_t error = mqtt_publish(client_, topic, payload,
                                         static_cast<u16_t>(payload_length), 0, 0,
                                         nullptr, nullptr);
        result = error == ERR_OK;
        if (!result) mqtt_log("MQTT: publish returned %d", error);
    }
    unlock();
#ifdef ESP_PLATFORM
    xSemaphoreGive(mutex_);
#endif
    return result;
}
