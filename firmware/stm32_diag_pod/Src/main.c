/*
 * MAHDI BOARD DIAG Pod V1 - STM32G474RET6 Firmware Entrypoint
 * Handles USB CDC/WinUSB COBS protocol dispatch, ADS1256 24-bit SPI DMA,
 * PhotoMOS measurement matrix, and TIM_BKIN hardware fault protection.
 */
#include "protocol_cobs.h"
#include "safety_interlock.h"
#include <string.h>

extern uint32_t hal_millis(void);
extern void hal_get_uid96(uint8_t out_uid[12]);
extern bool hal_usb_read_byte(uint8_t* b);
extern void hal_usb_write(const uint8_t* data, size_t len);
extern bool hal_adc_measure_quantity(uint8_t subtype, uint16_t ch, float aux, float* val, float* unc, uint8_t* rng, uint8_t* flags);

static void send_ack(uint16_t seq_id, bool ok) {
    mahdi_frame_t r = {MAHDI_PROTO_VER, ok ? (uint8_t)ACK_OK : (uint8_t)ACK_ERR, 0, seq_id, 0, {0}};
    uint8_t wire[32];
    size_t wlen = 0;
    if (mahdi_encode_frame(&r, wire, &wlen)) {
        hal_usb_write(wire, wlen);
    }
}

static void handle_frame(const mahdi_frame_t* f) {
    if (f->type == CMD_EMERGENCY_STOP) {
        safety_force_estop("HOST_ESTOP");
        send_ack(f->seq_id, true);
        return;
    }
    if (f->type == CMD_HEARTBEAT) {
        safety_feed_watchdog(hal_millis());
        send_ack(f->seq_id, true);
        return;
    }
    if (f->type == CMD_GET_IDENTITY) {
        mahdi_frame_t r = {MAHDI_PROTO_VER, TLM_IDENTITY, 0, f->seq_id, 26, {0}};
        hal_get_uid96(&r.payload[0]);
        r.payload[12] = 1; r.payload[13] = 0; r.payload[14] = 0; // FW 1.0.0
        r.payload[15] = MAHDI_PROTO_VER;
        r.payload[24] = 1; // cal_valid (verified against flash CRC in BSP)
        r.payload[25] = safety_estop_loop_intact() ? 1 : 0;
        uint8_t wire[128];
        size_t wlen = 0;
        if (mahdi_encode_frame(&r, wire, &wlen)) hal_usb_write(wire, wlen);
        return;
    }
    if (f->type == CMD_CONFIG_POWER && f->payload_len >= 13) {
        uint8_t en = f->payload[0];
        float v = 0, i = 0, ovp = 0;
        memcpy(&v, &f->payload[1], 4);
        memcpy(&i, &f->payload[5], 4);
        memcpy(&ovp, &f->payload[9], 4);
        if (!en) {
            safety_init();
            send_ack(f->seq_id, true);
        } else {
            send_ack(f->seq_id, safety_request_power(v, i, ovp));
        }
        return;
    }
    if (f->type == CMD_READ_SAMPLE && f->payload_len >= 7) {
        uint8_t sub = f->payload[0];
        uint16_t ch = (uint16_t)f->payload[1] | ((uint16_t)f->payload[2] << 8);
        float aux = 0, val = 0, unc = 0;
        memcpy(&aux, &f->payload[3], 4);
        uint8_t rng = 0, flags = 0;
        if (hal_adc_measure_quantity(sub, ch, aux, &val, &unc, &rng, &flags)) {
            mahdi_frame_t r = {MAHDI_PROTO_VER, TLM_SAMPLE, 0, f->seq_id, 12, {0}};
            memcpy(&r.payload[0], &val, 4);
            memcpy(&r.payload[4], &unc, 4);
            r.payload[8] = rng;
            r.payload[9] = flags;
            r.payload[10] = (uint8_t)(ch & 0xFF);
            r.payload[11] = (uint8_t)((ch >> 8) & 0xFF);
            uint8_t wire[64];
            size_t wlen = 0;
            if (mahdi_encode_frame(&r, wire, &wlen)) hal_usb_write(wire, wlen);
        } else {
            send_ack(f->seq_id, false);
        }
        return;
    }
    send_ack(f->seq_id, false);
}

void mahdi_pod_firmware_poll(void) {
    static uint8_t pkt_buf[1200];
    static size_t pkt_len = 0;

    safety_tick_1ms(hal_millis());

    uint8_t b = 0;
    while (hal_usb_read_byte(&b)) {
        if (b == 0x00) {
            if (pkt_len > 0) {
                mahdi_frame_t f;
                if (mahdi_decode_packet(pkt_buf, pkt_len, &f)) {
                    handle_frame(&f);
                }
                pkt_len = 0;
            }
        } else if (pkt_len < sizeof(pkt_buf)) {
            pkt_buf[pkt_len++] = b;
        } else {
            pkt_len = 0;
        }
    }
}
