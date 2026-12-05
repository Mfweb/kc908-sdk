/*
 * Copyright (c) 2026 Mfweb
 * SPDX-License-Identifier: MIT
 *
 * Built-in receiver demodulator PCM & telemetry streaming over USB3 (KTOS_DEMOD).
 */

#include "demod_usb_protocol.h"
#include "internal.h"

static uint32_t next_demod_id(ktos_device *device) {
    if (!++device->next_id) {
        ++device->next_id;
    }
    return device->next_id;
}

static void decode_demod_status(const uint8_t *p, ktos_demod_status_info *out) {
    if (!out) {
        return;
    }
    memset(out, 0, sizeof(*out));
    out->demod_mode = p[1];
    out->format = p[2];
    out->state = p[3];
    out->channels = p[4];
    out->native_channels = p[5];
    out->field_dbm_x10 = (int32_t)(int16_t)kc_demod_u16_le(p + 6u);
    out->session_id = kc_demod_u32_le(p + 8u);
    out->sample_rate_hz = kc_demod_u32_le(p + 12u);
    out->bandwidth_hz = kc_demod_u32_le(p + 16u);
    out->flags = kc_demod_u32_le(p + 20u);
    out->tuned_freq_hz = kc_demod_u64_le(p + 24u);
    out->frames_pushed = kc_demod_u64_le(p + 32u);
    out->frames_dropped = kc_demod_u64_le(p + 40u);
    out->queued_bytes = kc_demod_u32_le(p + 48u);
    out->last_error = (int32_t)kc_demod_u32_le(p + 52u);
    out->rms_dbfs_x10 = (int32_t)(int16_t)kc_demod_u16_le(p + 56u);
    out->peak_dbfs_x10 = (int32_t)(int16_t)kc_demod_u16_le(p + 58u);
    out->stereo_blend_pct = p[60];
}

static int demod_exchange(ktos_device *device, const uint8_t *req_data, size_t req_len,
                          uint8_t *wire_buf, size_t wire_cap, ktos_packet *reply) {
    if (!device || !sdk_transport_is_open(device)) {
        return sdk_failure(device, -EINVAL, "demod device");
    }
    if (device->backend != KTOS_BACKEND_CUSTOM) {
        return sdk_failure(device, -ENOTSUP, "demod requires KTOS custom firmware");
    }

    sdk_mutex_lock(&device->control);
    ktos_packet request = {
        .operation = KTOS_DEMOD,
        .id = next_demod_id(device),
        .data = req_data,
        .bytes = req_len,
    };
    int error = sdk_packet(device, &request, wire_buf, wire_cap, reply);
    sdk_mutex_unlock(&device->control);
    return error;
}

int KTOS_CALL ktos_demod_status(ktos_device *device, ktos_demod_status_info *out) {
    if (!out) {
        return sdk_failure(device, -EINVAL, "ktos_demod_status");
    }
    uint8_t req[KC_DEMOD_REQ_STATUS_BYTES] = {KC_DEMOD_USB_VERSION, KC_DEMOD_OP_STATUS, 0u, 0u};
    uint8_t wire[256];
    ktos_packet reply;
    int error = demod_exchange(device, req, sizeof(req), wire, sizeof(wire), &reply);
    if (error) {
        return error;
    }
    if (reply.bytes < KC_DEMOD_REPLY_STATUS_BYTES || reply.data[0] != KC_DEMOD_USB_VERSION) {
        return sdk_failure(device, -EPROTO, "ktos_demod_status reply");
    }
    decode_demod_status(reply.data, out);
    return 0;
}

int KTOS_CALL ktos_demod_start(ktos_device *device, const ktos_demod_start_config *config,
                               ktos_demod_status_info *out) {
    uint8_t req[KC_DEMOD_REQ_START_BYTES];
    memset(req, 0, sizeof(req));
    req[0] = KC_DEMOD_USB_VERSION;
    req[1] = KC_DEMOD_OP_START;
    if (config) {
        req[2] = (uint8_t)((config->format ? config->format : KTOS_DEMOD_FMT_PCM16) & 0xffu);
        req[3] = (uint8_t)(config->channels & 0xffu);
        kc_demod_put32_le(req + 4u, config->sample_rate_hz);
        kc_demod_put32_le(req + 8u, config->flags);
    } else {
        req[2] = KC_DEMOD_FMT_PCM16;
        req[3] = 0u;
        kc_demod_put32_le(req + 4u, KC_DEMOD_NATIVE_RATE_HZ);
        kc_demod_put32_le(req + 8u, 0u);
    }

    uint8_t wire[256];
    ktos_packet reply;
    int error = demod_exchange(device, req, sizeof(req), wire, sizeof(wire), &reply);
    if (error) {
        return error;
    }
    if (reply.bytes < KC_DEMOD_REPLY_STATUS_BYTES || reply.data[0] != KC_DEMOD_USB_VERSION) {
        return sdk_failure(device, -EPROTO, "ktos_demod_start reply");
    }
    decode_demod_status(reply.data, out);
    return 0;
}

int KTOS_CALL ktos_demod_stop(ktos_device *device, uint32_t session_id,
                              ktos_demod_status_info *out) {
    uint8_t req[KC_DEMOD_REQ_STOP_BYTES];
    memset(req, 0, sizeof(req));
    req[0] = KC_DEMOD_USB_VERSION;
    req[1] = KC_DEMOD_OP_STOP;
    kc_demod_put32_le(req + 4u, session_id);

    uint8_t wire[256];
    ktos_packet reply;
    int error = demod_exchange(device, req, sizeof(req), wire, sizeof(wire), &reply);
    if (error) {
        return error;
    }
    if (reply.bytes < KC_DEMOD_REPLY_STATUS_BYTES || reply.data[0] != KC_DEMOD_USB_VERSION) {
        return sdk_failure(device, -EPROTO, "ktos_demod_stop reply");
    }
    decode_demod_status(reply.data, out);
    return 0;
}

int KTOS_CALL ktos_demod_pull(ktos_device *device, uint32_t session_id, void *buffer,
                              uint32_t capacity, uint32_t *actual, ktos_demod_pull_info *info) {
    if (!actual || (!buffer && capacity > 0u)) {
        return sdk_failure(device, -EINVAL, "ktos_demod_pull");
    }
    *actual = 0u;
    uint32_t req_max = capacity > KC_DEMOD_PULL_MAX_PAYLOAD ? KC_DEMOD_PULL_MAX_PAYLOAD : capacity;
    uint8_t req[KC_DEMOD_REQ_PULL_BYTES];
    memset(req, 0, sizeof(req));
    req[0] = KC_DEMOD_USB_VERSION;
    req[1] = KC_DEMOD_OP_PULL;
    kc_demod_put16_le(req + 2u, (uint16_t)req_max);
    kc_demod_put32_le(req + 4u, session_id);

    uint8_t wire[4096];
    ktos_packet reply;
    int error = demod_exchange(device, req, sizeof(req), wire, sizeof(wire), &reply);
    if (error) {
        return error;
    }
    if (reply.bytes < KC_DEMOD_REPLY_PULL_HDR || reply.data[0] != KC_DEMOD_USB_VERSION) {
        return sdk_failure(device, -EPROTO, "ktos_demod_pull reply");
    }
    uint32_t payload_bytes = kc_demod_u32_le(reply.data + 40u);
    if (payload_bytes > reply.bytes - KC_DEMOD_REPLY_PULL_HDR || payload_bytes > capacity) {
        return sdk_failure(device, -EPROTO, "ktos_demod_pull length");
    }
    if (info) {
        memset(info, 0, sizeof(*info));
        info->demod_mode = reply.data[1];
        info->format = reply.data[2];
        info->state = reply.data[3];
        info->channels = reply.data[4];
        info->stereo_blend_pct = reply.data[5];
        info->field_dbm_x10 = (int32_t)(int16_t)kc_demod_u16_le(reply.data + 6u);
        info->session_id = kc_demod_u32_le(reply.data + 8u);
        info->flags = kc_demod_u32_le(reply.data + 12u);
        info->sample_rate_hz = kc_demod_u32_le(reply.data + 16u);
        info->bandwidth_hz = kc_demod_u32_le(reply.data + 20u);
        info->tuned_freq_hz = kc_demod_u64_le(reply.data + 24u);
        info->frames_dropped = kc_demod_u32_le(reply.data + 32u);
        info->queued_bytes_after = kc_demod_u32_le(reply.data + 36u);
    }
    if (payload_bytes > 0u) {
        memcpy(buffer, reply.data + KC_DEMOD_REPLY_PULL_HDR, payload_bytes);
    }
    *actual = payload_bytes;
    return 0;
}
