# KTOS 主机 SDK（`kcsdr.dll` / `libkcsdr.so`）

用于通过 USB 3.0（FTDI FT601）与 KC908 通信的跨平台 C 动态库（支持 Windows 与 Linux）。支持原版 USB3 IQ 协议以及 KTOS 自制固件协议（带序号/CRC 的 IQ 流、UTF-8 JSON 控制 RPC、二进制 SD 图片/应用传输以及实时 PCAP/PCAPNG 协议抓包流），同时保留与原版 Windows `kcsdr.dll` 1.3.4 函数表兼容的 ABI。

[English](README.md)

## 主要特性

- **自动协议协商**：`ktos_open()` 时自动识别原版固件与 KTOS 固件（IQ 模式或 MCP 模式），不向原版后端发送扩展指令。
- **预提交异步控制通道**：发送控制命令前先提交异步 IN 接收，避免主机调度延迟超过 FPGA 发送窗口。
- **250 ms 保活心跳**：连接 KTOS 后端时自动维护保活（支持能力位时使用 `0xD1` 单向保活），主机异常断开后设备自动停发。
- **高速重叠 IQ 流**：以 1 MiB 为单位持续读取 FT601 数据。调用方可按任意 4 字节对齐块消费。Windows 每次启动先提交四个请求，按已设置的采样率逐步增加至约 1.25 秒的队列，40 MS/s 最多 192 MiB。内存分配不足时停止扩展，停止接收时释放。Linux 保留四个请求。队列可吸收应用短时停读，持续吞吐仍需跟上采样率。
- **控制 RPC 与二进制传输**：提供带 CRC-32 校验的分片 JSON 控制接口（`ktos_rpc`）、调制分析（VSA）、软件 GPS L1 与 DRM30/DRM+ 数字广播封装接口（`ktos_vsa_*`、`ktos_gps_*`、`ktos_drm_*`），以及带整文件 SHA-256 校验的图片上传/下载接口（`ktos_image_upload`、`ktos_image_download`、`ktos_image_request`）。
- **实时 PCAP/PCAPNG 协议抓包流**：提供基于 `KTOS_PCAP` 的实时抓包流接口（`ktos_pcap_status`、`ktos_pcap_start`、`ktos_pcap_stop`、`ktos_pcap_set_channel`、`ktos_pcap_pull`），支持 Wi-Fi、LoRa、Bluetooth 与 Zigbee 协议分析器的 USB3 实时抓包拉流及在线切信道（适用于 Wireshark / extcap 等工具）。
- **内置解调器音频与遥测流**：提供无侵入 `KTOS_DEMOD` 接口（`ktos_demod_status`、`ktos_demod_start`、`ktos_demod_stop`、`ktos_demod_pull`），支持实时拉取 FM/AM/SSB/CW/数字语音/DRM/WEFAX/DTMB 等内置解调器的 PCM16LE 音频（8/16/32 kHz 单声道或立体声）及场强、静噪、FM 立体声锁定与音频电平遥测。
- **原有上位机兼容**：导出 `kcsdr_init()` 26 项 Windows 1.3.4 函数表，供原有 32/64 位桌面软件直接替换使用（不含网络连接及私有工厂校准接口）。
- **GNU Radio 3.10**：默认启用 Python complex64 IQ 收发块及 GNU Radio Companion 图形定义，通过公开 C ABI 支持 Windows 和 Linux。

## 目录结构

```text
.
├── CMakeLists.txt           # 独立 CMake 构建与 CTest 测试配置
├── LICENSE                  # MIT 许可证
├── include/
│   ├── ktos_sdk.h             # 公开 C ABI 头文件
│   ├── image_protocol.h       # 二进制 SD 图片/应用传输协议定义
│   ├── pcap_usb_protocol.h    # 二进制 KTOS_PCAP USB3 抓包流协议定义
│   └── demod_usb_protocol.h   # 二进制 KTOS_DEMOD 内置解调器输出协议定义
├── resources/
│   ├── version.rc.in          # Windows 文件版本资源模板
│   └── 99-kc908-ft601.rules   # Linux FT601 (0403:601f) udev 权限规则
├── src/
│   ├── internal.h             # 内部设备状态、同步原语与传输接口定义
│   ├── sdk.c                  # 设备生命周期、协议协商、保活与分片 RPC
│   ├── vsa_gps.c              # 调制分析（VSA）与软件 GPS L1 C 封装接口
│   ├── drm.c                  # DRM30 / DRM+ 数字广播 C 封装接口
│   ├── pcap.c                 # 实时 PCAP / PCAPNG 协议抓包流客户端（KTOS_PCAP）
│   ├── demod.c                # 内置解调器 PCM 与遥测流客户端（KTOS_DEMOD）
│   ├── transport_windows.c    # Windows FTDI D3XX 传输与重叠 IQ 队列
│   ├── transport_linux.c      # Linux libusb-1.0 FT601 传输与异步 IQ 队列
│   ├── image.c                # 带 SHA-256 校验的高层图片上传/下载接口
│   ├── legacy.c               # Windows 原版 1.3.4 26 项函数表适配层
│   ├── ktos_protocol.{h,c}    # 可移植 KTOS 协议编解码与 CRC-32
│   └── sha256.{h,c}           # 独立 SHA-256 实现
└── tests/
    ├── fake_d3xx.c            # Windows 离线测试用 FT601 模拟器（严禁随发布包分发）
    ├── fake_libusb.c          # Linux 离线测试用 FT601 libusb 模拟器（严禁随发布包分发）
    ├── fake_pcap_emu.h        # 离线测试用 KTOS_PCAP 共享模拟器（严禁随发布包分发）
    ├── fake_demod_emu.h       # 离线测试用 KTOS_DEMOD 共享模拟器（严禁随发布包分发）
    ├── test_sdk.c             # 协议协商、IQ 流、RPC、图片、PCAP、解调流与旧 ABI 单测
    └── test_dynamic.c         # 动态加载/卸载与线程隔离错误测试
```

## 运行依赖

### Windows
- Windows（x86 或 x64）
- 已安装 FTDI D3XX 驱动
- 与目标进程位数一致的官方 **`FTD3XX.dll` 1.3.0.4 或更新版本**，放置在 `kcsdr.dll` 同目录（本仓库不包含该厂商二进制）

### Linux
- Linux（`x86_64`、`aarch64` 等），安装系统 **`libusb-1.0`**（如 `libusb-1.0-0`），**无需**安装闭源 FTDI `libftd3xx` 驱动
- 安装 udev 规则以允许普通用户访问 FT601（`0403:601f`）：
  ```sh
  sudo cp resources/99-kc908-ft601.rules /etc/udev/rules.d/
  sudo udevadm control --reload-rules
  sudo udevadm trigger
  ```

> **注意**：测试构建产生的 `tests/FTD3XX.dll`（Windows）与 `tests/libusb-1.0.so.0`（Linux）仅为离线模拟器，切勿复制到实际部署目录。

## GNU Radio

默认启用 GNU Radio 支持，通过 `-DPython3_EXECUTABLE=...` 选择 GNU Radio 使用的
Python 解释器，即可构建、测试和安装 `kc908` Python 模块与 GRC 收发块。构建环境需有
GNU Radio 3.10 和 NumPy；只构建 C SDK 时可传入 `-DKTOS_ENABLE_GNURADIO=OFF`。

详见 [GNU Radio 安装、参数及示例（含中文说明）](gnuradio/README.md)。

## 编译与测试

### Windows

需要 CMake（>= 3.16）、支持 `-m32`/`-m64` 和 `windres` 的 MinGW-w64 GCC 工具链，以及所选 Python 环境中的 GNU Radio 3.10 和 NumPy。只构建 C SDK 时可加 `-DKTOS_ENABLE_GNURADIO=OFF`。

```powershell
# 配置并编译 64 位 kcsdr.dll 及单元测试
cmake -S . -B build-x64 -G "MinGW Makefiles" `
    -DCMAKE_BUILD_TYPE=Release `
    -DCMAKE_C_FLAGS="-m64" `
    -DBUILD_TESTING=ON
cmake --build build-x64 -j 4

# 运行离线单元测试
ctest --test-dir build-x64 --output-on-failure
```

如需编译 32 位版本供旧版 x86 上位机使用，将 `-m64` 替换为 `-m32`（并使用独立构建目录 `build-x86`）即可。

### Linux

需要 CMake（>= 3.16）、GCC/Clang、`pkg-config`、`libusb-1.0` 开发包，以及 GNU Radio 3.10 和 NumPy（如 `sudo apt install libusb-1.0-0-dev gnuradio`）。只构建 C SDK 时可加 `-DKTOS_ENABLE_GNURADIO=OFF`。

```sh
# 配置并编译 libkcsdr.so 及单元测试
cmake -S . -B build-linux -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build-linux -j "$(nproc)"

# 运行离线单元测试（自动加载 tests/libusb-1.0.so.0 模拟器）
ctest --test-dir build-linux --output-on-failure
```

## 错误码说明

- 返回 `0` 表示成功，负数表示失败。
- Windows FTDI D3XX 错误编码为 `-1000 - FT_STATUS`。
- Linux USB 传输错误及设备/协议错误均沿用 Linux 负 `errno` 编码（如权限不足返回 `-EACCES`）。
- `ktos_open()` 失败后可调用 `ktos_error(NULL, buf, cap)` 读取当前线程最近的错误说明。

## 许可证

本项目基于 [MIT 许可证](LICENSE) 开源。
