/*
 * Copyright (c) 2026 Mfweb
 * SPDX-License-Identifier: MIT
 *
 * Wire protocol for streaming built-in receiver demodulator results (FM, AM,
 * USB, LSB, CW, IQ, digital voice, DRM, WEFAX, DTMB, field tone) over USB3
 * via KTOS_DEMOD (ktos_protocol operation = 9) and USB2 (OP_DEMOD_*). All
 * multi-byte fields use fixed-width little-endian integers for strict
 * 32/64-bit ABI independence.
 */

#ifndef KC908_DEMOD_USB_PROTOCOL_H
#define KC908_DEMOD_USB_PROTOCOL_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define KC_DEMOD_USB_VERSION 1u
#define KC_DEMOD_NATIVE_RATE_HZ 32000u
#define KC_DEMOD_FIELD_DBM_INVALID ((int16_t) - 32768)
#define KC_DEMOD_LEVEL_DBFS_FLOOR ((int16_t) - 1200) /* -120.0 dBFS */

enum kc_demod_mode_id {
    KC_DEMOD_MODE_NONE = 0,
    KC_DEMOD_MODE_FM = 1,
    KC_DEMOD_MODE_AM = 2,
    KC_DEMOD_MODE_USB = 3,
    KC_DEMOD_MODE_LSB = 4,
    KC_DEMOD_MODE_CW = 5,
    KC_DEMOD_MODE_IQ = 6,
    KC_DEMOD_MODE_DPMR = 7,
    KC_DEMOD_MODE_DMR = 8,
    KC_DEMOD_MODE_PDT = 9,
    KC_DEMOD_MODE_NXDN48 = 10,
    KC_DEMOD_MODE_NXDN96 = 11,
    KC_DEMOD_MODE_P25 = 12,
    KC_DEMOD_MODE_YSF = 13,
    KC_DEMOD_MODE_DSTAR = 14,
    KC_DEMOD_MODE_TETRA = 15,
    KC_DEMOD_MODE_DTMB = 18,
    KC_DEMOD_MODE_DRM = 19,
    KC_DEMOD_MODE_WEFAX = 20,
    KC_DEMOD_MODE_FIELD_TONE = 255
};

enum kc_demod_format_id {
    KC_DEMOD_FMT_NONE = 0,
    KC_DEMOD_FMT_PCM16 = 1 /* Signed 16-bit LE PCM (mono or interleaved L, R) */
};

enum kc_demod_stream_state {
    KC_DEMOD_STATE_IDLE = 0,
    KC_DEMOD_STATE_WAITING_RX = 1,
    KC_DEMOD_STATE_STREAMING = 2,
    KC_DEMOD_STATE_ERROR = 3
};

enum kc_demod_subop {
    KC_DEMOD_OP_STATUS = 1,
    KC_DEMOD_OP_START = 2,
    KC_DEMOD_OP_STOP = 3,
    KC_DEMOD_OP_PULL = 4
};

/* Request START flags */
#define KC_DEMOD_START_GATE_SQUELCH (1u << 0)

/* Status reply flags */
#define KC_DEMOD_STAT_STREAMING (1u << 0)
#define KC_DEMOD_STAT_RX_RUNNING (1u << 1)
#define KC_DEMOD_STAT_SQUELCH_OPEN (1u << 2)
#define KC_DEMOD_STAT_STEREO_ACTIVE (1u << 3)
#define KC_DEMOD_STAT_STEREO_LOCKED (1u << 4)
#define KC_DEMOD_STAT_MUTED (1u << 5)
#define KC_DEMOD_STAT_OVERFLOW_SEEN (1u << 6)
#define KC_DEMOD_STAT_GATE_SQUELCH (1u << 7)

/* Pull reply flags */
#define KC_DEMOD_PULL_STREAMING (1u << 0)
#define KC_DEMOD_PULL_MORE_DATA (1u << 1)
#define KC_DEMOD_PULL_SESSION_ENDED (1u << 2)
#define KC_DEMOD_PULL_SQUELCH_OPEN (1u << 3)
#define KC_DEMOD_PULL_STEREO_ACTIVE (1u << 4)
#define KC_DEMOD_PULL_STEREO_LOCKED (1u << 5)
#define KC_DEMOD_PULL_DISCONTINUITY (1u << 6)
#define KC_DEMOD_PULL_MUTED (1u << 7)

/* Fixed wire payload sizes */
#define KC_DEMOD_REQ_STATUS_BYTES 4u
#define KC_DEMOD_REQ_START_BYTES 16u
#define KC_DEMOD_REQ_STOP_BYTES 8u
#define KC_DEMOD_REQ_PULL_BYTES 12u

#define KC_DEMOD_REPLY_STATUS_BYTES 64u
#define KC_DEMOD_REPLY_PULL_HDR 44u
#define KC_DEMOD_PULL_MAX_PAYLOAD 4000u /* KTOS_REPLY_FRAGMENT_BYTES (4044) - 44 */
#define KC_DEMOD_USB2_PULL_MAX_PAYLOAD 16000u

static inline uint16_t kc_demod_u16_le(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static inline uint32_t kc_demod_u32_le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static inline uint64_t kc_demod_u64_le(const uint8_t *p) {
    return (uint64_t)kc_demod_u32_le(p) | ((uint64_t)kc_demod_u32_le(p + 4) << 32);
}

static inline void kc_demod_put16_le(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xffu);
    p[1] = (uint8_t)((v >> 8) & 0xffu);
}

static inline void kc_demod_put32_le(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xffu);
    p[1] = (uint8_t)((v >> 8) & 0xffu);
    p[2] = (uint8_t)((v >> 16) & 0xffu);
    p[3] = (uint8_t)((v >> 24) & 0xffu);
}

static inline void kc_demod_put64_le(uint8_t *p, uint64_t v) {
    kc_demod_put32_le(p, (uint32_t)(v & 0xffffffffu));
    kc_demod_put32_le(p + 4, (uint32_t)(v >> 32));
}

#ifdef __cplusplus
}
#endif

#endif /* KC908_DEMOD_USB_PROTOCOL_H */
