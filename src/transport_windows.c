/*
 * Copyright (c) 2026 Mfweb
 * SPDX-License-Identifier: MIT
 *
 * Windows FTDI D3XX transport layer: dynamic FTD3XX.dll loader, pre-armed
 * asynchronous control pipe framing, and overlapped IQ streaming.
 */

#include "internal.h"

#include <stdlib.h>

static int sdk_ft(ktos_device *device, ULONG status, const char *operation) {
    return status ? sdk_failure(device, -1000 - (int)status, operation) : 0;
}

/* -------------------------------------------------------------------------- */
/* Dynamic FTD3XX.dll loader                                                  */
/* -------------------------------------------------------------------------- */

static int sdk_ft_load(ft_api *api) {
    WCHAR   path[MAX_PATH];
    HMODULE self = NULL;

    api->module = NULL;

    /* Prefer FTD3XX.dll located right next to kcsdr.dll. */
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                               GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCWSTR)(uintptr_t)&sdk_ft_load, &self)) {
        DWORD length = GetModuleFileNameW(self, path, MAX_PATH);
        if (length > 0 && length < MAX_PATH) {
            WCHAR *slash = wcsrchr(path, L'\\');
            if (slash && (size_t)(slash - path) + 12 < MAX_PATH) {
                wcscpy(slash + 1, L"FTD3XX.dll");
                api->module = LoadLibraryExW(
                    path, NULL, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
            }
        }
    }

    /* Fall back to the host application directory and System32. */
    if (!api->module) {
        api->module = LoadLibraryExW(
            L"FTD3XX.dll", NULL, LOAD_LIBRARY_SEARCH_APPLICATION_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    }
    if (!api->module) {
        return -(int)GetLastError();
    }

#define LOAD_FT_PROC(member, symbol)                                                               \
    do {                                                                                           \
        FARPROC proc_ = GetProcAddress(api->module, symbol);                                       \
        if (!proc_) {                                                                              \
            goto fail;                                                                             \
        }                                                                                          \
        memcpy(&api->member, &proc_, sizeof(api->member));                                         \
    } while (0)

    LOAD_FT_PROC(list, "FT_CreateDeviceInfoList");
    LOAD_FT_PROC(create, "FT_Create");
    LOAD_FT_PROC(close, "FT_Close");
    LOAD_FT_PROC(vidpid, "FT_GetVIDPID");
    LOAD_FT_PROC(timeout, "FT_SetPipeTimeout");
    LOAD_FT_PROC(abort, "FT_AbortPipe");
    LOAD_FT_PROC(read, "FT_ReadPipe");
    LOAD_FT_PROC(write, "FT_WritePipe");
    LOAD_FT_PROC(initialize, "FT_InitializeOverlapped");
    LOAD_FT_PROC(release, "FT_ReleaseOverlapped");
    LOAD_FT_PROC(complete, "FT_GetOverlappedResult");
    LOAD_FT_PROC(stream, "FT_SetStreamPipe");
    LOAD_FT_PROC(clear, "FT_ClearStreamPipe");

#undef LOAD_FT_PROC
    return 0;

fail:
    FreeLibrary(api->module);
    memset(api, 0, sizeof(*api));
    return -ENOSYS;
}

/* -------------------------------------------------------------------------- */
/* Control pipe overlapped helpers                                            */
/* -------------------------------------------------------------------------- */

static void control_abort(ktos_device *device) {
    sdk_transport *t = &device->transport;
    t->api.abort(t->handle, PIPE_CTRL_IN);
    if (t->control_pending) {
        uint64_t deadline = sdk_monotonic_ms() + 500u;
        for (;;) {
            ULONG bytes  = 0;
            ULONG status = t->api.complete(t->handle, &t->control_overlap, &bytes, FALSE);
            if (status != FT_IO_PENDING && status != FT_IO_INCOMPLETE) {
                t->control_pending = 0;
                break;
            }
            uint64_t now = sdk_monotonic_ms();
            if (now >= deadline) {
                break;
            }
            DWORD wait_ms = (DWORD)(deadline - now);
            if (wait_ms > 20u) {
                wait_ms = 20u;
            }
            if (t->control_overlap.hEvent) {
                if (WaitForSingleObject(t->control_overlap.hEvent, wait_ms) == WAIT_OBJECT_0) {
                    status = t->api.complete(t->handle, &t->control_overlap, &bytes, FALSE);
                    if (status != FT_IO_PENDING && status != FT_IO_INCOMPLETE) {
                        t->control_pending = 0;
                        break;
                    }
                    sdk_sleep_ms(1u);
                }
            } else {
                sdk_sleep_ms(wait_ms > 5u ? 5u : wait_ms);
            }
        }
    }
}

static void control_release(ktos_device *device) {
    sdk_transport *t = &device->transport;
    if (t->control_pending) {
        control_abort(device);
    }
    if (t->control_initialized && !t->control_pending) {
        t->api.release(t->handle, &t->control_overlap);
        t->control_initialized = 0;
    }
}

static int control_submit(ktos_device *device, size_t offset) {
    sdk_transport *t = &device->transport;
    if (t->control_pending) {
        return sdk_failure(device, -EBUSY, "control read still pending");
    }
    if (!t->control_initialized) {
        int error = sdk_ft(device, t->api.initialize(t->handle, &t->control_overlap),
                           "control initialize");
        if (error) {
            return error;
        }
        t->control_initialized = 1;
    }

    t->control_bytes = 0;
    ULONG status     = t->api.read(t->handle, PIPE_CTRL_IN, t->control_buffer + offset,
                                   WIRE_IN_CHUNK, &t->control_bytes, &t->control_overlap);

    t->control_pending = (status == FT_IO_PENDING);
    if (status && status != FT_IO_PENDING) {
        control_abort(device);
        return sdk_ft(device, status, "control submit");
    }
    return 0;
}

static int control_complete(ktos_device *device, ULONG *actual, uint64_t deadline_ms) {
    sdk_transport *t = &device->transport;
    if (t->control_pending) {
        ULONG status = FT_IO_INCOMPLETE;
        for (;;) {
            status = t->api.complete(t->handle, &t->control_overlap, &t->control_bytes, FALSE);
            if (status != FT_IO_PENDING && status != FT_IO_INCOMPLETE) {
                t->control_pending = 0;
                break;
            }
            uint64_t now = sdk_monotonic_ms();
            if (now >= deadline_ms) {
                control_abort(device);
                return sdk_failure(device, -ETIMEDOUT, "control completion timeout");
            }
            DWORD wait_ms = (DWORD)(deadline_ms - now);
            if (wait_ms > 50u) {
                wait_ms = 50u;
            }
            if (t->control_overlap.hEvent) {
                if (WaitForSingleObject(t->control_overlap.hEvent, wait_ms) == WAIT_OBJECT_0) {
                    status = t->api.complete(t->handle, &t->control_overlap, &t->control_bytes,
                                             FALSE);
                    if (status != FT_IO_PENDING && status != FT_IO_INCOMPLETE) {
                        t->control_pending = 0;
                        break;
                    }
                    sdk_sleep_ms(1u);
                }
            } else {
                sdk_sleep_ms(wait_ms > 5u ? 5u : wait_ms);
            }
        }
        if (status) {
            control_abort(device);
            return sdk_ft(device, status, "control completion");
        }
    }
    *actual = t->control_bytes;
    return 0;
}

/* -------------------------------------------------------------------------- */
/* Transport lifecycle                                                        */
/* -------------------------------------------------------------------------- */

int sdk_transport_open(ktos_device *device, uint32_t index) {
    sdk_transport *t = &device->transport;

    sdk_mutex_init(&t->abort_lock);
    t->locks_initialized = 1;

    int error = sdk_ft_load(&t->api);
    if (error) {
        return error;
    }

    ULONG count = 0;
    error       = sdk_ft(device, t->api.list(&count), "enumerate FT601");
    if (error || index >= count) {
        if (!error) {
            error = sdk_failure(device, -ENODEV, "FT601 device index is not enumerated");
        }
        return error;
    }

    void *handle = NULL;
    error        = sdk_ft(device, t->api.create((void *)(uintptr_t)index, 0x10, &handle),
                          "open FT601");
    if (error) {
        return error;
    }
    t->handle = handle;

    USHORT vid = 0, pid = 0;
    error = sdk_ft(device, t->api.vidpid(t->handle, &vid, &pid), "USB identity");
    if (!error && (vid != FT601_VID || pid != FT601_PID)) {
        error = sdk_failure(device, -ENODEV, "unexpected USB VID/PID");
    }
    if (error) {
        return error;
    }

    /* Reset any stuck pipe state from an abruptly killed host process without
     * issuing FT_FlushPipe (unsupported on FT601 control IN, returns FT_OTHER_ERROR)
     * or a short-timeout synchronous read that breaks subsequent overlapped I/O. */
    (void)t->api.abort(t->handle, PIPE_CTRL_IN);

    const UCHAR pipes[4] = {PIPE_CTRL_OUT, PIPE_IQ_OUT, PIPE_CTRL_IN, PIPE_IQ_IN};
    for (unsigned i = 0; i < 4; i++) {
        ULONG timeout_ms = (pipes[i] == PIPE_IQ_IN) ? 500u : 3500u;
        error            = sdk_ft(device, t->api.timeout(t->handle, pipes[i], timeout_ms),
                                  "pipe timeout");
        if (error) {
            return error;
        }
    }
    return 0;
}

int sdk_transport_is_open(const ktos_device *device) {
    return device && device->transport.handle != NULL;
}

void sdk_transport_abort_rx(ktos_device *device) {
    if (!device || !device->transport.locks_initialized) {
        return;
    }
    sdk_transport *t = &device->transport;
    sdk_mutex_lock(&t->abort_lock);
    if (t->handle && sdk_atomic_load(&device->streaming)) {
        t->api.abort(t->handle, PIPE_IQ_IN);
    }
    sdk_mutex_unlock(&t->abort_lock);
}

void sdk_transport_close(ktos_device *device) {
    sdk_transport *t = &device->transport;
    if (t->handle) {
        control_release(device);
        t->api.close(t->handle);
        if (t->locks_initialized) {
            sdk_mutex_lock(&t->abort_lock);
            t->handle = NULL;
            sdk_mutex_unlock(&t->abort_lock);
        } else {
            t->handle = NULL;
        }
    }
    if (t->locks_initialized && sdk_transport_can_free(device)) {
        sdk_mutex_destroy(&t->abort_lock);
        t->locks_initialized = 0;
    }
    /* Keep FTD3XX.dll resident: the Windows driver may still unwind aborted
     * requests briefly after FT_Close(). The OS reclaims it at process exit. */
}

int sdk_transport_can_free(const ktos_device *device) {
    const sdk_transport *t = &device->transport;
    if (t->control_pending) {
        return 0;
    }
    for (unsigned i = 0; i < IQ_WIN_MAX_SLOTS; i++) {
        if (t->slots[i].pending) {
            return 0;
        }
    }
    return 1;
}

/* -------------------------------------------------------------------------- */
/* Control wire framing                                                       */
/* -------------------------------------------------------------------------- */

int sdk_wire(ktos_device *device, uint32_t op, const void *data, size_t size, uint8_t *reply,
             size_t capacity, size_t *bytes) {
    sdk_transport *t = &device->transport;
    if (size > 188 || (size && !data)) {
        return sdk_failure(device, -EINVAL, "command size");
    }

    uint8_t packet[WIRE_OUT_SIZE] = {0};
    write32(packet + 4, 0x80000000u + (uint32_t)size + 12u);
    write32(packet + 8, op);
    if (size) {
        memcpy(packet + 12, data, size);
    }

    /* Arm the asynchronous IN read before writing OUT so host thread scheduling
     * cannot miss the FPGA's short TX-ready window. */
    int error = reply ? control_submit(device, 0) : 0;
    if (error) {
        return error;
    }

    ULONG actual = 0;
    error = sdk_ft(device,
                   t->api.write(t->handle, PIPE_CTRL_OUT, packet, sizeof(packet), &actual, NULL),
                   "control write");
    if (error || actual != sizeof(packet)) {
        if (reply) {
            control_abort(device);
        }
        return error ? error : sdk_failure(device, -EIO, "short control write");
    }

    if (!reply) {
        sdk_sleep_ms(5);
        return 0;
    }

    uint8_t *block       = t->control_buffer;
    size_t   used        = 0;
    uint32_t expected_op = (op == 0x42u) ? 0x41u : op;
    uint64_t deadline    = sdk_monotonic_ms() + 1500u;

    while (sdk_monotonic_ms() < deadline) {
        actual = 0;
        error  = control_complete(device, &actual, deadline);
        if (error) {
            return error;
        }
        if (!actual || actual > WIRE_IN_CHUNK) {
            return sdk_failure(device, -EIO, "short control read");
        }
        used += actual;

        for (size_t at = 0; at + 20 <= used; at += 4) {
            if (read32(block + at) != WIRE_MAGIC_0 || read32(block + at + 4) != WIRE_MAGIC_1) {
                continue;
            }
            uint32_t length = read32(block + at + 12) & 0xffffu;
            if (length < 12 || length > 4088) {
                return sdk_failure(device, -EPROTO, "reply length");
            }

            size_t count = length - 12;
            if (at + 20 + count > used) {
                memmove(block, block + at, used - at);
                used -= at;
                break;
            }
            if (read32(block + at + 16) != expected_op) {
                continue;
            }
            if (count > capacity) {
                return sdk_failure(device, -ENOSPC, "reply capacity");
            }

            memcpy(reply, block + at + 20, count);
            *bytes = count;
            return 0;
        }

        if (used >= WIRE_IN_CHUNK) {
            memcpy(block, block + used - 16, 16);
            used = 16;
        }

        error = control_submit(device, used);
        if (error) {
            return error;
        }
    }

    control_abort(device);
    return sdk_failure(device, -ETIMEDOUT, "control deadline");
}

/* -------------------------------------------------------------------------- */
/* Overlapped IQ RX streaming and synchronous IQ TX                           */
/* -------------------------------------------------------------------------- */

/* A previous owner may have exited without draining its stream. Clear
 * the data pipe after the control handshake, before RX can start. */
int sdk_rx_reset_session(ktos_device *device) {
    sdk_transport *t = &device->transport;
    ULONG status = t->api.stream(t->handle, FALSE, FALSE, PIPE_IQ_IN, IQ_CHUNK);
    if (status) {
        return sdk_ft(device, status, "IQ reset stream");
    }
    ULONG aborted = t->api.abort(t->handle, PIPE_IQ_IN);
    ULONG cleared = t->api.clear(t->handle, FALSE, FALSE, PIPE_IQ_IN);
    return sdk_ft(device, aborted ? aborted : cleared, "IQ reset");
}

static int submit_iq_slot(ktos_device *device, iq_slot *slot) {
    sdk_transport *t      = &device->transport;
    ULONG          actual = 0;

    sdk_mutex_lock(&t->abort_lock);
    if (sdk_atomic_load(&device->stopping)) {
        sdk_mutex_unlock(&t->abort_lock);
        return -ECANCELED;
    }
    ULONG status = t->api.read(t->handle, PIPE_IQ_IN, slot->data, IQ_CHUNK, &actual,
                               &slot->overlap);
    if (!status || status == FT_IO_PENDING) {
        slot->pending = (status == FT_IO_PENDING);
        slot->bytes   = status ? 0 : actual;
        slot->used    = 0;
    }
    sdk_mutex_unlock(&t->abort_lock);

    if (status && status != FT_IO_PENDING) {
        return sdk_ft(device, status, "IQ submit");
    }
    return 0;
}

/* Preserve the original first read. Append at most two requests after a
 * full slot is recycled. The next pointer follows submission order, even
 * while the queue grows or a caller consumes the slot in several reads. */
static int enqueue_iq_slot(ktos_device *device, unsigned index) {
    sdk_transport *t    = &device->transport;
    iq_slot       *slot = &t->slots[index];
    if (slot->pending || slot->data) {
        return -EBUSY;
    }
    slot->data = malloc(IQ_CHUNK);
    if (!slot->data) {
        return -ENOMEM;
    }
    ULONG status = t->api.initialize(t->handle, &slot->overlap);
    if (status) {
        free(slot->data);
        slot->data = NULL;
        /* Optional OVERLAPPED allocation failed before any I/O was issued. */
        if (index >= IQ_SLOTS) {
            return -ENOMEM;
        }
        return sdk_ft(device, status, "IQ initialize");
    }
    slot->initialized = 1;
    return submit_iq_slot(device, slot);
}

static int recycle_iq_slot(ktos_device *device, iq_slot *slot) {
    sdk_transport *t = &device->transport;
    int error = submit_iq_slot(device, slot);
    if (error) {
        return error;
    }
    device->slot = slot->next;
    for (unsigned i = 0; i < 2 && t->active_slots < t->target_slots; ++i) {
        if (sdk_atomic_load(&device->stopping)) {
            break;
        }
        unsigned index = t->active_slots;
        error = enqueue_iq_slot(device, index);
        if (error == -ENOMEM) {
            t->target_slots = t->active_slots;
            break;
        }
        if (error) {
            return error;
        }
        slot->next = index;
        slot = &t->slots[index];
        slot->next = device->slot;
        ++t->active_slots;
    }
    return 0;
}

void sdk_rx_release(ktos_device *device) {
    sdk_transport *t         = &device->transport;
    unsigned       allocated = (unsigned)sdk_atomic_load(&device->streaming);
    for (unsigned i = 0; i < IQ_WIN_MAX_SLOTS; i++) {
        allocated |= t->slots[i].initialized || t->slots[i].data || t->slots[i].pending;
    }
    if (!allocated) {
        return;
    }

    sdk_transport_abort_rx(device);

    for (unsigned i = 0; i < IQ_WIN_MAX_SLOTS; i++) {
        iq_slot *slot = &t->slots[i];
        if (slot->pending) {
            ULONG bytes  = 0;
            ULONG status = t->api.complete(t->handle, &slot->overlap, &bytes, TRUE);
            /* Never free a buffer still owned by an incomplete kernel request. */
            if (status == FT_IO_PENDING || status == FT_IO_INCOMPLETE) {
                continue;
            }
            slot->pending = 0;
        }
        if (slot->initialized) {
            t->api.release(t->handle, &slot->overlap);
        }
        free(slot->data);
        memset(slot, 0, sizeof(*slot));
    }

    sdk_mutex_lock(&t->abort_lock);
    int was_streaming = sdk_atomic_load(&device->streaming);
    sdk_atomic_store(&device->streaming, 0);
    if (was_streaming && t->handle) {
        t->api.clear(t->handle, FALSE, FALSE, PIPE_IQ_IN);
    }
    sdk_mutex_unlock(&t->abort_lock);
    device->slot = 0;
}

/* A stale stream can leave even the first overlapped read pending past
 * the driver timeout. Leave it owned until sdk_rx_release aborts the pipe. */
static int complete_iq(ktos_device *device, iq_slot *slot) {
    sdk_transport *t = &device->transport;
    uint64_t deadline = sdk_monotonic_ms() + 2500;
    for (;;) {
        ULONG result = t->api.complete(t->handle, &slot->overlap, &slot->bytes, FALSE);
        if (result != FT_IO_PENDING && result != FT_IO_INCOMPLETE) {
            slot->pending = 0;
            return sdk_ft(device, result, "IQ completion");
        }
        if (sdk_monotonic_ms() >= deadline || sdk_atomic_load(&device->stopping)) {
            return sdk_failure(device, -ETIMEDOUT, "IQ completion timeout");
        }
        if (slot->overlap.hEvent) {
            WaitForSingleObject(slot->overlap.hEvent, 50);
        } else {
            sdk_sleep_ms(1);
        }
    }
}

int KTOS_CALL ktos_iq_read(ktos_device *device, void *data, uint32_t bytes, uint32_t *actual) {
    if (!device || !data || !actual || !bytes || (bytes % 4) != 0) {
        return -EINVAL;
    }

    *actual = 0;
    sdk_mutex_lock(&device->rx);

    sdk_transport *t     = &device->transport;
    int            error = 0;
    if (device->mode != KTOS_MODE_IQ || sdk_atomic_load(&device->stopping)) {
        error = -EBUSY;
        goto done;
    }

    if (!sdk_atomic_load(&device->streaming)) {
        error = sdk_ft(device, t->api.stream(t->handle, FALSE, FALSE, PIPE_IQ_IN, IQ_CHUNK),
                       "IQ stream");
        if (error) {
            goto done;
        }
        sdk_mutex_lock(&t->abort_lock);
        sdk_atomic_store(&device->streaming, 1);
        sdk_mutex_unlock(&t->abort_lock);

        unsigned depth = (unsigned)sdk_atomic_load(&t->requested_slots);
        t->target_slots = depth >= IQ_SLOTS && depth <= IQ_WIN_MAX_SLOTS ? depth : IQ_SLOTS;
        t->active_slots = IQ_SLOTS;
        for (unsigned i = 0; i < IQ_SLOTS; i++) {
            error = enqueue_iq_slot(device, i);
            if (error) {
                goto done;
            }
            t->slots[i].next = (i + 1) % IQ_SLOTS;
        }
    }

    unsigned empty_transfers = 0;
    while (*actual < bytes && !sdk_atomic_load(&device->stopping)) {
        iq_slot *slot = &t->slots[device->slot];
        if (slot->pending) {
            error = complete_iq(device, slot);
            if (error) {
                goto done;
            }
        }

        /* FT601 can finish a previously stopped stream with a zero-length
         * completion. Drain a bounded number of empty transfers so a stalled
         * endpoint still fails instead of spinning forever. */
        if (slot->bytes == 0 && ++empty_transfers <= t->active_slots * 2) {
            if (sdk_atomic_load(&device->stopping)) {
                break;
            }
            error = submit_iq_slot(device, slot);
            if (error) {
                goto done;
            }
            device->slot = slot->next;
            continue;
        }

        if (slot->bytes == 0 || slot->bytes > IQ_CHUNK || (slot->bytes % 4) != 0) {
            char description[80];
            snprintf(description, sizeof(description), "IQ completion length %lu", slot->bytes);
            error = sdk_failure(device, -EPROTO, description);
            goto done;
        }

        ULONG copy_bytes = slot->bytes - slot->used;
        if (copy_bytes > bytes - *actual) {
            copy_bytes = bytes - *actual;
        }
        memcpy((uint8_t *)data + *actual, slot->data + slot->used, copy_bytes);
        slot->used += copy_bytes;
        *actual += copy_bytes;

        if (slot->used == slot->bytes) {
            if (sdk_atomic_load(&device->stopping)) {
                break;
            }
            error = recycle_iq_slot(device, slot);
            if (error) {
                goto done;
            }
        }
    }

done:
    if (error) {
        sdk_rx_release(device);
    }
    sdk_mutex_unlock(&device->rx);
    return error;
}

int KTOS_CALL ktos_iq_write(ktos_device *device, const void *data, uint32_t bytes,
                            uint32_t *actual) {
    if (!device || !data || !actual || !bytes || (bytes % 4) != 0) {
        return -EINVAL;
    }

    sdk_mutex_lock(&device->tx);
    sdk_transport *t     = &device->transport;
    ULONG          count = 0;
    int            error = (device->mode != KTOS_MODE_IQ)
                               ? -EPERM
                               : sdk_ft(device,
                                        t->api.write(t->handle, PIPE_IQ_OUT, (void *)data, bytes,
                                                     &count, NULL),
                                        "IQ write");
    *actual              = count;
    sdk_mutex_unlock(&device->tx);
    return error;
}
