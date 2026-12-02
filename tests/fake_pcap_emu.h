/*
 * Copyright (c) 2026 Mfweb
 * SPDX-License-Identifier: MIT
 *
 * Test-only KTOS_PCAP protocol emulator shared by offline FT601 test harnesses.
 */

#ifndef KTOS_FAKE_PCAP_EMU_H
#define KTOS_FAKE_PCAP_EMU_H

#include "pcap_usb_protocol.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef struct {
    uint8_t  active;
    uint8_t  protocol;
    uint8_t  format;
    uint32_t linktype;
    uint32_t session_id;
    uint32_t channel;
    uint8_t  header_sent;
    uint32_t packets_left;
    uint64_t frames_pushed;
    uint8_t  reply_buf[4044];
} fake_pcap_state;

static fake_pcap_state g_fake_pcap;

static size_t fake_pcap_build_header(uint8_t proto, uint8_t *out, uint8_t *fmt_out,
                                     uint32_t *dlt_out) {
    if (proto == KC_PCAP_PROTO_WIFI || proto == KC_PCAP_PROTO_LORA) {
        uint32_t dlt =
            (proto == KC_PCAP_PROTO_WIFI) ? KC_PCAP_DLT_IEEE802_11_RADIOTAP : KC_PCAP_DLT_LORATAP;
        *fmt_out = KC_PCAP_FMT_PCAP;
        *dlt_out = dlt;
        kc_pcap_put32_le(out + 0, 0xa1b2c3d4u);
        kc_pcap_put16_le(out + 4, 2u);
        kc_pcap_put16_le(out + 6, 4u);
        kc_pcap_put32_le(out + 8, 0u);
        kc_pcap_put32_le(out + 12, 0u);
        kc_pcap_put32_le(out + 16, 4096u);
        kc_pcap_put32_le(out + 20, dlt);
        return 24u;
    }
    *fmt_out = KC_PCAP_FMT_PCAPNG;
    /* SHB (28B) */
    kc_pcap_put32_le(out + 0, 0x0a0d0d0au);
    kc_pcap_put32_le(out + 4, 28u);
    kc_pcap_put32_le(out + 8, 0x1a2b3c4du);
    kc_pcap_put16_le(out + 12, 1u);
    kc_pcap_put16_le(out + 14, 0u);
    kc_pcap_put64_le(out + 16, UINT64_C(0xffffffffffffffff));
    kc_pcap_put32_le(out + 24, 28u);
    if (proto == KC_PCAP_PROTO_BT) {
        *dlt_out = KC_PCAP_DLT_BLUETOOTH_LE_PHDR;
        /* IDB 0: BLE */
        kc_pcap_put32_le(out + 28, 1u);
        kc_pcap_put32_le(out + 32, 20u);
        kc_pcap_put16_le(out + 36, (uint16_t)KC_PCAP_DLT_BLUETOOTH_LE_PHDR);
        kc_pcap_put16_le(out + 38, 0u);
        kc_pcap_put32_le(out + 40, 512u);
        kc_pcap_put32_le(out + 44, 20u);
        /* IDB 1: BR/EDR */
        kc_pcap_put32_le(out + 48, 1u);
        kc_pcap_put32_le(out + 52, 20u);
        kc_pcap_put16_le(out + 56, (uint16_t)KC_PCAP_DLT_BLUETOOTH_BREDR_BB);
        kc_pcap_put16_le(out + 58, 0u);
        kc_pcap_put32_le(out + 60, 512u);
        kc_pcap_put32_le(out + 64, 20u);
        return 68u;
    }
    *dlt_out = KC_PCAP_DLT_IEEE802_15_4_TAP;
    kc_pcap_put32_le(out + 28, 1u);
    kc_pcap_put32_le(out + 32, 20u);
    kc_pcap_put16_le(out + 36, (uint16_t)KC_PCAP_DLT_IEEE802_15_4_TAP);
    kc_pcap_put16_le(out + 38, 0u);
    kc_pcap_put32_le(out + 40, 256u);
    kc_pcap_put32_le(out + 44, 20u);
    return 48u;
}

static size_t fake_pcap_build_record(uint8_t proto, uint32_t seq, uint8_t *out) {
    if (proto == KC_PCAP_PROTO_WIFI || proto == KC_PCAP_PROTO_LORA) {
        /* 16-byte PCAP record header + 32-byte synthetic body */
        uint32_t incl = 32u;
        kc_pcap_put32_le(out + 0, 1700000000u + seq);
        kc_pcap_put32_le(out + 4, 123456u);
        kc_pcap_put32_le(out + 8, incl);
        kc_pcap_put32_le(out + 12, incl);
        memset(out + 16, (int)(0x40u + (seq & 0x0fu)), incl);
        return 16u + incl;
    }
    /* PCAPNG Enhanced Packet Block (32 + 48 = 80 bytes) */
    uint32_t body_len  = 48u;
    uint32_t block_len = 32u + body_len;
    kc_pcap_put32_le(out + 0, 6u);
    kc_pcap_put32_le(out + 4, block_len);
    kc_pcap_put32_le(out + 8, 0u);
    kc_pcap_put32_le(out + 12, 0u);
    kc_pcap_put32_le(out + 16, 1000u * (seq + 1u));
    kc_pcap_put32_le(out + 20, body_len);
    kc_pcap_put32_le(out + 24, body_len);
    memset(out + 28, (int)(0x60u + (seq & 0x0fu)), body_len);
    kc_pcap_put32_le(out + 28 + body_len, block_len);
    return block_len;
}

static void fake_pcap_fill_status(uint8_t out[KC_PCAP_REPLY_STATUS_BYTES]) {
    memset(out, 0, KC_PCAP_REPLY_STATUS_BYTES);
    out[0] = KC_PCAP_USB_VERSION;
    out[1] = g_fake_pcap.protocol;
    out[2] = g_fake_pcap.format;
    out[3] = g_fake_pcap.active ? KC_PCAP_STATE_STREAMING : KC_PCAP_STATE_IDLE;
    kc_pcap_put32_le(out + 4, g_fake_pcap.linktype);
    kc_pcap_put32_le(out + 8, g_fake_pcap.session_id);
    kc_pcap_put32_le(out + 12, KC_PCAP_AVAIL_WIFI | KC_PCAP_AVAIL_LORA | KC_PCAP_AVAIL_BT |
                                   KC_PCAP_AVAIL_ZIGBEE);
    kc_pcap_put32_le(out + 16, g_fake_pcap.channel);
    kc_pcap_put32_le(out + 20, g_fake_pcap.active
                                   ? (KC_PCAP_STAT_STREAMING | KC_PCAP_STAT_ANALYZER_RUNNING)
                                   : 0u);
    kc_pcap_put64_le(out + 24, g_fake_pcap.frames_pushed);
    kc_pcap_put64_le(out + 32, 0u);
    kc_pcap_put32_le(out + 40, g_fake_pcap.packets_left * 64u);
    kc_pcap_put32_le(out + 44, 0u);
}

static int fake_pcap_handle(const uint8_t *req, size_t req_len, const uint8_t **out_data,
                            size_t *out_len) {
    if (!req || req_len < 2u || req[0] != KC_PCAP_USB_VERSION) {
        return -22;
    }
    uint8_t  subop = req[1];
    uint8_t *out   = g_fake_pcap.reply_buf;

    if (subop == KC_PCAP_OP_STATUS) {
        fake_pcap_fill_status(out);
        *out_data = out;
        *out_len  = KC_PCAP_REPLY_STATUS_BYTES;
        return 0;
    }
    if (subop == KC_PCAP_OP_START && req_len >= KC_PCAP_REQ_START_BYTES) {
        uint8_t proto = req[2];
        if (proto == KC_PCAP_PROTO_NONE) {
            proto = g_fake_pcap.protocol ? g_fake_pcap.protocol : KC_PCAP_PROTO_WIFI;
        }
        uint8_t  tmp[128];
        uint8_t  fmt = 0;
        uint32_t dlt = 0;
        if (!fake_pcap_build_header(proto, tmp, &fmt, &dlt)) {
            return -22;
        }
        g_fake_pcap.active   = 1u;
        g_fake_pcap.protocol = proto;
        g_fake_pcap.format   = fmt;
        g_fake_pcap.linktype = dlt;
        g_fake_pcap.session_id++;
        if (!g_fake_pcap.session_id) {
            g_fake_pcap.session_id = 1u;
        }
        g_fake_pcap.channel       = kc_pcap_u32_le(req + 4);
        g_fake_pcap.header_sent   = (req[3] & KC_PCAP_START_INCLUDE_HEADER) ? 0u : 1u;
        g_fake_pcap.packets_left  = 3u;
        g_fake_pcap.frames_pushed = 3u;
        fake_pcap_fill_status(out);
        *out_data = out;
        *out_len  = KC_PCAP_REPLY_STATUS_BYTES;
        return 0;
    }
    if (subop == KC_PCAP_OP_STOP && req_len >= KC_PCAP_REQ_STOP_BYTES) {
        g_fake_pcap.active       = 0u;
        g_fake_pcap.packets_left = 0u;
        fake_pcap_fill_status(out);
        *out_data = out;
        *out_len  = KC_PCAP_REPLY_STATUS_BYTES;
        return 0;
    }
    if (subop == KC_PCAP_OP_SET_CHANNEL && req_len >= KC_PCAP_REQ_SET_CHANNEL_BYTES) {
        g_fake_pcap.channel = kc_pcap_u32_le(req + 4);
        fake_pcap_fill_status(out);
        *out_data = out;
        *out_len  = KC_PCAP_REPLY_STATUS_BYTES;
        return 0;
    }
    if (subop == KC_PCAP_OP_PULL && req_len >= KC_PCAP_REQ_PULL_BYTES) {
        uint16_t max_b = kc_pcap_u16_le(req + 2);
        if (max_b == 0u || max_b > KC_PCAP_PULL_MAX_PAYLOAD) {
            max_b = KC_PCAP_PULL_MAX_PAYLOAD;
        }
        uint32_t flags   = 0u;
        size_t   pos     = 0u;
        uint8_t *payload = out + KC_PCAP_REPLY_PULL_HDR;
        if (!g_fake_pcap.active) {
            flags = KC_PCAP_PULL_SESSION_ENDED;
        } else {
            flags = KC_PCAP_PULL_STREAMING;
            if (!g_fake_pcap.header_sent) {
                uint8_t  fmt = 0;
                uint32_t dlt = 0;
                pos += fake_pcap_build_header(g_fake_pcap.protocol, payload, &fmt, &dlt);
                g_fake_pcap.header_sent = 1u;
                flags |= KC_PCAP_PULL_HEADER_INCLUDED;
            }
            while (g_fake_pcap.packets_left > 0u && pos + 128u <= max_b) {
                uint32_t seq = 3u - g_fake_pcap.packets_left;
                pos += fake_pcap_build_record(g_fake_pcap.protocol, seq, payload + pos);
                g_fake_pcap.packets_left--;
            }
            if (g_fake_pcap.packets_left > 0u) {
                flags |= KC_PCAP_PULL_MORE_DATA;
            } else {
                /* Signal end-of-stream on next pull once synthetic batch drained if desired */
            }
        }
        out[0] = KC_PCAP_USB_VERSION;
        out[1] = g_fake_pcap.protocol;
        out[2] = g_fake_pcap.format;
        out[3] = g_fake_pcap.active ? KC_PCAP_STATE_STREAMING : KC_PCAP_STATE_IDLE;
        kc_pcap_put32_le(out + 4, g_fake_pcap.session_id);
        kc_pcap_put32_le(out + 8, flags);
        kc_pcap_put32_le(out + 12, 0u);
        kc_pcap_put32_le(out + 16, g_fake_pcap.packets_left * 64u);
        kc_pcap_put32_le(out + 20, (uint32_t)pos);
        *out_data = out;
        *out_len  = KC_PCAP_REPLY_PULL_HDR + pos;
        return 0;
    }
    return -95;
}

#endif /* KTOS_FAKE_PCAP_EMU_H */
