#pragma once

#include <stddef.h>
#include <stdint.h>

class UdpSender {
public:
    UdpSender() = default;
    ~UdpSender();

    bool configure(const char *address, uint16_t port);
    bool send(const uint8_t *data, size_t length);
    void close();

private:
    int socket_ = -1;
    struct sockaddr_in *destination_ = nullptr;
};
