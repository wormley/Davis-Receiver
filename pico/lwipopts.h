#ifndef DAVIS_LWIPOPTS_H
#define DAVIS_LWIPOPTS_H

// Minimal NO_SYS configuration for the Pico W raw-UDP transport.
#define NO_SYS                      1
#define LWIP_SOCKET                 0
#define LWIP_NETCONN                0
#define LWIP_RAW                    1
#define LWIP_IPV4                   1
#define LWIP_IPV6                   0
#define LWIP_TCP                    1
#define LWIP_UDP                    1
#define LWIP_ICMP                   1
#define LWIP_ARP                    1
#define LWIP_ETHERNET               1
#define LWIP_DHCP                   1
#define LWIP_DNS                    1
#define LWIP_AUTOIP                 0
#define LWIP_IGMP                   0
#define LWIP_NETIF_HOSTNAME         0
#define LWIP_NETIF_STATUS_CALLBACK  0
#define LWIP_NETIF_LINK_CALLBACK    0
#define LWIP_DEBUG                  0

// MQTT uses a TCP connection and one additional lwIP timeout. The portal adds
// DHCP, DNS, and HTTP PCBs; keep enough space for all of them and the keyword
// observation payloads and their topics.
#define MQTT_OUTPUT_RINGBUF_SIZE    1024
#define MEMP_NUM_SYS_TIMEOUT        (LWIP_NUM_SYS_TIMEOUT_INTERNAL + 4)
#define MEMP_NUM_UDP_PCB            8
#define MEMP_NUM_TCP_PCB            8

#endif // DAVIS_LWIPOPTS_H
