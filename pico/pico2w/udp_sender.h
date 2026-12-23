#ifndef DAVIS_PICO_UDP_SENDER_H
#define DAVIS_PICO_UDP_SENDER_H

#include <stddef.h>
#include <stdint.h>
#include "lwip/ip_addr.h"
#include "lwip/udp.h"
#include "pico2w/config.h"

class UdpSender {
public:
    UdpSender(void);
    bool initialize(void);
    bool configure(const char *address, uint16_t port);
    bool begin(void);
    bool begin(const DavisWifiCredential &credential,
               uint32_t timeout_ms = DAVIS_WIFI_CONNECT_TIMEOUT_MS);
    bool send(const uint8_t *data, size_t length);
    void poll(void);
    bool ready(void) const { return pcb_ != NULL; }
    bool initialized(void) const { return initialized_; }
    bool link_up(void);

private:
    udp_pcb *pcb_;
    ip_addr_t destination_;
    char address_[16];
    uint16_t port_;
    bool initialized_;
};

#endif // DAVIS_PICO_UDP_SENDER_H
