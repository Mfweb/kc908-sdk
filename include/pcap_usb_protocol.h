/*
 * Copyright (c) 2026 Mfweb
 * SPDX-License-Identifier: MIT
 *
 * Wire protocol for real-time protocol analyzer PCAP/PCAPNG streaming over USB3
 * via KTOS_PCAP (ktos_protocol operation = 8). All multi-byte fields are
 * fixed-width little-endian integers for strict 32/64-bit ABI independence.
 */

#ifndef KC908_PCAP_USB_PROTOCOL_H
#define KC908_PCAP_USB_PROTOCOL_H

#include <stddef.h>
#include <stdint.h>

#define KC_PCAP_USB_VERSION 1u

enum kc_pcap_protocol_id {
    KC_PCAP_PROTO_NONE   = 0,
    KC_PCAP_PROTO_WIFI   = 1, /* LINKTYPE_IEEE802_11_RADIOTAP (127), PCAP */
    KC_PCAP_PROTO_LORA   = 2, /* LINKTYPE_LORATAP (270), PCAP */
    KC_PCAP_PROTO_BT     = 3, /* LINKTYPE_BLUETOOTH_LE_LL_WITH_PHDR (256) / BREDR (255), PCAPNG */
    KC_PCAP_PROTO_ZIGBEE = 4  /* LINKTYPE_IEEE802_15_4_TAP (283), PCAPNG */
};

enum kc_pcap_format_id {
    KC_PCAP_FMT_NONE   = 0,
    KC_PCAP_FMT_PCAP   = 1,
    KC_PCAP_FMT_PCAPNG = 2
};

enum kc_pcap_stream_state {
    KC_PCAP_STATE_IDLE      = 0,
    KC_PCAP_STATE_STARTING  = 1,
    KC_PCAP_STATE_STREAMING = 2,
    KC_PCAP_STATE_STOPPING  = 3,
    KC_PCAP_STATE_ERROR     = 4
};

enum kc_pcap_subop {
    KC_PCAP_OP_STATUS      = 1,
    KC_PCAP_OP_START       = 2,
    KC_PCAP_OP_STOP        = 3,
    KC_PCAP_OP_PULL        = 4,
    KC_PCAP_OP_SET_CHANNEL = 5
};

/* Request START flags */
#define KC_PCAP_START_INCLUDE_HEADER (1u << 0)
#define KC_PCAP_START_AUTO_LAUNCH    (1u << 1)
#define KC_PCAP_START_LOCK_CHANNEL   (1u << 2)

/* Request STOP flags */
#define KC_PCAP_STOP_ANALYZER_IF_AUTO (1u << 0)
#define KC_PCAP_STOP_ANALYZER_FORCE   (1u << 1)

/* Status reply flags */
#define KC_PCAP_STAT_STREAMING        (1u << 0)
#define KC_PCAP_STAT_ANALYZER_RUNNING (1u << 1)
#define KC_PCAP_STAT_HEADER_PENDING   (1u << 2)
#define KC_PCAP_STAT_AUTO_STARTED     (1u << 3)
#define KC_PCAP_STAT_OVERFLOW_SEEN    (1u << 4)

/* Pull reply flags */
#define KC_PCAP_PULL_STREAMING       (1u << 0)
#define KC_PCAP_PULL_MORE_DATA       (1u << 1)
#define KC_PCAP_PULL_HEADER_INCLUDED (1u << 2)
#define KC_PCAP_PULL_SESSION_ENDED   (1u << 3)

/* Available protocol bitmask in STATUS reply */
#define KC_PCAP_AVAIL_WIFI   (1u << KC_PCAP_PROTO_WIFI)
#define KC_PCAP_AVAIL_LORA   (1u << KC_PCAP_PROTO_LORA)
#define KC_PCAP_AVAIL_BT     (1u << KC_PCAP_PROTO_BT)
#define KC_PCAP_AVAIL_ZIGBEE (1u << KC_PCAP_PROTO_ZIGBEE)

/* Standard Wireshark LINKTYPE / DLT numbers */
#define KC_PCAP_DLT_IEEE802_11_RADIOTAP 127u
#define KC_PCAP_DLT_BLUETOOTH_BREDR_BB  255u
#define KC_PCAP_DLT_BLUETOOTH_LE_PHDR   256u
#define KC_PCAP_DLT_LORATAP             270u
#define KC_PCAP_DLT_IEEE802_15_4_TAP    283u

/* Fixed wire payload sizes */
#define KC_PCAP_REQ_STATUS_BYTES      4u
#define KC_PCAP_REQ_START_BYTES       16u
#define KC_PCAP_REQ_STOP_BYTES        8u
#define KC_PCAP_REQ_PULL_BYTES        12u
#define KC_PCAP_REQ_SET_CHANNEL_BYTES 12u

#define KC_PCAP_REPLY_STATUS_BYTES 48u
#define KC_PCAP_REPLY_PULL_HDR     24u
#define KC_PCAP_PULL_MAX_PAYLOAD   4020u /* KTOS_REPLY_FRAGMENT_BYTES (4044) - 24 */

static inline uint16_t kc_pcap_u16_le(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static inline uint32_t kc_pcap_u32_le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static inline uint64_t kc_pcap_u64_le(const uint8_t *p) {
    return (uint64_t)kc_pcap_u32_le(p) | ((uint64_t)kc_pcap_u32_le(p + 4) << 32);
}

static inline void kc_pcap_put16_le(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xffu);
    p[1] = (uint8_t)((v >> 8) & 0xffu);
}

static inline void kc_pcap_put32_le(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xffu);
    p[1] = (uint8_t)((v >> 8) & 0xffu);
    p[2] = (uint8_t)((v >> 16) & 0xffu);
    p[3] = (uint8_t)((v >> 24) & 0xffu);
}

static inline void kc_pcap_put64_le(uint8_t *p, uint64_t v) {
    kc_pcap_put32_le(p, (uint32_t)(v & 0xffffffffu));
    kc_pcap_put32_le(p + 4, (uint32_t)(v >> 32));
}

#endif /* KC908_PCAP_USB_PROTOCOL_H */
