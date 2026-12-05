/*
 * Copyright (c) 2026 Mfweb
 * SPDX-License-Identifier: MIT
 *
 * Public C ABI for the KTOS KC908 host SDK (kcsdr.dll / libkcsdr.so).
 *
 * Conventions:
 *   - All functions return 0 on success or a negative error code on failure.
 *   - Windows FTDI D3XX errors are encoded as (-1000 - FT_STATUS); Linux USB,
 *     protocol, and device errors follow negative Linux errno values.
 *   - Device handles are exclusive. Callers must stop concurrent requests
 *     before calling ktos_close().
 */

#ifndef KTOS_SDK_H
#define KTOS_SDK_H

#include <stdint.h>

#ifdef _WIN32
#define KTOS_API __declspec(dllexport)
#define KTOS_CALL __cdecl
#else
#define KTOS_API __attribute__((visibility("default")))
#define KTOS_CALL
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* -------------------------------------------------------------------------- */
/* Types and constants                                                        */
/* -------------------------------------------------------------------------- */

typedef struct ktos_device ktos_device;

enum { KTOS_BACKEND_ORIGINAL = 0, KTOS_BACKEND_CUSTOM = 1 };

enum { KTOS_MODE_IQ = 0, KTOS_MODE_MCP = 1 };

typedef struct {
    uint32_t bytes;
    uint32_t width;
    uint32_t height;
    uint32_t format;
    uint8_t sha256[32];
    char device_path[256];
} ktos_image_info;

/* Vector Signal Analysis (VSA) enums and configuration mask. */
enum ktos_vsa_modulation {
    KTOS_VSA_MOD_BPSK = 0,
    KTOS_VSA_MOD_QPSK = 1,
    KTOS_VSA_MOD_OQPSK = 2,
    KTOS_VSA_MOD_PI4_DQPSK = 3,
    KTOS_VSA_MOD_8PSK = 4,
    KTOS_VSA_MOD_16QAM = 5,
    KTOS_VSA_MOD_64QAM = 6,
    KTOS_VSA_MOD_2FSK = 7,
    KTOS_VSA_MOD_4FSK = 8,
    KTOS_VSA_MOD_MSK = 9,
    KTOS_VSA_MOD_GMSK = 10
};

enum ktos_vsa_filter {
    KTOS_VSA_FILTER_RRC = 0,
    KTOS_VSA_FILTER_RC = 1,
    KTOS_VSA_FILTER_GAUSSIAN = 2,
    KTOS_VSA_FILTER_RECT = 3
};

enum ktos_vsa_equalizer { KTOS_VSA_EQ_OFF = 0, KTOS_VSA_EQ_ADAPTIVE = 1 };

enum ktos_vsa_view { KTOS_VSA_VIEW_SPECTRUM = 0, KTOS_VSA_VIEW_EYE = 1, KTOS_VSA_VIEW_EVM = 2 };

enum ktos_vsa_config_mask {
    KTOS_VSA_CFG_FREQUENCY = 1u << 0,
    KTOS_VSA_CFG_MODULATION = 1u << 1,
    KTOS_VSA_CFG_SYMBOL_RATE = 1u << 2,
    KTOS_VSA_CFG_FILTER = 1u << 3,
    KTOS_VSA_CFG_ALPHA = 1u << 4,
    KTOS_VSA_CFG_EQUALIZER = 1u << 5,
    KTOS_VSA_CFG_SYMBOLS = 1u << 6,
    KTOS_VSA_CFG_AVERAGE = 1u << 7,
    KTOS_VSA_CFG_FSK_DEVIATION = 1u << 8,
    KTOS_VSA_CFG_PORT = 1u << 9,
    KTOS_VSA_CFG_ATT = 1u << 10,
    KTOS_VSA_CFG_AMP = 1u << 11,
    KTOS_VSA_CFG_IF_GAIN = 1u << 12,
    KTOS_VSA_CFG_ALL = (1u << 13) - 1u
};

typedef struct {
    uint32_t mask;
    uint32_t modulation;
    uint32_t filter;
    uint32_t equalizer;
    uint32_t symbols;
    uint32_t average;
    uint32_t port;
    uint32_t att_db;
    uint32_t amp_mode;
    uint32_t if_gain_db;
    double frequency_hz;
    double symbol_rate_hz;
    double alpha;
    double fsk_deviation_hz;
} ktos_vsa_config;

/* Sentinel for ktos_gps_sync_clock() to derive timezone from GPS coordinates. */
#define KTOS_GPS_TZ_AUTO INT32_MIN

/* Digital Radio Mondiale (DRM30 / DRM+) enums and configuration mask. */
enum ktos_drm_profile {
    KTOS_DRM_PROFILE_AUTO = 0,
    KTOS_DRM_PROFILE_DRM30_10K = 1,
    KTOS_DRM_PROFILE_DRM30_20K = 2,
    KTOS_DRM_PROFILE_DRMP_100K = 3
};

enum ktos_drm_iq_invert { KTOS_DRM_IQ_AUTO = 0, KTOS_DRM_IQ_NORMAL = 1, KTOS_DRM_IQ_INVERT = 2 };

enum ktos_drm_config_mask {
    KTOS_DRM_CFG_FREQUENCY = 1u << 0,
    KTOS_DRM_CFG_PROFILE = 1u << 1,
    KTOS_DRM_CFG_SERVICE = 1u << 2,
    KTOS_DRM_CFG_STEREO = 1u << 3,
    KTOS_DRM_CFG_IQ_INVERT = 1u << 4,
    KTOS_DRM_CFG_ALL = (1u << 5) - 1u
};

typedef struct {
    uint32_t mask;
    uint32_t profile;
    uint32_t service_index;
    uint32_t stereo;
    uint32_t iq_invert;
    double frequency_hz;
} ktos_drm_config;

/* -------------------------------------------------------------------------- */
/* Lifecycle and diagnostics                                                  */
/* -------------------------------------------------------------------------- */

/* Returns the packed SDK version: (major << 16) | (minor << 8) | patch. */
KTOS_API uint32_t KTOS_CALL ktos_sdk_version(void);

/* Opens FT601 device at `index`, negotiates protocol capabilities, and starts
 * the keepalive thread when connected to the KTOS custom backend. */
KTOS_API int KTOS_CALL ktos_open(uint32_t index, ktos_device **out);

/* Stops active streaming or remote output and releases the device handle. */
KTOS_API void KTOS_CALL ktos_close(ktos_device *device);

/* Writes a NUL-terminated UTF-8 JSON object describing model, serial, backend,
 * active mode, and SDK version. Returns -ENOSPC if `capacity` is too small. */
KTOS_API int KTOS_CALL ktos_identity(ktos_device *device, char *json, uint32_t capacity);

/* Reads the last error code and human-readable message for `device`.
 * Pass NULL for `device` to retrieve the calling thread's last ktos_open() error. */
KTOS_API int KTOS_CALL ktos_error(ktos_device *device, char *text, uint32_t capacity);

/* -------------------------------------------------------------------------- */
/* Control RPC (KTOS MCP mode)                                                */
/* -------------------------------------------------------------------------- */

/* Sends an instrument RPC command (omitting the device's "agent " prefix) and
 * receives a NUL-terminated UTF-8 JSON response.
 *
 * `*needed` receives the required buffer size including the trailing NUL.
 * Returning -ENOSPC never retries a potentially mutating command. */
KTOS_API int KTOS_CALL ktos_rpc(ktos_device *device, const char *command, char *json,
                                uint32_t capacity, uint32_t *needed);

/* -------------------------------------------------------------------------- */
/* Vector Signal Analysis (VSA) control and telemetry (KTOS MCP mode)         */
/* -------------------------------------------------------------------------- */

/* Switches the instrument into VSA mode (mode 6). */
KTOS_API int KTOS_CALL ktos_vsa_enter(ktos_device *device);

/* Applies every VSA setting enabled in `config->mask`. Stops on first error. */
KTOS_API int KTOS_CALL ktos_vsa_configure(ktos_device *device, const ktos_vsa_config *config);

/* Selects a built-in VSA modulation preset (0..6). */
KTOS_API int KTOS_CALL ktos_vsa_preset(ktos_device *device, uint32_t preset);

/* Starts continuous VSA acquisition, stops VSA, or triggers one single shot. */
KTOS_API int KTOS_CALL ktos_vsa_start(ktos_device *device);
KTOS_API int KTOS_CALL ktos_vsa_stop(ktos_device *device);
KTOS_API int KTOS_CALL ktos_vsa_single(ktos_device *device);

/* Clears constellation persistence or selects secondary plot view (0..2). */
KTOS_API int KTOS_CALL ktos_vsa_clear_persist(ktos_device *device);
KTOS_API int KTOS_CALL ktos_vsa_view(ktos_device *device, uint32_t view);

/* Reads live VSA configuration, lock flags, and vector demodulation metrics as
 * a NUL-terminated UTF-8 JSON object. */
KTOS_API int KTOS_CALL ktos_vsa_status(ktos_device *device, char *json, uint32_t capacity,
                                       uint32_t *needed);

/* Reads the latest VSA measurement frame as UTF-8 JSON.
 * `section` may be NULL/"all", "summary", "constellation", "spectrum", "evm", or "eye". */
KTOS_API int KTOS_CALL ktos_vsa_frame(ktos_device *device, const char *section, char *json,
                                      uint32_t capacity, uint32_t *needed);

/* -------------------------------------------------------------------------- */
/* Software GPS L1 control and telemetry (KTOS MCP mode)                      */
/* -------------------------------------------------------------------------- */

/* Enters software GPS L1 mode (1575.42 MHz). Set `open_page` non-zero to display
 * the full-screen GPS status view on the instrument. */
KTOS_API int KTOS_CALL ktos_gps_start(ktos_device *device, uint32_t open_page);

/* Leaves software GPS L1 mode and restores normal receiver demodulation. */
KTOS_API int KTOS_CALL ktos_gps_stop(ktos_device *device);

/* Reads live GPS fix, UTC time, tracked satellites, and track summary as UTF-8 JSON. */
KTOS_API int KTOS_CALL ktos_gps_status(ktos_device *device, char *json, uint32_t capacity,
                                       uint32_t *needed);

/* Reads paginated GPS track points (`limit` in 1..200; 0 uses default 64). */
KTOS_API int KTOS_CALL ktos_gps_track(ktos_device *device, uint32_t offset, uint32_t limit,
                                      char *json, uint32_t capacity, uint32_t *needed);

/* Applies current GPS fix to device location or syncs RTC + timezone
 * (`timezone_quarters` in -48..56, or KTOS_GPS_TZ_AUTO). */
KTOS_API int KTOS_CALL ktos_gps_sync_location(ktos_device *device);
KTOS_API int KTOS_CALL ktos_gps_sync_clock(ktos_device *device, int32_t timezone_quarters);

/* Exports the recorded GPS track as GPX under /mnt/sdcard/tracks/ or clears it. */
KTOS_API int KTOS_CALL ktos_gps_track_save(ktos_device *device);
KTOS_API int KTOS_CALL ktos_gps_track_reset(ktos_device *device);

/* -------------------------------------------------------------------------- */
/* Digital Radio Mondiale (DRM30 / DRM+) control and telemetry (KTOS MCP mode)*/
/* -------------------------------------------------------------------------- */

/* Enters DRM30 / DRM+ reception mode. Set `open_page` non-zero to display
 * the full-screen DRM details view on the instrument. */
KTOS_API int KTOS_CALL ktos_drm_start(ktos_device *device, uint32_t open_page);

/* Leaves DRM reception mode and restores normal receiver demodulation. */
KTOS_API int KTOS_CALL ktos_drm_stop(ktos_device *device);

/* Applies every DRM setting enabled in `config->mask`. Stops on first error. */
KTOS_API int KTOS_CALL ktos_drm_configure(ktos_device *device, const ktos_drm_config *config);

/* Selects active DRM service (0..3), profile (0..3), stereo (0..1), or IQ invert (0..2). */
KTOS_API int KTOS_CALL ktos_drm_select_service(ktos_device *device, uint32_t service_index);
KTOS_API int KTOS_CALL ktos_drm_set_profile(ktos_device *device, uint32_t profile);
KTOS_API int KTOS_CALL ktos_drm_set_stereo(ktos_device *device, uint32_t enabled);
KTOS_API int KTOS_CALL ktos_drm_set_iq_invert(ktos_device *device, uint32_t mode);

/* Resets the DRM demodulator pipeline and re-acquires signal lock. */
KTOS_API int KTOS_CALL ktos_drm_reset(ktos_device *device);

/* Reads live DRM lock/PHY metrics, audio stats, services list, and text message
 * as a NUL-terminated UTF-8 JSON object. */
KTOS_API int KTOS_CALL ktos_drm_status(ktos_device *device, char *json, uint32_t capacity,
                                       uint32_t *needed);

/* -------------------------------------------------------------------------- */
/* Binary SD image transfer (KTOS System >= 1.0.9)                            */
/* -------------------------------------------------------------------------- */

/* Low-level binary transfer packet interface (see image_protocol.h).
 *
 * `capacity` must include one reserved trailing byte; `*actual` excludes it.
 * The binary response carries the device errno at byte offset 4. No implicit
 * retries are performed.
 *
 * Packet summary:
 *   UPLOAD : format byte + SHA-256[32], count = total file size
 *   WRITE  : <= 4000 payload bytes per chunk
 *   COMMIT : validates, decode-checks, and publishes a new SD tmp image
 *   OPEN   : NUL-terminated SD path, or "@sstv" for the current decoded snapshot
 *   READ   : <= 61440 payload bytes per chunk
 *   CLOSE  : releases the transfer session (and aborts partial uploads)
 *   REMOVE : deletes only files created inside the KTOS temporary image cache */
KTOS_API int KTOS_CALL ktos_image_request(ktos_device *device, const void *request, uint32_t bytes,
                                          void *response, uint32_t capacity, uint32_t *actual);

/* High-level convenience wrappers that stream bounded chunks from/to caller
 * memory, verify the full-file SHA-256 digest, and always close the session.
 *
 * - Upload never starts RF transmission.
 * - Download accepts "@sstv"; if `capacity` is too small, returns -ENOSPC and
 *   still populates `info` with the required byte count. Allocate up to 16 MiB
 *   for single-call downloads.
 * - Do not close `device` while these calls are executing. For progress
 *   reporting or cancellation, use ktos_image_request() directly. */
KTOS_API int KTOS_CALL ktos_image_upload(ktos_device *device, const void *data, uint32_t bytes,
                                         ktos_image_info *info);

KTOS_API int KTOS_CALL ktos_image_download(ktos_device *device, const char *device_path, void *data,
                                           uint32_t capacity, ktos_image_info *info);

/* -------------------------------------------------------------------------- */
/* IQ streaming (original USB3 or KTOS IQ mode)                               */
/* -------------------------------------------------------------------------- */

KTOS_API int KTOS_CALL ktos_iq_command(ktos_device *device, uint32_t opcode, const void *data,
                                       uint32_t bytes);

/* Raw samples are interleaved little-endian signed int16 I, Q (4 bytes/pair).
 * `bytes` must be nonzero and a multiple of 4. `*actual` is a byte count, not
 * a sample count. A failed TX call may have sent a prefix; do not replay it.
 * Send the appropriate RX/TX START command before transferring samples. */
KTOS_API int KTOS_CALL ktos_iq_read(ktos_device *device, void *data, uint32_t bytes,
                                    uint32_t *actual);

KTOS_API int KTOS_CALL ktos_iq_write(ktos_device *device, const void *data, uint32_t bytes,
                                     uint32_t *actual);

/* Stops both RX and TX, aborting queued RX I/O. Wait for all concurrent SDK
 * requests to return before closing the device. */
KTOS_API int KTOS_CALL ktos_iq_stop(ktos_device *device);

/* -------------------------------------------------------------------------- */
/* Real-time protocol analyzer PCAP / PCAPNG streaming (Wireshark / extcap)   */
/* -------------------------------------------------------------------------- */

enum ktos_pcap_protocol {
    KTOS_PCAP_PROTO_AUTO = 0,
    KTOS_PCAP_PROTO_WIFI = 1,
    KTOS_PCAP_PROTO_LORA = 2,
    KTOS_PCAP_PROTO_BT = 3,
    KTOS_PCAP_PROTO_ZIGBEE = 4
};

enum ktos_pcap_format { KTOS_PCAP_FMT_NONE = 0, KTOS_PCAP_FMT_PCAP = 1, KTOS_PCAP_FMT_PCAPNG = 2 };

enum ktos_pcap_state {
    KTOS_PCAP_STATE_IDLE = 0,
    KTOS_PCAP_STATE_STARTING = 1,
    KTOS_PCAP_STATE_STREAMING = 2,
    KTOS_PCAP_STATE_STOPPING = 3,
    KTOS_PCAP_STATE_ERROR = 4
};

enum ktos_pcap_start_flags {
    KTOS_PCAP_START_INCLUDE_HEADER = 1u << 0,
    KTOS_PCAP_START_AUTO_LAUNCH = 1u << 1,
    KTOS_PCAP_START_LOCK_CHANNEL = 1u << 2
};

enum ktos_pcap_stop_flags {
    KTOS_PCAP_STOP_ANALYZER_IF_AUTO = 1u << 0,
    KTOS_PCAP_STOP_ANALYZER_FORCE = 1u << 1
};

enum ktos_pcap_pull_flags {
    KTOS_PCAP_PULL_STREAMING = 1u << 0,
    KTOS_PCAP_PULL_MORE_DATA = 1u << 1,
    KTOS_PCAP_PULL_HEADER_INCLUDED = 1u << 2,
    KTOS_PCAP_PULL_SESSION_ENDED = 1u << 3
};

typedef struct {
    uint32_t protocol;    /* enum ktos_pcap_protocol (0 = attach active analyzer) */
    uint32_t flags;       /* bitmask of ktos_pcap_start_flags */
    uint32_t channel;     /* protocol-specific channel or LoRa bank index (0 = default) */
    uint32_t band_region; /* Wi-Fi band / LoRa region / BT or Zigbee scan mode */
} ktos_pcap_start_config;

typedef struct {
    uint32_t protocol;
    uint32_t format;
    uint32_t state;
    uint32_t linktype;
    uint32_t session_id;
    uint32_t available_mask;
    uint32_t current_channel;
    uint32_t flags;
    uint64_t frames_pushed;
    uint64_t frames_dropped;
    uint32_t queued_bytes;
    int32_t last_error;
} ktos_pcap_status_info;

typedef struct {
    uint32_t protocol;
    uint32_t format;
    uint32_t state;
    uint32_t session_id;
    uint32_t flags;
    uint32_t frames_dropped;
    uint32_t queued_bytes_after;
} ktos_pcap_pull_info;

/* Queries active protocol analyzer status and USB3 PCAP streaming counters. */
KTOS_API int KTOS_CALL ktos_pcap_status(ktos_device *device, ktos_pcap_status_info *out);

/* Starts live PCAP/PCAPNG streaming over USB3 for the active or requested analyzer. */
KTOS_API int KTOS_CALL ktos_pcap_start(ktos_device *device, const ktos_pcap_start_config *config,
                                       ktos_pcap_status_info *out);

/* Stops live PCAP/PCAPNG streaming (and optionally stops the device protocol analyzer). */
KTOS_API int KTOS_CALL ktos_pcap_stop(ktos_device *device, uint32_t session_id, uint32_t stop_flags,
                                      ktos_pcap_status_info *out);

/* Retunes channel/band/lock mode of the active protocol analyzer while capturing. */
KTOS_API int KTOS_CALL ktos_pcap_set_channel(ktos_device *device, uint32_t channel,
                                             uint32_t band_region, uint32_t lock_channel,
                                             ktos_pcap_status_info *out);

/* Pulls the next framed chunk of raw PCAP or PCAPNG bytes (up to 4020 bytes per call).
 * `*actual` receives the number of bytes written to `buffer` (0 when no packets are queued). */
KTOS_API int KTOS_CALL ktos_pcap_pull(ktos_device *device, uint32_t session_id, void *buffer,
                                      uint32_t capacity, uint32_t *actual,
                                      ktos_pcap_pull_info *info);

/* -------------------------------------------------------------------------- */
/* Built-in receiver demodulator PCM & telemetry streaming (KTOS_DEMOD)       */
/* -------------------------------------------------------------------------- */

#define KTOS_DEMOD_FIELD_DBM_INVALID (-32768)
#define KTOS_DEMOD_LEVEL_DBFS_FLOOR (-1200)

enum ktos_demod_mode {
    KTOS_DEMOD_MODE_NONE = 0,
    KTOS_DEMOD_MODE_FM = 1,
    KTOS_DEMOD_MODE_AM = 2,
    KTOS_DEMOD_MODE_USB = 3,
    KTOS_DEMOD_MODE_LSB = 4,
    KTOS_DEMOD_MODE_CW = 5,
    KTOS_DEMOD_MODE_IQ = 6,
    KTOS_DEMOD_MODE_DPMR = 7,
    KTOS_DEMOD_MODE_DMR = 8,
    KTOS_DEMOD_MODE_PDT = 9,
    KTOS_DEMOD_MODE_NXDN48 = 10,
    KTOS_DEMOD_MODE_NXDN96 = 11,
    KTOS_DEMOD_MODE_P25 = 12,
    KTOS_DEMOD_MODE_YSF = 13,
    KTOS_DEMOD_MODE_DSTAR = 14,
    KTOS_DEMOD_MODE_TETRA = 15,
    KTOS_DEMOD_MODE_DTMB = 18,
    KTOS_DEMOD_MODE_DRM = 19,
    KTOS_DEMOD_MODE_WEFAX = 20,
    KTOS_DEMOD_MODE_FIELD_TONE = 255
};

enum ktos_demod_format {
    KTOS_DEMOD_FMT_NONE = 0,
    KTOS_DEMOD_FMT_PCM16 = 1 /* Signed 16-bit LE PCM (mono or interleaved L, R) */
};

enum ktos_demod_state {
    KTOS_DEMOD_STATE_IDLE = 0,
    KTOS_DEMOD_STATE_WAITING_RX = 1,
    KTOS_DEMOD_STATE_STREAMING = 2,
    KTOS_DEMOD_STATE_ERROR = 3
};

enum ktos_demod_start_flags {
    KTOS_DEMOD_START_GATE_SQUELCH = 1u << 0 /* Zero audio while receiver squelch is closed */
};

enum ktos_demod_status_flags {
    KTOS_DEMOD_STAT_STREAMING = 1u << 0,
    KTOS_DEMOD_STAT_RX_RUNNING = 1u << 1,
    KTOS_DEMOD_STAT_SQUELCH_OPEN = 1u << 2,
    KTOS_DEMOD_STAT_STEREO_ACTIVE = 1u << 3,
    KTOS_DEMOD_STAT_STEREO_LOCKED = 1u << 4,
    KTOS_DEMOD_STAT_MUTED = 1u << 5,
    KTOS_DEMOD_STAT_OVERFLOW_SEEN = 1u << 6,
    KTOS_DEMOD_STAT_GATE_SQUELCH = 1u << 7
};

enum ktos_demod_pull_flags {
    KTOS_DEMOD_PULL_STREAMING = 1u << 0,
    KTOS_DEMOD_PULL_MORE_DATA = 1u << 1,
    KTOS_DEMOD_PULL_SESSION_ENDED = 1u << 2,
    KTOS_DEMOD_PULL_SQUELCH_OPEN = 1u << 3,
    KTOS_DEMOD_PULL_STEREO_ACTIVE = 1u << 4,
    KTOS_DEMOD_PULL_STEREO_LOCKED = 1u << 5,
    KTOS_DEMOD_PULL_DISCONTINUITY = 1u << 6,
    KTOS_DEMOD_PULL_MUTED = 1u << 7
};

typedef struct {
    uint32_t format;         /* enum ktos_demod_format (0 or 1 = PCM16LE) */
    uint32_t channels;       /* 0=auto, 1=mono, 2=stereo */
    uint32_t sample_rate_hz; /* 0 or 32000, 16000, 8000 */
    uint32_t flags;          /* bitmask of ktos_demod_start_flags */
} ktos_demod_start_config;

typedef struct {
    uint32_t demod_mode;      /* enum ktos_demod_mode */
    uint32_t format;          /* enum ktos_demod_format */
    uint32_t state;           /* enum ktos_demod_state */
    uint32_t channels;        /* Active stream channels (1=mono, 2=stereo) */
    uint32_t native_channels; /* Native demodulator channels (1 or 2) */
    uint32_t session_id;
    uint32_t sample_rate_hz;   /* Output PCM sample rate (8000, 16000, or 32000) */
    uint32_t bandwidth_hz;     /* Active receiver bandwidth in Hz */
    uint32_t flags;            /* bitmask of ktos_demod_status_flags */
    uint32_t stereo_blend_pct; /* FM stereo blend percentage (0..100) */
    int32_t field_dbm_x10;     /* Calibrated field in 0.1 dBm (KTOS_DEMOD_FIELD_DBM_INVALID) */
    int32_t rms_dbfs_x10;      /* Live audio RMS level in 0.1 dBFS */
    int32_t peak_dbfs_x10;     /* Live audio peak level in 0.1 dBFS */
    int32_t last_error;        /* 0 or negative errno */
    uint64_t tuned_freq_hz;    /* Tuned RF frequency in Hz */
    uint64_t frames_pushed;
    uint64_t frames_dropped;
    uint32_t queued_bytes;
    uint32_t reserved;
} ktos_demod_status_info;

typedef struct {
    uint32_t demod_mode;
    uint32_t format;
    uint32_t state;
    uint32_t channels;
    uint32_t session_id;
    uint32_t flags;
    uint32_t sample_rate_hz;
    uint32_t bandwidth_hz;
    uint32_t stereo_blend_pct;
    int32_t field_dbm_x10;
    uint64_t tuned_freq_hz;
    uint32_t frames_dropped;
    uint32_t queued_bytes_after;
} ktos_demod_pull_info;

/* Queries active receiver demodulator telemetry and USB3 audio stream counters. */
KTOS_API int KTOS_CALL ktos_demod_status(ktos_device *device, ktos_demod_status_info *out);

/* Starts streaming built-in receiver demodulator PCM over USB3 (non-intrusive tap).
 * Pass NULL for `config` to use defaults (PCM16LE, auto channels, 32000 Hz). */
KTOS_API int KTOS_CALL ktos_demod_start(ktos_device *device, const ktos_demod_start_config *config,
                                        ktos_demod_status_info *out);

/* Stops built-in demodulator PCM streaming (`session_id` = 0 stops any active session). */
KTOS_API int KTOS_CALL ktos_demod_stop(ktos_device *device, uint32_t session_id,
                                       ktos_demod_status_info *out);

/* Pulls the next frame-aligned chunk of signed 16-bit LE PCM bytes (up to 4000 bytes/call).
 * `*actual` receives the number of PCM bytes written to `buffer` (0 when idle/empty). */
KTOS_API int KTOS_CALL ktos_demod_pull(ktos_device *device, uint32_t session_id, void *buffer,
                                       uint32_t capacity, uint32_t *actual,
                                       ktos_demod_pull_info *info);

/* -------------------------------------------------------------------------- */
/* Legacy Windows vendor 1.3.4 compatibility                                  */
/* -------------------------------------------------------------------------- */

/* Returns the static 26-entry function pointer table matching the original
 * Windows kcsdr.dll 1.3.4 ABI. */
KTOS_API void *KTOS_CALL kcsdr_init(void);

#ifdef __cplusplus
}
#endif

#endif /* KTOS_SDK_H */
