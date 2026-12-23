#ifndef DAVIS_PICO2W_WEB_SERVER_H
#define DAVIS_PICO2W_WEB_SERVER_H

#include <stddef.h>
#include <stdint.h>
#include "lwip/tcp.h"
#include "pico2w/mqtt_observation.h"

struct DavisWebState {
    davis_mqtt_observation::Observation weather;
    float temperature_c = 0;
    float humidity = 0;
    float pressure_hpa = 0;
    bool environment_valid = false;
    int rssi = 0;
    uint32_t packets = 0;
    uint32_t lost = 0;
    char last_packet[32] = {};
};

void davis_web_state_davis(const davis_mqtt_observation::Observation &weather,
                           int rssi, uint32_t packets, uint32_t lost,
                           const char *description);
void davis_web_state_environment(float temperature_c, float humidity, float pressure_hpa);
void davis_web_state_snapshot(DavisWebState *destination);

class DavisWebServer {
public:
    DavisWebServer();
    bool start();
    bool reboot_requested() const { return reboot_requested_; }
    void clear_reboot_request() { reboot_requested_ = false; }

private:
    tcp_pcb *listener_ = nullptr;
    tcp_pcb *connection_ = nullptr;
    bool reboot_requested_ = false;
    bool responding_ = false;
    uint8_t poll_count_ = 0;
    char request_[4096] = {};
    size_t request_used_ = 0;
    char response_[8192] = {};
    char wire_[8320] = {};

    static DavisWebServer *instance_;
    static err_t accept_callback(void *argument, tcp_pcb *new_connection, err_t error);
    static err_t receive_callback(void *argument, tcp_pcb *pcb, pbuf *packet, err_t error);
    static err_t sent_callback(void *argument, tcp_pcb *pcb, uint16_t length);
    static err_t poll_callback(void *argument, tcp_pcb *pcb);
    static void error_callback(void *argument, err_t error);

    void handle_request();
    void handle_save(const char *query);
    void send_response(const char *status, const char *body);
    void close_connection();
};

DavisWebServer &davis_web_server();

#endif // DAVIS_PICO2W_WEB_SERVER_H
