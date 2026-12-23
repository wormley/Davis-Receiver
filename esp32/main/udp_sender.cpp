#include "udp_sender.h"

#include <string.h>
#include "lwip/inet.h"
#include "lwip/sockets.h"
#include "uart_log.h"

UdpSender::~UdpSender() {
    close();
}

bool UdpSender::configure(const char *address, uint16_t port) {
    close();
    destination_ = new sockaddr_in;
    if (destination_ == nullptr) {
        return false;
    }
    memset(destination_, 0, sizeof(*destination_));
    destination_->sin_family = AF_INET;
    destination_->sin_port = htons(port);
    if (inet_aton(address, &destination_->sin_addr) == 0) {
        log_line("UDP: invalid WeeWX address %s", address);
        close();
        return false;
    }
    socket_ = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (socket_ < 0) {
        log_line("UDP: socket failed");
        close();
        return false;
    }
    return true;
}

bool UdpSender::send(const uint8_t *data, size_t length) {
    if (socket_ < 0 || destination_ == nullptr) {
        return false;
    }
    int sent = sendto(socket_, data, length, 0,
                      reinterpret_cast<struct sockaddr *>(destination_), sizeof(*destination_));
    return sent == static_cast<int>(length);
}

void UdpSender::close() {
    if (socket_ >= 0) {
        ::close(socket_);
        socket_ = -1;
    }
    delete destination_;
    destination_ = nullptr;
}
