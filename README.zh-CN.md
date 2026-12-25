# KTOS 主机 SDK（`kcsdr.dll` / `libkcsdr.so`）

用于通过 USB 3.0（FTDI FT601）与 KC908 通信的跨平台 C 动态库（支持 Windows 与 Linux）。支持原版 KC908 USB 3.0 IQ 协议以及 KTOS 自制固件协议（带序号/CRC 校验的 IQ 流、UTF-8 JSON 控制 RPC、二进制 SD 图片/应用传输、实时 PCAP/PCAPNG 协议抓包流及内置解调器音频流），同时保留与原版 Windows `kcsdr.dll` 1.3.4 函数表兼容的二进制 ABI。

[English](README.md)

## 分支说明

- **`main`**：兼容**已发布** KTOS 固件的主线分支。日常使用与生产构建请使用此分支或对应 Release 标签。
- **`dev`**：面向**未发布** KTOS 固件的开发分支。该分支上的接口与协议可能在正式发布前发生变动。

## 主要特性

- **自动协议协商与保活**：在 `ktos_open()` 时自动识别原版 KC908 固件与 KTOS 自制固件（IQ 模式或 MCP 模式），连接 KTOS 时自动维护保活心跳，主机异常断开后设备可安全停止远程输出。
- **高速异步 IQ 流**：通过 `ktos_iq_command`、`ktos_iq_read`、`ktos_iq_write`、`ktos_iq_stop` 进行 USB 3.0 异步 IQ 收发，采用交错小端有符号 16 位 I/Q 采样格式（每复采样 4 字节，2–40 MS/s）。
- **控制 RPC 与仪器封装接口**：提供带 CRC-32 校验的分片 UTF-8 JSON 控制接口（`ktos_rpc`），以及矢量信号分析（`ktos_vsa_*`）、软件 GPS L1（`ktos_gps_*`）和 DRM30/DRM+ 数字广播（`ktos_drm_*`）类型化 C 封装。
- **二进制 SD 图片与 KCApp 传输**：提供整文件 SHA-256 校验的图片上传/下载接口（`ktos_image_upload`、`ktos_image_download`）以及底层二进制包传输接口（`ktos_image_request`）。
- **实时 PCAP/PCAPNG 协议抓包流**：提供 `KTOS_PCAP` 接口（`ktos_pcap_status`、`ktos_pcap_start`、`ktos_pcap_stop`、`ktos_pcap_set_channel`、`ktos_pcap_pull`），支持通过 USB 3.0 实时拉取 Wi-Fi、LoRa、Bluetooth 和 Zigbee 协议分析器抓包流（适用于 Wireshark / `extcap` 等）。
- **内置解调器音频与遥测流**：提供无侵入 `KTOS_DEMOD` 接口（`ktos_demod_status`、`ktos_demod_start`、`ktos_demod_stop`、`ktos_demod_pull`），支持实时获取 FM、AM、SSB、CW、数字语音、DRM、WEFAX 与 DTMB 内置解调器的 PCM16LE 音频（8 / 16 / 32 kHz 单声道或立体声）及模式、频率、场强、静噪、FM 立体声锁定与音频电平等遥测信息。
- **原有上位机 ABI 兼容**：导出 `kcsdr_init()` 26 项 Windows `kcsdr.dll` 1.3.4 函数表，可供现有 32/64 位桌面 SDR 软件直接兼容使用（不含网络传输与私有工厂校准接口）。
- **GNU Radio 3.10 集成**：基于公开 C ABI 提供 Python `complex64` IQ 收发模块（`kc908`）与 GNU Radio Companion（GRC）图形块定义，同时支持 Windows 与 Linux。

## 运行环境与依赖

### Windows
- Windows（`x64` 或 `x86`）
- 已安装 FTDI D3XX 驱动
- 与目标进程架构一致的官方 **`FTD3XX.dll` 1.3.0.4 或更新版本**，放置于 `kcsdr.dll` 同目录（本仓库不包含该厂商二进制文件）

### Linux
- Linux（`x86_64`、`aarch64`、`armv7l`/`armhf`、`i686`），系统安装 **`libusb-1.0`**（`libusb-1.0-0`）——运行时动态加载，**无需**安装闭源 FTDI `libftd3xx` 驱动
- 将 `resources/99-kc908-ft601.rules` 安装到 `/etc/udev/rules.d/` 并重载 udev，使普通用户可访问 FT601 USB 3.0 设备（`0403:601f`）：
  ```sh
  sudo cp resources/99-kc908-ft601.rules /etc/udev/rules.d/
  sudo udevadm control --reload-rules
  sudo udevadm trigger
  ```

> **警告**：开启单元测试（`BUILD_TESTING=ON`）时，CMake 会在构建目录下生成仅用于离线测试的 FT601 模拟器库（Windows 为 `tests/FTD3XX.dll`，Linux 为 `tests/libusb-1.0.so.0`）。切勿将这些测试库复制到 `kcsdr.dll` 或 `libkcsdr.so` 的实际部署目录。

## 编译与测试

### Windows

需要 CMake（>= 3.16）及 MinGW-w64 GCC 工具链（支持 `-m64` / `-m32` 与 `windres`）。GNU Radio 支持默认开启（`-DKTOS_ENABLE_GNURADIO=ON`），需要所选 Python 环境中已安装 GNU Radio 3.10 与 NumPy；仅构建 C SDK 时请传入 `-DKTOS_ENABLE_GNURADIO=OFF`。

```powershell
# 配置并编译 64 位 kcsdr.dll 及离线单元测试（仅 C SDK）
cmake -S . -B build-x64 -G "MinGW Makefiles" `
    -DCMAKE_BUILD_TYPE=Release `
    -DCMAKE_C_FLAGS="-m64" `
    -DKTOS_ENABLE_GNURADIO=OFF `
    -DBUILD_TESTING=ON
cmake --build build-x64 -j 4

# 运行离线单元测试
ctest --test-dir build-x64 --output-on-failure
```

如需编译 32 位 DLL 供旧版 x86 上位机使用，将 `-m64` 替换为 `-m32` 并使用独立构建目录（如 `build-x86`）即可。

### Linux

需要 CMake（>= 3.16）、GCC 或 Clang、`pkg-config` 及 `libusb-1.0` 开发包（`sudo apt install libusb-1.0-0-dev`）。启用默认的 GNU Radio 3.10 支持还需安装 GNU Radio 与 NumPy（如 `sudo apt install gnuradio`）；仅构建 C SDK 时传入 `-DKTOS_ENABLE_GNURADIO=OFF`。

```sh
# 配置并编译 libkcsdr.so 及离线单元测试
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build -j "$(nproc)"

# 运行离线单元测试
ctest --test-dir build --output-on-failure
```

## GNU Radio 3.10

GNU Radio 支持由 `-DKTOS_ENABLE_GNURADIO=ON|OFF` 控制（默认 `ON`），可通过 `-DPython3_EXECUTABLE=...` 指定 GNU Radio 使用的 Python 解释器。构建并安装后可使用 `kc908` Python 包、GRC 收发块及接收示例。

安装步骤、参数说明及流图示例详见 [gnuradio/README.md](gnuradio/README.md#中文说明)。

## 快速开始（C）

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

    /* 设备处于 KTOS 自制系统 -> 远程 -> MCP 模式时可用。 */
    if (ktos_rpc(dev, "capabilities", buf, sizeof(buf), &needed) == 0) {
        printf("capabilities: %s\n", buf);
    }

    ktos_close(dev);
    return 0;
}
```

## 错误码说明

- 返回 `0` 表示成功，负整数表示失败。
- Windows FTDI D3XX 传输错误编码为 `-1000 - FT_STATUS`。
- Linux USB 传输、协议与设备错误沿用 Linux 负 `errno` 编码（例如缺少 udev 权限时返回 `-EACCES`）。
- 调用 `ktos_error(dev, buf, sizeof(buf))` 可读取已打开设备的最近诊断信息；`ktos_open()` 失败后可调用 `ktos_error(NULL, buf, sizeof(buf))` 读取当前线程的最近错误说明。

## 目录结构

```text
.
├── CMakeLists.txt       # CMake 构建与 CTest 测试配置
├── LICENSE              # MIT 许可证
├── include/             # 公开 C 头文件（ktos_sdk.h 及二进制协议头）
├── src/                 # 核心 SDK、协议编解码、Windows D3XX 与 Linux libusb 传输层
├── gnuradio/            # GNU Radio 3.10 Python 包（kc908）、GRC 块与示例
├── resources/           # Linux FT601 udev 规则与 Windows 版本资源模板
└── tests/               # 离线单元测试与测试专用 FT601 模拟器
```

## 许可证

本项目基于 [MIT 许可证](LICENSE) 开源。
