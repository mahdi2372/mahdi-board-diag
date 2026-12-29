#include "protocol_cobs.h"
#include <string.h>

uint32_t mahdi_crc32c(const uint8_t* data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int b = 0; b < 8; ++b) {
            uint32_t mask = (uint32_t)(-((int32_t)(crc & 1u)));
            crc = (crc >> 1) ^ (0x82F63B78u & mask);
        }
    }
    return ~crc;
}

size_t mahdi_cobs_encode(const uint8_t* in, size_t len, uint8_t* out) {
    size_t read_idx = 0, write_idx = 1, code_idx = 0;
    uint8_t code = 1;
    while (read_idx < len) {
        if (in[read_idx] == 0) {
            out[code_idx] = code;
            code_idx = write_idx++;
            code = 1;
            read_idx++;
        } else {
            out[write_idx++] = in[read_idx++];
            code++;
            if (code == 0xFF) {
                out[code_idx] = code;
                code_idx = write_idx++;
                code = 1;
            }
        }
    }
    out[code_idx] = code;
    return write_idx;
}

bool mahdi_cobs_decode(const uint8_t* in, size_t len, uint8_t* out, size_t* out_len) {
    if (!in || len == 0) return false;
    size_t r = 0, w = 0;
    while (r < len) {
        uint8_t code = in[r++];
        if (code == 0) return false;
        uint8_t copy = (uint8_t)(code - 1);
        if (r + copy > len) return false;
        for (uint8_t i = 0; i < copy; ++i) {
            if (in[r] == 0) return false;
            out[w++] = in[r++];
        }
        if (code < 0xFF && r < len) {
            out[w++] = 0;
        }
    }
    *out_len = w;
    return true;
}

bool mahdi_encode_frame(const mahdi_frame_t* f, uint8_t* wire_out, size_t* wire_len) {
    if (!f || f->payload_len > MAHDI_MAX_PAYLOAD) return false;
    uint8_t raw[7 + MAHDI_MAX_PAYLOAD + 4];
    raw[0] = f->version;
    raw[1] = f->type;
    raw[2] = f->flags;
    raw[3] = (uint8_t)(f->seq_id & 0xFF);
    raw[4] = (uint8_t)((f->seq_id >> 8) & 0xFF);
    raw[5] = (uint8_t)(f->payload_len & 0xFF);
    raw[6] = (uint8_t)((f->payload_len >> 8) & 0xFF);
    if (f->payload_len > 0) memcpy(&raw[7], f->payload, f->payload_len);

    size_t crc_off = 7 + f->payload_len;
    uint32_t crc = mahdi_crc32c(raw, crc_off);
    raw[crc_off + 0] = (uint8_t)(crc & 0xFF);
    raw[crc_off + 1] = (uint8_t)((crc >> 8) & 0xFF);
    raw[crc_off + 2] = (uint8_t)((crc >> 16) & 0xFF);
    raw[crc_off + 3] = (uint8_t)((crc >> 24) & 0xFF);

    size_t enc_len = mahdi_cobs_encode(raw, crc_off + 4, wire_out);
    wire_out[enc_len++] = 0x00;
    *wire_len = enc_len;
    return true;
}

bool mahdi_decode_packet(const uint8_t* cobs_pkt, size_t len, mahdi_frame_t* out_f) {
    uint8_t raw[7 + MAHDI_MAX_PAYLOAD + 8];
    size_t raw_len = 0;
    if (!mahdi_cobs_decode(cobs_pkt, len, raw, &raw_len)) return false;
    if (raw_len < 11) return false;

    uint16_t plen = (uint16_t)raw[5] | ((uint16_t)raw[6] << 8);
    if (plen > MAHDI_MAX_PAYLOAD || raw_len != (size_t)(7 + plen + 4)) return false;

    size_t crc_off = 7 + plen;
    uint32_t exp_crc = (uint32_t)raw[crc_off] |
                       ((uint32_t)raw[crc_off + 1] << 8) |
                       ((uint32_t)raw[crc_off + 2] << 16) |
                       ((uint32_t)raw[crc_off + 3] << 24);
    if (exp_crc != mahdi_crc32c(raw, crc_off)) return false;
    if (raw[0] != MAHDI_PROTO_VER) return false;

    out_f->version = raw[0];
    out_f->type = raw[1];
    out_f->flags = raw[2];
    out_f->seq_id = (uint16_t)raw[3] | ((uint16_t)raw[4] << 8);
    out_f->payload_len = plen;
    if (plen > 0) memcpy(out_f->payload, &raw[7], plen);
    return true;
}
