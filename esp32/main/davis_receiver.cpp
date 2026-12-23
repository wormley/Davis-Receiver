#include "davis_receiver.h"

#include <RadioLib.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "app_state.h"
#include "config.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "frequencies.h"
#include "mqtt_sender.h"
#include "uart_log.h"
#include "udp_protocol.h"

namespace {
uint8_t reverse_bits(uint8_t value) {
    value = ((value & 0xF0) >> 4) | ((value & 0x0F) << 4);
    value = ((value & 0xCC) >> 2) | ((value & 0x33) << 2);
    value = ((value & 0xAA) >> 1) | ((value & 0x55) << 1);
    return value;
}

uint16_t crc16(const uint8_t *data, size_t length, uint16_t crc = 0) {
    while (length--) {
        crc ^= (uint16_t)*data++ << 8;
        for (int bit = 0; bit < 8; ++bit)
            crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x1021)
                                 : (uint16_t)(crc << 1);
    }
    return crc;
}

uint16_t word(uint8_t high, uint8_t low) {
    return (uint16_t(high) << 8) | low;
}
}

DavisReceiver::~DavisReceiver() {
    delete radio_;
    delete module_;
    delete hal_;
}

bool DavisReceiver::begin(int expected_txid) {
    expected_txid_ = expected_txid;
    hal_ = new EspHal(HELTEC_PIN_RADIO_SCK, HELTEC_PIN_RADIO_MISO,
                      HELTEC_PIN_RADIO_MOSI);
    module_ = new Module(hal_, HELTEC_PIN_RADIO_CS, HELTEC_PIN_RADIO_DIO1,
                         HELTEC_PIN_RADIO_RST, HELTEC_PIN_RADIO_BUSY);
    radio_ = new SX1262(module_);
    if (hal_ == nullptr || module_ == nullptr || radio_ == nullptr) return false;

    // Heltec WiFi LoRa 32 V3 uses a 1.8 V TCXO on the SX1262.
    radio_->tcxoVoltage = Voltage1V8;
    ConfigFSK_t config;
    config.frequency = davis_frequency_hz(HELTEC_FREQUENCY_BAND, 0);
    config.bitRate = 19200;
    config.frequencyDeviation = 9900;
    config.receiverBandwidth = 50000;
    config.preambleLength = 32;
    config.power = 10;
    int16_t status = radio_->beginFSK(config);
    if (status != RADIOLIB_ERR_NONE) {
        log_line("SX1262 beginFSK failed: %d", status);
        return false;
    }
    uint8_t sync[] = {0xCB, 0x89};
    status = radio_->setSyncWord(sync, sizeof(sync));
    if (status == RADIOLIB_ERR_NONE) status = radio_->setCRC(0);
    if (status == RADIOLIB_ERR_NONE) status = radio_->setWhitening(false);
    if (status == RADIOLIB_ERR_NONE) status = radio_->setDataShaping(RADIOLIB_SHAPING_0_5);
    if (status == RADIOLIB_ERR_NONE) status = radio_->variablePacketLengthMode(255);
    if (status != RADIOLIB_ERR_NONE) {
        log_line("SX1262 Davis configuration failed: %d", status);
        return false;
    }
    return tune(0);
}

bool DavisReceiver::tune(size_t channel) {
    const size_t count = davis_frequency_count(HELTEC_FREQUENCY_BAND);
    if (count == 0) return false;
    channel %= count;
    const uint32_t frequency = davis_frequency_hz(HELTEC_FREQUENCY_BAND, channel);
    const int16_t status = radio_->setFrequency(frequency);
    if (status != RADIOLIB_ERR_NONE) {
        log_line("SX1262 frequency failed: %d at %lu Hz", status,
                 static_cast<unsigned long>(frequency));
        return false;
    }
    return true;
}

void DavisReceiver::run(UdpSender *udp, MqttSender *mqtt, int expected_txid) {
    udp_ = udp;
    mqtt_ = mqtt;
    expected_txid_ = expected_txid;
    while (!begin(expected_txid_)) {
        log_line("SX1262 initialization retry in 5 s");
        vTaskDelay(pdMS_TO_TICKS(5000));
        delete radio_; radio_ = nullptr;
        delete module_; module_ = nullptr;
        delete hal_; hal_ = nullptr;
    }
    log_line("SX1262 Davis receiver started, band %d, TXID %d",
             HELTEC_FREQUENCY_BAND, expected_txid_);

    uint8_t buffer[255];
    for (;;) {
        const int64_t now = esp_timer_get_time();
        bool expected_window = false;
        if (station_.interval_us > 0) {
            const int64_t due = station_.last_rx_us + station_.interval_us;
            expected_window = now >= due - 10000;
            if (now > due + 15000LL * (1 + station_.lost_sequence)) {
                mark_missed(now);
                expected_window = false;
            }
        }
        const size_t channel = expected_window ? station_.channel : search_channel_;
        if (!tune(channel)) {
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }
        const int16_t status = radio_->receive(buffer, sizeof(buffer), 20);
        if (status == RADIOLIB_ERR_NONE) {
            size_t length = radio_->getPacketLength();
            if (length > sizeof(buffer)) length = sizeof(buffer);
            const int rssi = static_cast<int>(radio_->getRSSI());
            handle_packet(buffer, length, rssi, channel);
        } else if (status != RADIOLIB_ERR_RX_TIMEOUT && status != RADIOLIB_ERR_CRC_MISMATCH) {
            log_line("SX1262 receive: %d", status);
        }
        search_channel_ = (search_channel_ + 1) % davis_frequency_count(HELTEC_FREQUENCY_BAND);
    }
}

bool DavisReceiver::handle_packet(const uint8_t *data, size_t length, int rssi, uint8_t channel) {
    if (length < 8 || length > 10) return false;
    uint8_t packet[10] = {};
    for (size_t i = 0; i < length; ++i) packet[i] = reverse_bits(data[i]);
    const uint16_t received_crc = word(packet[6], packet[7]);
    uint16_t calculated_crc = crc16(packet, 6);
    if (calculated_crc != received_crc && length == 10)
        calculated_crc = crc16(packet + 8, 2, calculated_crc);
    if (received_crc == 0 || calculated_crc != received_crc) return false;
    if ((packet[0] & 0x07) != expected_txid_) return false;

    const int64_t now = esp_timer_get_time();
    if (station_.interval_us == 0) {
        station_.interval_us = ((41 + expected_txid_) * 1000000LL / 16) -
                               (16 * 8 * 1000000LL / 19200);
    }
    station_.last_rx_us = now;
    station_.lost_sequence = 0;
    station_.packets++;
    station_.channel = (channel + 1) % davis_frequency_count(HELTEC_FREQUENCY_BAND);
    update_weather(packet);
    state_set_davis_environment(weather_.temperature_c, weather_.humidity);
    send_davis(packet, length, rssi, channel);
    send_mqtt_davis(packet, length, rssi, channel);
    char description[32];
    snprintf(description, sizeof(description), "RX %02X %02X %02X",
             packet[0], packet[1], packet[2]);
    state_set_weather(weather_.wind_speed, weather_.wind_direction, weather_.rain_rate,
                      weather_.uv, weather_.solar, rssi, station_.packets, station_.lost,
                      description);
    return true;
}

void DavisReceiver::send_mqtt_davis(const uint8_t *packet, size_t length, int rssi, uint8_t channel) {
    if (mqtt_ == nullptr) return;
    mqtt_observation_.update(packet, length, HELTEC_STATION_TYPE);
    char payload[512] = {};
    char packet_hex[21] = {};
    for (size_t i = 0; i < length && i < 10; ++i)
        snprintf(packet_hex + i * 2, 3, "%02X", packet[i]);
    davis_mqtt_observation::append(
        payload, sizeof(payload),
        "txid=%u,rssi=%d,packets=%lu,lost=%lu,channel=%u,packet=%s",
        static_cast<unsigned>(expected_txid_), rssi,
        static_cast<unsigned long>(station_.packets),
        static_cast<unsigned long>(station_.lost),
        static_cast<unsigned>(channel), packet_hex);
    mqtt_observation_.append_keyword(payload, sizeof(payload));
    mqtt_->publish("/davis", payload);
}

void DavisReceiver::send_davis(const uint8_t *packet, size_t length, int rssi, uint8_t channel) {
    if (udp_ == nullptr) return;
    uint8_t frame[DAVIS_UDP_DAVIS_FRAME_SIZE] = {};
    memcpy(frame + DAVIS_UDP_HEADER_SIZE, packet, length);
    davis_put_u16(frame + DAVIS_UDP_HEADER_SIZE + 10, static_cast<uint16_t>(rssi));
    davis_put_u32(frame + DAVIS_UDP_HEADER_SIZE + 12, station_.packets);
    davis_put_u32(frame + DAVIS_UDP_HEADER_SIZE + 16, station_.lost);
    frame[DAVIS_UDP_HEADER_SIZE + 20] = channel;
    davis_udp_finish_frame(frame, DAVIS_UDP_TYPE_DAVIS,
                           (packet[0] & 0x08) ? DAVIS_UDP_FLAG_BATTERY_LOW : 0,
                           DAVIS_UDP_DAVIS_PAYLOAD_SIZE, state_next_sequence());
    if (!udp_->send(frame, sizeof(frame))) log_line("UDP Davis send failed");
}

void DavisReceiver::mark_missed(int64_t now_us) {
    (void)now_us;
    station_.lost++;
    station_.lost_sequence++;
    if (station_.interval_us > 0) station_.last_rx_us += station_.interval_us;
    station_.channel = (station_.channel + 1) % davis_frequency_count(HELTEC_FREQUENCY_BAND);
    if (station_.lost_sequence > 49) {
        station_.interval_us = 0;
        station_.lost_sequence = 0;
        station_.channel = search_channel_;
        log_line("Davis station lost; returning to discovery");
    }
}

void DavisReceiver::update_weather(const uint8_t *p) {
    uint8_t wind = p[1];
    if (wind >= 7) wind++;
    weather_.wind_speed = wind * 0.44704f;
    if (p[2] != 0) {
        if (HELTEC_STATION_TYPE == 0x10) {
            weather_.wind_direction = roundf(((p[2] << 1) | ((p[4] & 2) >> 1)) * 0.703125f);
        } else {
            weather_.wind_direction = 9.0f + roundf((p[2] - 1) * 1.341176f);
            if (weather_.wind_direction > 345.0f)
                weather_.wind_direction = (weather_.wind_direction - 345.0f) * 2.0f + 345.0f;
        }
    } else weather_.wind_direction = 0;

    switch (p[0] >> 4) {
        case 0x4: { // UV
            const uint16_t value = word(p[3], p[4]) >> 6;
            weather_.uv = value < 0x3FF ? value / 50.0f : -1.0f;
            break;
        }
        case 0x5: { // seconds between rain tips
            uint16_t value = ((p[4] & 0x30) << 4) | p[3];
            if (value == 0x3FF) value = 0;
            else if ((p[4] & 0x40) == 0) value >>= 4;
            weather_.rain_rate = value ? 3600.0f / value : 0.0f;
            break;
        }
        case 0x6: { // solar
            const uint16_t value = word(p[3], p[4]) >> 6;
            weather_.solar = value < 0x3FE ? value * 1.757936f : -1.0f;
            break;
        }
        case 0x8: { // temperature, signed Fahrenheit in 1/16 degree units
            const int16_t raw = static_cast<int16_t>(word(p[3], p[4]));
            const float fahrenheit = raw / 16.0f;
            weather_.temperature_c = (fahrenheit - 32.0f) * 5.0f / 9.0f;
            break;
        }
        case 0xA: { // humidity
            const uint16_t raw = ((p[4] >> 4) << 8) | p[3];
            weather_.humidity = raw / 10.0f;
            break;
        }
        default: break;
    }
}
