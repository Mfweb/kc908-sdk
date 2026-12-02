/*
 * Copyright (c) 2026 Mfweb
 * SPDX-License-Identifier: MIT
 *
 * Real-time protocol analyzer PCAP / PCAPNG streaming over USB3 (KTOS_PCAP).
 */

#include "internal.h"
#include "pcap_usb_protocol.h"

static uint32_t next_pcap_id(ktos_device *device) {
    if (!++device->next_id) {
        ++device->next_id;
    }
    return device->next_id;
}

static void decode_status_reply(const uint8_t *p, ktos_pcap_status_info *out) {
    if (!out) {
        return;
    }
    memset(out, 0, sizeof(*out));
    out->protocol        = p[1];
    out->format          = p[2];
    out->state           = p[3];
    out->linktype        = kc_pcap_u32_le(p + 4u);
    out->session_id      = kc_pcap_u32_le(p + 8u);
    out->available_mask  = kc_pcap_u32_le(p + 12u);
    out->current_channel = kc_pcap_u32_le(p + 16u);
    out->flags           = kc_pcap_u32_le(p + 20u);
    out->frames_pushed   = kc_pcap_u64_le(p + 24u);
    out->frames_dropped  = kc_pcap_u64_le(p + 32u);
    out->queued_bytes    = kc_pcap_u32_le(p + 40u);
    out->last_error      = (int32_t)kc_pcap_u32_le(p + 44u);
}

static int pcap_exchange(ktos_device *device, const uint8_t *req_data, size_t req_len,
                         uint8_t *wire_buf, size_t wire_cap, ktos_packet *reply) {
    if (!device || !sdk_transport_is_open(device)) {
        return sdk_failure(device, -EINVAL, "pcap device");
    }
    if (device->backend != KTOS_BACKEND_CUSTOM) {
        return sdk_failure(device, -ENOTSUP, "pcap requires KTOS custom firmware");
    }

    sdk_mutex_lock(&device->control);
    ktos_packet request = {
        .operation = KTOS_PCAP,
        .id        = next_pcap_id(device),
        .data      = req_data,
        .bytes     = req_len,
    };
    int error = sdk_packet(device, &request, wire_buf, wire_cap, reply);
    sdk_mutex_unlock(&device->control);
    return error;
}

int KTOS_CALL ktos_pcap_status(ktos_device *device, ktos_pcap_status_info *out) {
    if (!out) {
        return sdk_failure(device, -EINVAL, "ktos_pcap_status");
    }
    uint8_t     req[KC_PCAP_REQ_STATUS_BYTES] = {KC_PCAP_USB_VERSION, KC_PCAP_OP_STATUS, 0u, 0u};
    uint8_t     wire[256];
    ktos_packet reply;
    int         error = pcap_exchange(device, req, sizeof(req), wire, sizeof(wire), &reply);
    if (error) {
        return error;
    }
    if (reply.bytes < KC_PCAP_REPLY_STATUS_BYTES || reply.data[0] != KC_PCAP_USB_VERSION) {
        return sdk_failure(device, -EPROTO, "ktos_pcap_status reply");
    }
    decode_status_reply(reply.data, out);
    return 0;
}

int KTOS_CALL ktos_pcap_start(ktos_device *device, const ktos_pcap_start_config *config,
                              ktos_pcap_status_info *out) {
    uint8_t req[KC_PCAP_REQ_START_BYTES];
    memset(req, 0, sizeof(req));
    req[0] = KC_PCAP_USB_VERSION;
    req[1] = KC_PCAP_OP_START;
    if (config) {
        req[2] = (uint8_t)(config->protocol & 0xffu);
        req[3] = (uint8_t)(config->flags & 0xffu);
        kc_pcap_put32_le(req + 4u, config->channel);
        req[8] = (uint8_t)(config->band_region & 0xffu);
    } else {
        req[2] = KTOS_PCAP_PROTO_AUTO;
        req[3] = KTOS_PCAP_START_INCLUDE_HEADER;
    }

    uint8_t     wire[256];
    ktos_packet reply;
    int         error = pcap_exchange(device, req, sizeof(req), wire, sizeof(wire), &reply);
    if (error) {
        return error;
    }
    if (reply.bytes < KC_PCAP_REPLY_STATUS_BYTES || reply.data[0] != KC_PCAP_USB_VERSION) {
        return sdk_failure(device, -EPROTO, "ktos_pcap_start reply");
    }
    decode_status_reply(reply.data, out);
    return 0;
}

int KTOS_CALL ktos_pcap_stop(ktos_device *device, uint32_t session_id, uint32_t stop_flags,
                             ktos_pcap_status_info *out) {
    uint8_t req[KC_PCAP_REQ_STOP_BYTES];
    memset(req, 0, sizeof(req));
    req[0] = KC_PCAP_USB_VERSION;
    req[1] = KC_PCAP_OP_STOP;
    req[2] = (uint8_t)(stop_flags & 0xffu);
    kc_pcap_put32_le(req + 4u, session_id);

    uint8_t     wire[256];
    ktos_packet reply;
    int         error = pcap_exchange(device, req, sizeof(req), wire, sizeof(wire), &reply);
    if (error) {
        return error;
    }
    if (reply.bytes < KC_PCAP_REPLY_STATUS_BYTES || reply.data[0] != KC_PCAP_USB_VERSION) {
        return sdk_failure(device, -EPROTO, "ktos_pcap_stop reply");
    }
    decode_status_reply(reply.data, out);
    return 0;
}

int KTOS_CALL ktos_pcap_set_channel(ktos_device *device, uint32_t channel, uint32_t band_region,
                                    uint32_t lock_channel, ktos_pcap_status_info *out) {
    uint8_t req[KC_PCAP_REQ_SET_CHANNEL_BYTES];
    memset(req, 0, sizeof(req));
    req[0] = KC_PCAP_USB_VERSION;
    req[1] = KC_PCAP_OP_SET_CHANNEL;
    req[2] = (uint8_t)(band_region & 0xffu);
    req[3] = lock_channel ? 1u : 0u;
    kc_pcap_put32_le(req + 4u, channel);

    uint8_t     wire[256];
    ktos_packet reply;
    int         error = pcap_exchange(device, req, sizeof(req), wire, sizeof(wire), &reply);
    if (error) {
        return error;
    }
    if (reply.bytes < KC_PCAP_REPLY_STATUS_BYTES || reply.data[0] != KC_PCAP_USB_VERSION) {
        return sdk_failure(device, -EPROTO, "ktos_pcap_set_channel reply");
    }
    decode_status_reply(reply.data, out);
    return 0;
}

int KTOS_CALL ktos_pcap_pull(ktos_device *device, uint32_t session_id, void *buffer,
                             uint32_t capacity, uint32_t *actual, ktos_pcap_pull_info *info) {
    if (!actual || (!buffer && capacity > 0u)) {
        return sdk_failure(device, -EINVAL, "ktos_pcap_pull");
    }
    *actual          = 0u;
    uint32_t req_max = capacity > KC_PCAP_PULL_MAX_PAYLOAD ? KC_PCAP_PULL_MAX_PAYLOAD : capacity;
    uint8_t  req[KC_PCAP_REQ_PULL_BYTES];
    memset(req, 0, sizeof(req));
    req[0] = KC_PCAP_USB_VERSION;
    req[1] = KC_PCAP_OP_PULL;
    kc_pcap_put16_le(req + 2u, (uint16_t)req_max);
    kc_pcap_put32_le(req + 4u, session_id);

    uint8_t     wire[4096];
    ktos_packet reply;
    int         error = pcap_exchange(device, req, sizeof(req), wire, sizeof(wire), &reply);
    if (error) {
        return error;
    }
    if (reply.bytes < KC_PCAP_REPLY_PULL_HDR || reply.data[0] != KC_PCAP_USB_VERSION) {
        return sdk_failure(device, -EPROTO, "ktos_pcap_pull reply");
    }
    uint32_t payload_bytes = kc_pcap_u32_le(reply.data + 20u);
    if (payload_bytes > reply.bytes - KC_PCAP_REPLY_PULL_HDR || payload_bytes > capacity) {
        return sdk_failure(device, -EPROTO, "ktos_pcap_pull length");
    }
    if (info) {
        memset(info, 0, sizeof(*info));
        info->protocol           = reply.data[1];
        info->format             = reply.data[2];
        info->state              = reply.data[3];
        info->session_id         = kc_pcap_u32_le(reply.data + 4u);
        info->flags              = kc_pcap_u32_le(reply.data + 8u);
        info->frames_dropped     = kc_pcap_u32_le(reply.data + 12u);
        info->queued_bytes_after = kc_pcap_u32_le(reply.data + 16u);
    }
    if (payload_bytes > 0u) {
        memcpy(buffer, reply.data + KC_PCAP_REPLY_PULL_HDR, payload_bytes);
    }
    *actual = payload_bytes;
    return 0;
}
