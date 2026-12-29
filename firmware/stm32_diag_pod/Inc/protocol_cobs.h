#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define MAHDI_PROTO_VER 0x01u
#define MAHDI_MAX_PAYLOAD 1024u

typedef enum {
    CMD_GET_IDENTITY   = 0x01,
    CMD_HEARTBEAT      = 0x02,
    CMD_EMERGENCY_STOP = 0x03,
    CMD_SET_MODE       = 0x10,
    CMD_CONFIG_POWER   = 0x11,
    CMD_READ_SAMPLE    = 0x12,
    CMD_READ_LCR       = 0x13,
    CMD_CAL_WRITE_ZERO = 0x20,

    TLM_IDENTITY       = 0x41,
    TLM_SAMPLE         = 0x42,
    TLM_LCR_SAMPLE     = 0x43,
    EVT_SAFETY_TRIP    = 0x80,
    ACK_OK             = 0xC0,
    ACK_ERR            = 0xC1
} mahdi_msg_type_t;

typedef struct {
    uint8_t version;
    uint8_t type;
    uint8_t flags;
    uint16_t seq_id;
    uint16_t payload_len;
    uint8_t payload[MAHDI_MAX_PAYLOAD];
} mahdi_frame_t;

uint32_t mahdi_crc32c(const uint8_t* data, size_t len);
size_t mahdi_cobs_encode(const uint8_t* in, size_t len, uint8_t* out);
bool mahdi_cobs_decode(const uint8_t* in, size_t len, uint8_t* out, size_t* out_len);
bool mahdi_encode_frame(const mahdi_frame_t* f, uint8_t* wire_out, size_t* wire_len);
bool mahdi_decode_packet(const uint8_t* cobs_pkt, size_t len, mahdi_frame_t* out_f);
