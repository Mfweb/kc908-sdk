# KC908 GNU Radio 3.10 Support

Python `complex64` IQ Source/Sink blocks (`kc908`) and GNU Radio Companion (GRC) block definitions for **GNU Radio 3.10**, built on top of the KTOS Host SDK public C ABI via `ctypes`. Windows uses the SDK's D3XX transport and Linux uses `libusb-1.0` — no C++ bindings or proprietary Linux FTDI driver are required.

[简体中文](#中文说明)

## Build and Install

Run the commands below from the repository root using the Python interpreter from your GNU Radio 3.10 environment (which must have `gnuradio` and `numpy` installed):

```sh
cmake -S . -B build \
    -DCMAKE_BUILD_TYPE=Release \
    -DBUILD_TESTING=ON \
    -DPython3_EXECUTABLE=/usr/bin/python3
cmake --build build -j "$(nproc)"
ctest --test-dir build --output-on-failure
sudo cmake --install build
```

GNU Radio support is **enabled by default** (`-DKTOS_ENABLE_GNURADIO=ON`). Pass `-DKTOS_ENABLE_GNURADIO=OFF` for a C SDK-only build without GNU Radio or NumPy dependencies.

Installation places the `kc908` Python package and the real SDK shared library (`kcsdr.dll` / `libkcsdr.so`) together under the CMake install prefix, and installs the GRC definitions to `<prefix>/share/gnuradio/grc/blocks`. Test simulator libraries are never installed.

- To choose a custom prefix, pass `-DCMAKE_INSTALL_PREFIX=<prefix>` during configuration.
- Override install directories with `-DKTOS_GNURADIO_PYTHON_DIR=...` and `-DKTOS_GNURADIO_GRC_DIR=...`. On Windows, set them to your GNU Radio Python interpreter's `sysconfig.get_path('purelib')` and GNU Radio's `share/gnuradio/grc/blocks` directory (or add custom paths to `PYTHONPATH` and `GRC_BLOCKS_PATH`).
- Restart GNU Radio Companion after installation; the blocks appear under the **KC908** category.

## Running Without Installation

```sh
export PYTHONPATH="$PWD/gnuradio/python${PYTHONPATH:+:$PYTHONPATH}"
export KTOS_SDK_LIBRARY="$PWD/build/libkcsdr.so"
python3 gnuradio/examples/rx_to_file.py --help
```

Always point `KTOS_SDK_LIBRARY` to the real shared library in the build root (`build/libkcsdr.so` or `build/kcsdr.dll`), **never** the copy inside `build/tests/` (which sits next to the offline FT601 test simulator).

- **Windows**: Place the matching official `FTD3XX.dll` (>= 1.3.0.4) beside `kcsdr.dll`.
- **Linux**: Install the SDK's udev rule ([99-kc908-ft601.rules](../resources/99-kc908-ft601.rules)) for non-root access.

## Flowgraph Example and Parameters

```python
from gnuradio import blocks, gr
import kc908

tb = gr.top_block()
rx = kc908.source(sample_rate=2_000_000, center_freq=100_000_000, port=2)
head = blocks.head(gr.sizeof_gr_complex, 100_000)
samples = blocks.vector_sink_c()
tb.connect(rx, head, samples)
tb.run()
```

Select **Remote → IQ** on the KC908 and enable USB 3.0 before running. Both original firmware and KTOS IQ mode are supported; MCP mode returns an explicit error. Each `kc908.source` or `kc908.sink` exclusively opens one device in `start()` and stops/closes it in `stop()` — a source and sink cannot share the same KC908. Constructing or editing blocks in GRC does not open the device or start RF transmission.

| Parameter | Description |
| --- | --- |
| `device_index` | SDK enumeration index (default `0`) |
| `sample_rate` | Integer IQ clock in Hz, `2000000`–`40000000` (default `2000000`) |
| `center_freq` | Center frequency in integer Hz (default `100000000`); model/port limits are enforced by firmware |
| `port` | Physical RF connector **`1` or `2`** (RX default `2`, TX default `1`) |
| `attenuation` | RF attenuation in dB, `0`–`31` (RX default `0`, TX default `31`) |
| `if_gain` | Raw protocol IF gain byte, `0`–`255` (default `0`); valid range depends on device |
| `amp` | RX only: **`-1` / `0` / `1`** selects **`0` / `20` / `40` dB** (default `0`) |
| `library_path` | Explicit SDK library path; otherwise uses `KTOS_SDK_LIBRARY`, the bundled library, then system lookup |
| `buffer_samples` | Maximum complex samples per `work()` call, `1`–`262144` (default `16384`) |

### Runtime Behavior and Sample Format

- **Runtime setters**: `set_sample_rate`, `set_center_freq`, `set_port`, `set_attenuation`, `set_if_gain`, and (RX only) `set_amp`. Changing the sample rate does not resample or tag the stream; update downstream rate-dependent blocks in your flowgraph accordingly.
- **Sample conversion**: RX outputs `numpy.complex64` converted from interleaved little-endian signed `int16` I/Q scaled by `1 / 32768`. TX consumes `complex64`, scales by `32768`, rounds to nearest even, and saturates to `[-32768, 32767]` (`NaN` maps to `0`, infinities saturate).
- **TX safety**: `kc908.sink` defaults to `31 dB` attenuation and starts RF output only when `start()` is called. Always configure an appropriate frequency, attenuation, and RF load before running a transmit flowgraph.
- **Clocking & errors**: Hardware paces the flowgraph, so no GNU Radio Throttle block is needed. SDK failures raise `kc908.SDKError` (carrying the original negative status code) and close the device connection.
- **Receive example**: `gnuradio/examples/rx_to_file.py` captures complex64 samples directly to a `.cfile` compatible with GNU Radio's File Source (`--help` lists all options).

## Testing

With `-DBUILD_TESTING=ON`, `ctest` runs offline Python QA tests (`gnuradio_qa` and `gnuradio_grc_qa`) against the in-tree FT601 test simulator without requiring physical hardware.

---

## 中文说明

基于 KTOS 主机 SDK 公开 C ABI（通过 `ctypes` 调用）的 **GNU Radio 3.10** Python `complex64` 收发模块（`kc908`）与 GNU Radio Companion（GRC）图形块定义。Windows 使用 SDK 的 D3XX 传输层，Linux 使用 `libusb-1.0`，无需 C++ 绑定或闭源 Linux FTDI 驱动。

### 编译与安装

在仓库根目录执行以下命令，并指定 GNU Radio 3.10 对应的 Python 解释器（需已安装 `gnuradio` 与 `numpy`）：

```sh
cmake -S . -B build \
    -DCMAKE_BUILD_TYPE=Release \
    -DBUILD_TESTING=ON \
    -DPython3_EXECUTABLE=/usr/bin/python3
cmake --build build -j "$(nproc)"
ctest --test-dir build --output-on-failure
sudo cmake --install build
```

GNU Radio 支持**默认启用**（`-DKTOS_ENABLE_GNURADIO=ON`）。仅需编译 C SDK 时可传入 `-DKTOS_ENABLE_GNURADIO=OFF` 以跳过 Python/GNU Radio 依赖。

安装会将 `kc908` Python 包与正式 SDK 动态库（`kcsdr.dll` / `libkcsdr.so`）一并安装到 CMake 安装前缀下，并将 GRC 块定义安装到 `<prefix>/share/gnuradio/grc/blocks`。离线测试模拟器绝不会被安装。

- 配置阶段可通过 `-DCMAKE_INSTALL_PREFIX=<prefix>` 指定自定义安装前缀。
- 可通过 `-DKTOS_GNURADIO_PYTHON_DIR=...` 与 `-DKTOS_GNURADIO_GRC_DIR=...` 覆盖目标目录。Windows 下可分别指向 GNU Radio Python 的 `sysconfig.get_path('purelib')` 与 GNU Radio 的 `share/gnuradio/grc/blocks`（或将自定义目录加入 `PYTHONPATH` 与 `GRC_BLOCKS_PATH`）。
- 安装完成后重启 GNU Radio Companion，即可在 **KC908** 分类下找到收发块。

### 免安装运行

```sh
export PYTHONPATH="$PWD/gnuradio/python${PYTHONPATH:+:$PYTHONPATH}"
export KTOS_SDK_LIBRARY="$PWD/build/libkcsdr.so"
python3 gnuradio/examples/rx_to_file.py --help
```

请务必将 `KTOS_SDK_LIBRARY` 指向构建根目录下的正式动态库（`build/libkcsdr.so` 或 `build/kcsdr.dll`），**切勿**使用 `build/tests/` 目录中的副本（该目录下带有离线测试模拟器）。

- **Windows**：将匹配架构的官方 `FTD3XX.dll`（>= 1.3.0.4）放置在 `kcsdr.dll` 同目录。
- **Linux**：安装 SDK 提供的 udev 规则（[99-kc908-ft601.rules](../resources/99-kc908-ft601.rules)）以允许普通用户访问设备。

### 流图示例与参数说明

```python
from gnuradio import blocks, gr
import kc908

tb = gr.top_block()
rx = kc908.source(sample_rate=2_000_000, center_freq=100_000_000, port=2)
head = blocks.head(gr.sizeof_gr_complex, 100_000)
samples = blocks.vector_sink_c()
tb.connect(rx, head, samples)
tb.run()
```

运行前请在 KC908 上切换至 **远程 → IQ** 并开启 USB 3.0。支持原版固件与 KTOS IQ 模式；若设备处于 MCP 模式则会明确报错。每个 `kc908.source` 或 `kc908.sink` 在 `start()` 时独占打开设备并在 `stop()` 时停止关闭，同一个 KC908 不能同时分配给 Source 和 Sink。在 GRC 中添加或编辑块不会打开设备或触发发射。

| 参数 | 说明 |
| --- | --- |
| `device_index` | SDK 设备枚举索引（默认 `0`） |
| `sample_rate` | 整数 IQ 采样率（Hz），范围 `2000000`–`40000000`（默认 `2000000`） |
| `center_freq` | 整数中心频率（Hz，默认 `100000000`），机型与端口频率范围由固件校验 |
| `port` | 物理射频端口编号 **`1` 或 `2`**（RX 默认 `2`，TX 默认 `1`） |
| `attenuation` | 射频衰减（dB），范围 `0`–`31`（RX 默认 `0`，TX 默认 `31`） |
| `if_gain` | 协议原始中频增益字节，`0`–`255`（默认 `0`），有效范围取决于机型 |
| `amp` | 仅 RX：**`-1` / `0` / `1`** 分别对应 **`0` / `20` / `40` dB**（默认 `0`） |
| `library_path` | 显式指定 SDK 动态库路径；留空时依次查找 `KTOS_SDK_LIBRARY`、包内附带库与系统库 |
| `buffer_samples` | 单次 `work()` 最多处理的复采样点数，`1`–`262144`（默认 `16384`） |

### 运行期行为与数据格式

- **运行期调整接口**：支持 `set_sample_rate`、`set_center_freq`、`set_port`、`set_attenuation`、`set_if_gain` 及（仅 RX）`set_amp`。修改采样率不会自动重采样或打标，流图中的下游模块需同步更新。
- **采样格式转换**：RX 将交错小端有符号 `int16` I/Q 按 `1 / 32768` 归一化输出为 `numpy.complex64`；TX 将 `complex64` 乘以 `32768`、就近舍入并饱和截断至 `[-32768, 32767]`（`NaN` 置零，无穷大饱和）。
- **发射安全提示**：`kc908.sink` 默认衰减为 `31 dB`，仅在流图 `start()` 时开启射频输出。运行发射流图前请确认频率、衰减及负载连接安全。
- **节拍与错误处理**：流图由硬件时钟节拍驱动，无需额外串联 Throttle 块。SDK 调用失败会抛出 `kc908.SDKError`（保留原始负错误码）并自动关闭设备连接。
- **接收示例**：`gnuradio/examples/rx_to_file.py` 可录制复数 `complex64` 采样到 `.cfile` 文件（兼容 GNU Radio File Source），使用 `--help` 查看全部参数。

### 离线测试

开启 `-DBUILD_TESTING=ON` 后，`ctest` 会自动基于测试用 FT601 模拟器执行 Python QA 测试（`gnuradio_qa` 与 `gnuradio_grc_qa`），无需连接实物设备。
