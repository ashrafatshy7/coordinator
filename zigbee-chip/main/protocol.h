#pragma once
#include <stdint.h>

// ============================================================
// UART Frame Format
// ============================================================
// | SYNC(0xAA) | LEN(1B) | CMD(1B) | PAYLOAD(0-250B) | CHECKSUM(1B XOR) |
// LEN = payload length only (not including SYNC, LEN, CMD, CHECKSUM)
// CHECKSUM = XOR of LEN, CMD, and all PAYLOAD bytes

#define PROTO_SYNC_BYTE     0xAA
#define PROTO_MAX_PAYLOAD   250
#define PROTO_FRAME_OVERHEAD 4  // SYNC + LEN + CMD + CHECKSUM

// ============================================================
// Commands: WiFi → ZigBee
// ============================================================
#define CMD_PERMIT_JOIN     0x01  // payload: duration(1B)
#define CMD_LIGHT_SET       0x02  // payload: addr(2B) + ep(1B) + state(1B)
#define CMD_SHUTTER_CMD     0x03  // payload: addr(2B) + ep(1B) + subcmd(1B) + value(1B)

// Shutter sub-commands
#define SHUTTER_SUBCMD_OPEN         0x00
#define SHUTTER_SUBCMD_CLOSE        0x01
#define SHUTTER_SUBCMD_STOP         0x02
#define SHUTTER_SUBCMD_SET_POSITION 0x03

// ============================================================
// Events: ZigBee → WiFi
// ============================================================
#define EVT_DEVICE_JOINED       0x81  // payload: addr(2B) + num_eps(1B) + [type(1B)+ep(1B)]...
#define EVT_DEVICE_LEFT         0x82  // payload: addr(2B)
#define EVT_LIGHT_STATE         0x83  // payload: addr(2B) + ep(1B) + state(1B)
#define EVT_SHUTTER_STATE       0x84  // payload: addr(2B) + ep(1B) + position(1B) + status(1B)
#define EVT_PERMIT_JOIN_STATUS  0x85  // payload: active(1B) + remaining(1B)

// ============================================================
// Endpoint Types
// ============================================================
#define EP_TYPE_LIGHT   0x01
#define EP_TYPE_SHUTTER 0x02

// ============================================================
// Payload Helpers (pack/unpack 16-bit address)
// ============================================================
static inline void proto_pack_addr(uint8_t *buf, uint16_t addr) {
    buf[0] = (addr >> 8) & 0xFF;
    buf[1] = addr & 0xFF;
}

static inline uint16_t proto_unpack_addr(const uint8_t *buf) {
    return ((uint16_t)buf[0] << 8) | buf[1];
}

// Calculate XOR checksum over LEN + CMD + PAYLOAD
static inline uint8_t proto_checksum(uint8_t len, uint8_t cmd, const uint8_t *payload) {
    uint8_t cs = len ^ cmd;
    for (int i = 0; i < len; i++) {
        cs ^= payload[i];
    }
    return cs;
}
