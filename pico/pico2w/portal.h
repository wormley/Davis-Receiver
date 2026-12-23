#ifndef DAVIS_PICO2W_PORTAL_H
#define DAVIS_PICO2W_PORTAL_H

#include <stdint.h>
#include "pico2w/udp_sender.h"
extern "C" {
#include "pico2w/portal_dhcp/dhcpserver.h"
#include "pico2w/portal_dns/dnsserver.h"
}

// Small SoftAP captive portal. The main loop owns station failover and calls
// poll() regularly; this class owns only AP servers and portal timing state.
class DavisPortal {
public:
    explicit DavisPortal(UdpSender &udp);

    bool start(bool manual, uint32_t now_ms, uint32_t manual_duration_ms);
    void stop();
    void poll(uint32_t now_ms);

    bool active() const { return active_; }
    bool retry_requested() const { return retry_requested_; }
    bool client_connected() const { return client_count_ > 0; }
    bool manual_expired() const { return manual_expired_; }
    bool inactivity_expired() const { return inactivity_expired_; }

private:
    UdpSender &udp_;
    dhcp_server_t dhcp_;
    dns_server_t dns_;
    bool active_ = false;
    bool manual_ = false;
    bool retry_requested_ = false;
    bool manual_expired_ = false;
    bool inactivity_expired_ = false;
    bool client_seen_ = false;
    int client_count_ = 0;
    uint32_t started_ = 0;
    uint32_t manual_started_ = 0;
    uint32_t manual_duration_ = 0;
    uint32_t last_client_change_ = 0;
    uint32_t last_client_poll_ = 0;
};

#endif // DAVIS_PICO2W_PORTAL_H
