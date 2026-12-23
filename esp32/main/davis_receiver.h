#pragma once

#include <stddef.h>
#include <stdint.h>
#include "udp_sender.h"
#include "mqtt_observation.h"

class EspHal;
class MqttSender;
class Module;
class SX1262;

class DavisReceiver {
public:
    DavisReceiver() = default;
    ~DavisReceiver();

    bool begin(int expected_txid);
    void run(UdpSender *udp, MqttSender *mqtt, int expected_txid);

private:
    struct Station {
        int64_t last_rx_us = 0;
        int64_t interval_us = 0;
        uint32_t lost_sequence = 0;
        uint32_t packets = 0;
        uint32_t lost = 0;
        uint8_t channel = 0;
    };
    struct Weather {
        float wind_speed = 0;
        float wind_direction = 0;
        float rain_rate = 0;
        float uv = -1;
        float solar = -1;
        float temperature_c = -999;
        float humidity = -999;
    };

    EspHal *hal_ = nullptr;
    Module *module_ = nullptr;
    SX1262 *radio_ = nullptr;
    UdpSender *udp_ = nullptr;
    MqttSender *mqtt_ = nullptr;
    davis_mqtt_observation::Observation mqtt_observation_;
    Station station_;
    Weather weather_;
    int expected_txid_ = 2;
    uint8_t search_channel_ = 0;

    bool tune(size_t channel);
    bool receive_and_handle();
    bool handle_packet(const uint8_t *data, size_t length, int rssi, uint8_t channel);
    void send_davis(const uint8_t *packet, size_t length, int rssi, uint8_t channel);
    void send_mqtt_davis(const uint8_t *packet, size_t length, int rssi, uint8_t channel);
    void mark_missed(int64_t now_us);
    void update_weather(const uint8_t *packet);
};
