#ifndef DAVIS_PICO_UDP_PROTOCOL_H
#define DAVIS_PICO_UDP_PROTOCOL_H

#include <stdint.h>

// Davis UDP protocol, version 1. All integer fields are little-endian.
//
// Header (8 bytes):
//   0 magic 0xd6, 1 version 1, 2 message type, 3 flags,
//   4 payload length, 5 sequence, 6..7 CRC-16/CCITT (poly 0x1021, init 0).
// The CRC covers header bytes 0..5 followed by the payload.
//
// Type 1 (Davis), 22-byte payload:
//   0..9 original Davis packet (including CRC and optional repeater bytes),
//   10..11 RSSI in dBm (signed), 12..15 received packet count,
//   16..19 lost packet count, 20 radio channel, 21 reserved (zero).
// Type 2 (BME280), 12-byte payload: float32 temperature C, humidity %, and
// pressure hPa, in that order.
#define DAVIS_UDP_MAGIC                 0xd6
#define DAVIS_UDP_VERSION               1
#define DAVIS_UDP_TYPE_DAVIS            1
#define DAVIS_UDP_TYPE_BME280           2
#define DAVIS_UDP_FLAG_BATTERY_LOW      0x01
#define DAVIS_UDP_HEADER_SIZE           8
#define DAVIS_UDP_DAVIS_PAYLOAD_SIZE    22
#define DAVIS_UDP_BME280_PAYLOAD_SIZE   12
#define DAVIS_UDP_DAVIS_FRAME_SIZE      (DAVIS_UDP_HEADER_SIZE + DAVIS_UDP_DAVIS_PAYLOAD_SIZE)
#define DAVIS_UDP_BME280_FRAME_SIZE     (DAVIS_UDP_HEADER_SIZE + DAVIS_UDP_BME280_PAYLOAD_SIZE)

static inline void davis_put_u16(uint8_t *p, uint16_t value) {
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
}

static inline void davis_put_u32(uint8_t *p, uint32_t value) {
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
    p[2] = (uint8_t)(value >> 16);
    p[3] = (uint8_t)(value >> 24);
}

static inline uint16_t davis_crc16_update(uint16_t crc, uint8_t value) {
    crc ^= (uint16_t)value << 8;
    for (uint8_t bit = 0; bit < 8; ++bit) {
        crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x1021)
                             : (uint16_t)(crc << 1);
    }
    return crc;
}

static inline void davis_udp_finish_frame(uint8_t *frame, uint8_t type,
                                          uint8_t flags, uint8_t payload_size,
                                          uint8_t sequence) {
    frame[0] = DAVIS_UDP_MAGIC;
    frame[1] = DAVIS_UDP_VERSION;
    frame[2] = type;
    frame[3] = flags;
    frame[4] = payload_size;
    frame[5] = sequence;
    uint16_t crc = 0;
    for (uint8_t i = 0; i < 6; ++i) crc = davis_crc16_update(crc, frame[i]);
    for (uint8_t i = 0; i < payload_size; ++i)
        crc = davis_crc16_update(crc, frame[DAVIS_UDP_HEADER_SIZE + i]);
    davis_put_u16(frame + 6, crc);
}

#endif // DAVIS_PICO_UDP_PROTOCOL_H
