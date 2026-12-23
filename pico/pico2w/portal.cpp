#include "pico2w/portal.h"

#include <stdio.h>
#include <string.h>
#include "pico/cyw43_arch.h"
#include "pico2w/web_server.h"
#include "lwip/ip4_addr.h"
#include "lwip/netif.h"

DavisPortal::DavisPortal(UdpSender &udp) : udp_(udp), dhcp_(), dns_() {
}

bool DavisPortal::start(bool manual, uint32_t now_ms, uint32_t manual_duration_ms) {
    if (manual_duration_ms == 0) manual_duration_ms = DAVIS_PORTAL_MANUAL_MS;

    // A long press can extend an already active automatic portal without
    // dropping the AP or interrupting a user who is currently configuring it.
    if (active_) {
        if (manual) {
            manual_ = true;
            manual_started_ = now_ms;
            manual_duration_ = manual_duration_ms;
            manual_expired_ = false;
            retry_requested_ = false;
        }
        return true;
    }

    if (!udp_.initialize()) {
        printf("Pico portal: Wi-Fi initialization failed\n");
        return false;
    }

    // Leave an existing station association, but keep the STA interface alive
    // so UdpSender can reconnect after this portal closes.
    cyw43_wifi_leave(&cyw43_state, CYW43_ITF_STA);
    const char *password = DAVIS_PORTAL_PASSWORD[0] == '\0' ? NULL : DAVIS_PORTAL_PASSWORD;
    cyw43_arch_enable_ap_mode(DAVIS_PORTAL_SSID, password,
                              password == NULL ? CYW43_AUTH_OPEN : CYW43_AUTH_WPA2_AES_PSK);

    active_ = true;
    manual_ = manual;
    retry_requested_ = false;
    manual_expired_ = false;
    inactivity_expired_ = false;
    client_seen_ = false;
    client_count_ = 0;
    started_ = now_ms;
    manual_started_ = now_ms;
    manual_duration_ = manual ? manual_duration_ms : 0;
    last_client_change_ = now_ms;
    last_client_poll_ = now_ms;

    ip_addr_t gateway;
    ip_addr_t mask;
    IP4_ADDR(ip_2_ip4(&gateway), 192, 168, 4, 1);
    IP4_ADDR(ip_2_ip4(&mask), 255, 255, 255, 0);

    cyw43_arch_lwip_begin();
    dhcp_server_init(&dhcp_, &cyw43_state.netif[CYW43_ITF_AP], &gateway, &mask);
    dns_server_init(&dns_, &cyw43_state.netif[CYW43_ITF_AP], &gateway);
    cyw43_arch_lwip_end();
    // The same live HTTP server remains allocated across AP stop/start cycles
    // and is also available while the station connection is operating normally.
    const bool web_ok = davis_web_server().start();
    const bool servers_ok = dhcp_.udp != NULL && dns_.udp != NULL && web_ok;

    if (!servers_ok) {
        printf("Pico portal: DHCP/DNS initialization failed\n");
        stop();
        return false;
    }

    printf("Pico portal %s at http://192.168.4.1/ (%s)\n",
           DAVIS_PORTAL_SSID, manual ? "manual" : "automatic");
    return true;
}

void DavisPortal::stop() {
    if (!active_) return;
    active_ = false;

    cyw43_arch_lwip_begin();
    if (dns_.udp != NULL) dns_server_deinit(&dns_);
    if (dhcp_.udp != NULL) dhcp_server_deinit(&dhcp_);
    cyw43_arch_lwip_end();

    cyw43_arch_disable_ap_mode();
    if (udp_.initialized()) {
        // cyw43 enables the AP as the default netif; restore STA for UDP/MQTT.
        cyw43_arch_lwip_begin();
        netif_set_default(&cyw43_state.netif[CYW43_ITF_STA]);
        cyw43_arch_lwip_end();
    }

    manual_ = false;
    retry_requested_ = false;
    manual_expired_ = false;
    inactivity_expired_ = false;
    client_seen_ = false;
    client_count_ = 0;
    printf("Pico portal stopped; resuming station operation\n");
}

void DavisPortal::poll(uint32_t now_ms) {
    if (!active_) return;

    // AP station enumeration is deliberately separate from the much slower
    // BOOTSEL sample. It is only needed while the portal is active.
    if (now_ms - last_client_poll_ >= DAVIS_PORTAL_CLIENT_POLL_MS) {
        last_client_poll_ = now_ms;
        int count = 0;
        cyw43_wifi_ap_get_stas(&cyw43_state, &count, NULL);
        if (count > 0) {
            if (!client_seen_ || count != client_count_) last_client_change_ = now_ms;
            client_seen_ = true;
            client_count_ = count;
            // A user arriving cancels a pending no-user SSID recheck.
            retry_requested_ = false;
        } else if (client_count_ != 0) {
            client_count_ = 0;
            last_client_change_ = now_ms;
        }
    }

    if (manual_) {
        // Manual mode is a fixed override, not an automatic inactivity portal.
        if (now_ms - manual_started_ >= manual_duration_) manual_expired_ = true;
        return;
    }

    if (client_seen_) {
        // The first client resets the inactivity clock on every transition.
        if (client_count_ == 0 &&
            now_ms - last_client_change_ >= DAVIS_PORTAL_INACTIVITY_MS)
            inactivity_expired_ = true;
        return;
    }

    // No user has ever joined this portal instance. Ask the main loop to try
    // the complete station list; a failed attempt will start a fresh portal.
    if (now_ms - started_ >= DAVIS_PORTAL_RECHECK_MS) {
        retry_requested_ = true;
        started_ = now_ms;
    }
}
