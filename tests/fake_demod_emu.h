/*
 * Copyright (c) 2026 Mfweb
 * SPDX-License-Identifier: MIT
 *
 * Test-only KTOS_DEMOD protocol emulator shared by offline FT601 test harnesses.
 * Synthesizes an exact 1000 Hz stereo/mono PCM16LE tone without libm dependency.
 */

#ifndef KTOS_FAKE_DEMOD_EMU_H
#define KTOS_FAKE_DEMOD_EMU_H

#include "demod_usb_protocol.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef struct {
    uint8_t active;
    uint8_t channels;
    uint8_t gate_squelch;
    uint32_t sample_rate_hz;
    uint32_t session_id;
    uint32_t phase;
    uint32_t frames_left;
    uint64_t frames_pushed;
    uint8_t reply_buf[4044];
} fake_demod_state;

static fake_demod_state g_fake_demod;

static const int16_t k_fake_demod_sin32[32] = {
    0,      3196,   6270,   9102,   11585,  13623,  15137,  16069, 16384, 16069,  15137,
    13623,  11585,  9102,   6270,   3196,   0,      -3196,  -6270, -9102, -11585, -13623,
    -15137, -16069, -16384, -16069, -15137, -13623, -11585, -9102, -6270, -3196,
};

static void fake_demod_fill_status(uint8_t out[KC_DEMOD_REPLY_STATUS_BYTES]) {
    memset(out, 0, KC_DEMOD_REPLY_STATUS_BYTES);
    uint8_t ch = g_fake_demod.channels ? g_fake_demod.channels : 2u;
    uint32_t rate = g_fake_demod.sample_rate_hz ? g_fake_demod.sample_rate_hz : 32000u;
    uint32_t fl = KC_DEMOD_STAT_RX_RUNNING | KC_DEMOD_STAT_SQUELCH_OPEN |
                  KC_DEMOD_STAT_STEREO_ACTIVE | KC_DEMOD_STAT_STEREO_LOCKED;
    if (g_fake_demod.active) {
        fl |= KC_DEMOD_STAT_STREAMING;
    }
    if (g_fake_demod.gate_squelch) {
        fl |= KC_DEMOD_STAT_GATE_SQUELCH;
    }
    out[0] = KC_DEMOD_USB_VERSION;
    out[1] = KC_DEMOD_MODE_FM;
    out[2] = KC_DEMOD_FMT_PCM16;
    out[3] = g_fake_demod.active ? KC_DEMOD_STATE_STREAMING : KC_DEMOD_STATE_IDLE;
    out[4] = ch;
    out[5] = 2u;
    kc_demod_put16_le(out + 6u, (uint16_t)(int16_t)-520); /* -52.0 dBm */
    kc_demod_put32_le(out + 8u, g_fake_demod.session_id);
    kc_demod_put32_le(out + 12u, rate);
    kc_demod_put32_le(out + 16u, 150000u);
    kc_demod_put32_le(out + 20u, fl);
    kc_demod_put64_le(out + 24u, UINT64_C(99100000));
    kc_demod_put64_le(out + 32u, g_fake_demod.frames_pushed);
    kc_demod_put64_le(out + 40u, 0u);
    kc_demod_put32_le(out + 48u, g_fake_demod.frames_left * (uint32_t)ch * 2u);
    kc_demod_put32_le(out + 52u, 0u);
    kc_demod_put16_le(out + 56u, (uint16_t)(int16_t)-90); /* -9.0 dBFS */
    kc_demod_put16_le(out + 58u, (uint16_t)(int16_t)-60); /* -6.0 dBFS */
    out[60] = 100u;                                       /* stereo blend 100% */
}

static int fake_demod_handle(const uint8_t *req, size_t req_len, const uint8_t **out_data,
                             size_t *out_len) {
    if (!req || req_len < 2u || req[0] != KC_DEMOD_USB_VERSION) {
        return -22;
    }
    uint8_t subop = req[1];
    uint8_t *out = g_fake_demod.reply_buf;

    if (subop == KC_DEMOD_OP_STATUS) {
        fake_demod_fill_status(out);
        *out_data = out;
        *out_len = KC_DEMOD_REPLY_STATUS_BYTES;
        return 0;
    }
    if (subop == KC_DEMOD_OP_START && req_len >= KC_DEMOD_REQ_START_BYTES) {
        uint8_t fmt = req[2] ? req[2] : KC_DEMOD_FMT_PCM16;
        uint8_t ch = req[3];
        uint32_t rate = kc_demod_u32_le(req + 4u);
        uint32_t fl = kc_demod_u32_le(req + 8u);
        if (fmt != KC_DEMOD_FMT_PCM16) {
            return -95;
        }
        if (ch > 2u) {
            return -22;
        }
        if (rate == 0u) {
            rate = 32000u;
        }
        if (rate != 32000u && rate != 16000u && rate != 8000u) {
            return -34;
        }
        g_fake_demod.active = 1u;
        g_fake_demod.channels = ch ? ch : 2u;
        g_fake_demod.sample_rate_hz = rate;
        g_fake_demod.gate_squelch = (fl & KC_DEMOD_START_GATE_SQUELCH) ? 1u : 0u;
        g_fake_demod.session_id++;
        if (!g_fake_demod.session_id) {
            g_fake_demod.session_id = 1u;
        }
        g_fake_demod.phase = 0u;
        g_fake_demod.frames_left = rate / 2u; /* 0.5 s buffered synthetic tone */
        g_fake_demod.frames_pushed = g_fake_demod.frames_left;
        fake_demod_fill_status(out);
        *out_data = out;
        *out_len = KC_DEMOD_REPLY_STATUS_BYTES;
        return 0;
    }
    if (subop == KC_DEMOD_OP_STOP && req_len >= KC_DEMOD_REQ_STOP_BYTES) {
        g_fake_demod.active = 0u;
        g_fake_demod.frames_left = 0u;
        fake_demod_fill_status(out);
        *out_data = out;
        *out_len = KC_DEMOD_REPLY_STATUS_BYTES;
        return 0;
    }
    if (subop == KC_DEMOD_OP_PULL && req_len >= KC_DEMOD_REQ_PULL_BYTES) {
        uint16_t max_b = kc_demod_u16_le(req + 2u);
        uint32_t sid = kc_demod_u32_le(req + 4u);
        if (max_b == 0u || max_b > KC_DEMOD_PULL_MAX_PAYLOAD) {
            max_b = KC_DEMOD_PULL_MAX_PAYLOAD;
        }
        uint8_t ch = g_fake_demod.channels ? g_fake_demod.channels : 2u;
        uint32_t rate = g_fake_demod.sample_rate_hz ? g_fake_demod.sample_rate_hz : 32000u;
        uint32_t frame_step = (rate == 8000u) ? 4u : (rate == 16000u) ? 2u : 1u;
        uint32_t pflags = 0u;
        size_t bytes = 0u;
        uint8_t *payload = out + KC_DEMOD_REPLY_PULL_HDR;

        if (!g_fake_demod.active || (sid != 0u && sid != g_fake_demod.session_id)) {
            pflags = KC_DEMOD_PULL_SESSION_ENDED;
        } else {
            pflags = KC_DEMOD_PULL_STREAMING | KC_DEMOD_PULL_SQUELCH_OPEN |
                     KC_DEMOD_PULL_STEREO_ACTIVE | KC_DEMOD_PULL_STEREO_LOCKED;
            size_t fb = (size_t)ch * 2u;
            size_t max_frames = (size_t)max_b / fb;
            size_t take =
                g_fake_demod.frames_left < max_frames ? g_fake_demod.frames_left : max_frames;
            for (size_t i = 0; i < take; i++) {
                uint32_t idx = g_fake_demod.phase & 31u;
                int16_t lv = k_fake_demod_sin32[idx];
                int16_t rv = (int16_t)(k_fake_demod_sin32[(idx + 8u) & 31u] / 2);
                g_fake_demod.phase += frame_step;
                if (ch == 2u) {
                    kc_demod_put16_le(payload + bytes, (uint16_t)lv);
                    kc_demod_put16_le(payload + bytes + 2u, (uint16_t)rv);
                    bytes += 4u;
                } else {
                    kc_demod_put16_le(payload + bytes, (uint16_t)lv);
                    bytes += 2u;
                }
            }
            g_fake_demod.frames_left -= (uint32_t)take;
            if (g_fake_demod.frames_left > 0u) {
                pflags |= KC_DEMOD_PULL_MORE_DATA;
            }
        }

        out[0] = KC_DEMOD_USB_VERSION;
        out[1] = KC_DEMOD_MODE_FM;
        out[2] = KC_DEMOD_FMT_PCM16;
        out[3] = g_fake_demod.active ? KC_DEMOD_STATE_STREAMING : KC_DEMOD_STATE_IDLE;
        out[4] = ch;
        out[5] = 100u;
        kc_demod_put16_le(out + 6u, (uint16_t)(int16_t)-520);
        kc_demod_put32_le(out + 8u, g_fake_demod.session_id);
        kc_demod_put32_le(out + 12u, pflags);
        kc_demod_put32_le(out + 16u, rate);
        kc_demod_put32_le(out + 20u, 150000u);
        kc_demod_put64_le(out + 24u, UINT64_C(99100000));
        kc_demod_put32_le(out + 32u, 0u);
        kc_demod_put32_le(out + 36u, g_fake_demod.frames_left * (uint32_t)ch * 2u);
        kc_demod_put32_le(out + 40u, (uint32_t)bytes);
        *out_data = out;
        *out_len = KC_DEMOD_REPLY_PULL_HDR + bytes;
        return 0;
    }
    return -95;
}

#endif /* KTOS_FAKE_DEMOD_EMU_H */
