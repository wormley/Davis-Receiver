#include "pico2w/udp_sender.h"

#include <stdio.h>
#include <string.h>
#include "pico/cyw43_arch.h"
#include "lwip/pbuf.h"
#include "lwip/netif.h"
#include "pico2w/config.h"

UdpSender::UdpSender(void) : pcb_(NULL), destination_(), address_(), port_(DAVIS_WEEWX_PORT), initialized_(false) {
    snprintf(address_, sizeof(address_), "%s", DAVIS_WEEWX_ADDRESS);
}

bool UdpSender::configure(const char *address, uint16_t port) {
    if (address == NULL || address[0] == '\0' || port == 0 || strlen(address) >= sizeof(address_)) return false;
    ip_addr_t test_address;
    if (!ipaddr_aton(address, &test_address)) return false;
    snprintf(address_, sizeof(address_), "%s", address);
    port_ = port;
    return true;
}

bool UdpSender::initialize(void) {
    if (initialized_) return true;
    if (cyw43_arch_init() != 0) return false;
    initialized_ = true;
    cyw43_arch_enable_sta_mode();
    cyw43_arch_lwip_begin();
    netif_set_default(&cyw43_state.netif[CYW43_ITF_STA]);
    cyw43_arch_lwip_end();
    return true;
}

bool UdpSender::begin(void) {
    const DavisWifiCredential *credential = davis_wifi_credential_at(0);
    return credential != NULL && begin(*credential);
}

bool UdpSender::begin(const DavisWifiCredential &credential, uint32_t timeout_ms) {
    if (!initialize()) return false;

    // Reconnect cleanly when the main loop notices a lost TCP/IP link.
    if (pcb_ != NULL) cyw43_wifi_leave(&cyw43_state, CYW43_ITF_STA);
    cyw43_arch_lwip_begin();
    netif_set_default(&cyw43_state.netif[CYW43_ITF_STA]);
    cyw43_arch_lwip_end();

    const uint32_t auth = credential.open ? CYW43_AUTH_OPEN : CYW43_AUTH_WPA2_AES_PSK;
    const char *password = credential.open ? NULL : credential.password;
    if (cyw43_arch_wifi_connect_timeout_ms(credential.ssid,
            password, auth, timeout_ms) != 0) {
        return false;
    }
    if (!ipaddr_aton(address_, &destination_)) return false;

    cyw43_arch_lwip_begin();
    if (pcb_ != NULL) {
        udp_remove(pcb_);
        pcb_ = NULL;
    }
    pcb_ = udp_new();
    if (pcb_ == NULL || udp_connect(pcb_, &destination_, port_) != ERR_OK) {
        if (pcb_ != NULL) {
            udp_remove(pcb_);
            pcb_ = NULL;
        }
        cyw43_arch_lwip_end();
        return false;
    }
    cyw43_arch_lwip_end();
    return true;
}

bool UdpSender::send(const uint8_t *data, size_t length) {
    if (pcb_ == NULL || length == 0 || length > 65535) return false;

    cyw43_arch_lwip_begin();
    pbuf *packet = pbuf_alloc(PBUF_TRANSPORT, (u16_t)length, PBUF_RAM);
    err_t result = ERR_MEM;
    if (packet != NULL) {
        if (pbuf_take(packet, data, (u16_t)length) == ERR_OK)
            result = udp_send(pcb_, packet);
        pbuf_free(packet);
    }
    cyw43_arch_lwip_end();
    return result == ERR_OK;
}

void UdpSender::poll(void) {
    if (initialized_) cyw43_arch_poll();
}

bool UdpSender::link_up(void) {
    return initialized_ &&
           cyw43_tcpip_link_status(&cyw43_state, CYW43_ITF_STA) == CYW43_LINK_UP;
}
