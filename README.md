# KTOS Host SDK (`kcsdr.dll` / `libkcsdr.so`)

Cross-platform C shared library (Windows and Linux) for communicating with the KC908 over USB 3.0 (FTDI FT601). It supports both the original KC908 USB 3.0 IQ protocol and KTOS custom firmware protocols (sequenced/CRC IQ streaming, UTF-8 JSON control RPC, binary SD image/app transfers, real-time PCAP/PCAPNG capture streaming, and built-in demodulator audio streaming), while preserving binary compatibility with the original Windows `kcsdr.dll` 1.3.4 function table.

[简体中文](README.zh-CN.md)

## Branch Strategy

- **`main`**: Mainline branch compatible with **released** KTOS firmware. Use this branch (or a tagged release) for production builds.
- **`dev`**: Development branch tracking **unreleased** KTOS firmware. APIs and wire protocols on `dev` may change before release.

## Features

- **Automatic protocol negotiation & keepalive**: Automatically detects original KC908 firmware versus KTOS custom firmware (IQ mode or MCP mode) in `ktos_open()`, and maintains a keepalive heartbeat on KTOS connections so the device safely stops remote output if the host disconnects.
- **High-throughput IQ streaming**: Asynchronous USB 3.0 IQ streaming (`ktos_iq_command`, `ktos_iq_read`, `ktos_iq_write`, `ktos_iq_stop`) for interleaved little-endian signed 16-bit I/Q samples (4 bytes per complex sample, 2–40 MS/s).
- **Control RPC & instrument helpers**: Fragmented, CRC-32-checked UTF-8 JSON RPC (`ktos_rpc`) plus typed C wrappers for Vector Signal Analysis (`ktos_vsa_*`), software GPS L1 (`ktos_gps_*`), and DRM30/DRM+ digital broadcast (`ktos_drm_*`).
- **Binary SD image & KCApp transfer**: SHA-256-verified image upload/download helpers (`ktos_image_upload`, `ktos_image_download`) and low-level binary packet access (`ktos_image_request`).
- **Real-time PCAP/PCAPNG streaming**: `KTOS_PCAP` APIs (`ktos_pcap_status`, `ktos_pcap_start`, `ktos_pcap_stop`, `ktos_pcap_set_channel`, `ktos_pcap_pull`) for live Wi-Fi, LoRa, Bluetooth, and Zigbee protocol analyzer capture over USB 3.0 (e.g. Wireshark / `extcap`).
- **Built-in demodulator output streaming**: Non-intrusive `KTOS_DEMOD` APIs (`ktos_demod_status`, `ktos_demod_start`, `ktos_demod_stop`, `ktos_demod_pull`) for streaming PCM16LE audio (8, 16, or 32 kHz mono/stereo) and live receiver telemetry (mode, frequency, field strength, squelch, FM stereo lock/blend, RMS/peak dBFS) from built-in FM, AM, SSB, CW, digital voice, DRM, WEFAX, and DTMB demodulators.
- **Legacy ABI compatibility**: Exports `kcsdr_init()` with the 26-slot Windows `kcsdr.dll` 1.3.4 function table for existing 32-bit and 64-bit desktop SDR software (excluding network transport and vendor-private factory calibration entry points).
- **GNU Radio 3.10 integration**: Python `complex64` IQ Source/Sink blocks (`kc908`) and GNU Radio Companion (GRC) definitions built on top of the public C ABI for Windows and Linux.

## Runtime Requirements

### Windows
- Windows (`x64` or `x86`)
- FTDI D3XX driver installed
- Official **`FTD3XX.dll` 1.3.0.4 or later** matching the host process architecture, placed next to `kcsdr.dll` (not bundled in this repository)

### Linux
- Linux (`x86_64`, `aarch64`, `armv7l`/`armhf`, `i686`) with **`libusb-1.0`** (`libusb-1.0-0`) installed — loaded dynamically at runtime; **no proprietary FTDI `libftd3xx` driver is required**
- Install `resources/99-kc908-ft601.rules` into `/etc/udev/rules.d/` and reload udev so non-root users can access the FT601 USB 3.0 device (`0403:601f`):
  ```sh
  sudo cp resources/99-kc908-ft601.rules /etc/udev/rules.d/
  sudo udevadm control --reload-rules
  sudo udevadm trigger
  ```

> **Warning:** When unit tests are enabled (`BUILD_TESTING=ON`), CMake builds offline FT601 simulator libraries (`tests/FTD3XX.dll` on Windows and `tests/libusb-1.0.so.0` on Linux) inside the build directory. Never copy or deploy those test libraries with `kcsdr.dll` or `libkcsdr.so`.

## Building and Testing

### Windows

Requires CMake (>= 3.16) and a MinGW-w64 GCC toolchain (supporting `-m64` / `-m32` and `windres`). GNU Radio support is enabled by default (`-DKTOS_ENABLE_GNURADIO=ON`) and requires GNU Radio 3.10 with NumPy in the selected Python environment; pass `-DKTOS_ENABLE_GNURADIO=OFF` for a C SDK-only build.

```powershell
# Configure and build 64-bit kcsdr.dll with offline unit tests (C SDK only)
cmake -S . -B build-x64 -G "MinGW Makefiles" `
    -DCMAKE_BUILD_TYPE=Release `
    -DCMAKE_C_FLAGS="-m64" `
    -DKTOS_ENABLE_GNURADIO=OFF `
    -DBUILD_TESTING=ON
cmake --build build-x64 -j 4

# Run offline unit tests
ctest --test-dir build-x64 --output-on-failure
```

To build a 32-bit DLL for legacy x86 applications, replace `-m64` with `-m32` and use a separate build directory such as `build-x86`.

### Linux

Requires CMake (>= 3.16), GCC or Clang, `pkg-config`, and `libusb-1.0` development headers (`sudo apt install libusb-1.0-0-dev`). For GNU Radio 3.10 support (enabled by default), also install GNU Radio and NumPy (e.g. `sudo apt install gnuradio`), or pass `-DKTOS_ENABLE_GNURADIO=OFF` to build only the C SDK.

```sh
# Configure and build libkcsdr.so with offline unit tests
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build -j "$(nproc)"

# Run offline unit tests
ctest --test-dir build --output-on-failure
```

## GNU Radio 3.10

GNU Radio support is controlled by `-DKTOS_ENABLE_GNURADIO=ON|OFF` (default `ON`). Select the Python interpreter used by your GNU Radio installation via `-DPython3_EXECUTABLE=...`. This builds, tests, and installs the `kc908` Python package, GRC Source/Sink blocks, and a receive example.

See [gnuradio/README.md](gnuradio/README.md) for installation, parameters, and flowgraph examples.

## Quick Start (C)

```c
#include "ktos_sdk.h"
#include <stdio.h>

int main(void) {
    ktos_device *dev = NULL;
    char buf[4096];
    uint32_t needed = 0;

    if (ktos_open(0, &dev) != 0) {
        ktos_error(NULL, buf, sizeof(buf));
        fprintf(stderr, "open failed: %s\n", buf);
        return 1;
    }

    if (ktos_identity(dev, buf, sizeof(buf)) == 0) {
        printf("device: %s\n", buf);
    }

    /* Available when the device is in KTOS Remote -> MCP mode. */
    if (ktos_rpc(dev, "capabilities", buf, sizeof(buf), &needed) == 0) {
        printf("capabilities: %s\n", buf);
    }

    ktos_close(dev);
    return 0;
}
```

## Error Handling

- Functions return `0` on success and a negative integer on failure.
- Windows FTDI D3XX transport errors are encoded as `-1000 - FT_STATUS`.
- Linux USB transport, protocol, and device errors use negative Linux `errno` values (for example, `-EACCES` when udev permissions are missing).
- Call `ktos_error(dev, buf, sizeof(buf))` to retrieve the last diagnostic message for an open device handle, or `ktos_error(NULL, buf, sizeof(buf))` to read the calling thread's last `ktos_open()` error.

## Repository Layout

```text
.
├── CMakeLists.txt       # CMake build & CTest configuration
├── LICENSE              # MIT License
├── include/             # Public C headers (ktos_sdk.h and binary protocol headers)
├── src/                 # Core SDK, protocol framing, Windows D3XX & Linux libusb transports
├── gnuradio/            # GNU Radio 3.10 Python package (kc908), GRC blocks, and examples
├── resources/           # Linux FT601 udev rule and Windows version resource template
└── tests/               # Offline unit tests and test-only FT601 simulators
```

## License

This project is licensed under the [MIT License](LICENSE).
