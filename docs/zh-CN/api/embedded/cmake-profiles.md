# CMake 裁剪与构建配置速查

[English](../../../api/embedded/cmake-profiles.md) | 简体中文

## 核心能力开关总表

| CMake 选项 | 默认值 | 作用 |
| --- | :-: | --- |
| `ASTER_BUILD_ALPHA` | `ON` | 构建正式运行时静态/共享库与桌面宿主（`runtime/`）。 |
| `ASTER_BUILD_DOCUMENT` | `ON` | 构建 HTML/DOM/CSS/QuickJS（`aster_html`、`aster_css`、`aster_script`）。 |
| `ASTER_BUILD_GRAPHICS` | `ON` | 构建文字、图像、图形与视图模块（`aster_graphics`、`aster_view`）。 |
| `ASTER_BUILD_PLAYGROUNDS` | `ON` | 构建独立的 Cairo、ThorVG 与 PBT 实验台（`Playground/`）。 |
| `ASTER_HEADLESS_ONLY` | `OFF` | 剥离 SDL2 与桌面窗口链接，保留纯软件绘制与 Meditation。 |
| `ASTER_BACKEND_CAIRO` / `ASTER_BACKEND_THORVG` | `ON` / `ON` | 单选或双开 CPU 图形后端。 |
| `ENABLE_SHARED_ASTER` | `OFF` | 以共享库形式构建 `libaster.so` 与 `libqjs.so`（启用 PIC）。 |
| `ENABLE_CMD_CONSOLE` | `OFF` | 在桌面宿主中启用交互式 `--console` 终端与 `aster.capture()`。 |
| `MCU_OPTIMIZE` | `OFF` | 开启 MCU 性能档（全程 FreeType 排版 + 低内存字体流缓存）。 |
| `ASTER_BUILTIN_DEBUG_INFO` | `LINES` | 内置脚本字节码调试信息档位（`LINES`、`FULL`、`NONE`）。 |
| `NET_ENABLE` | `OFF` | 网络服务总开关（子项：`HTTP_ENABLE=ON`、`WEBSOCKET_ENABLE=OFF`、`TLS_ENABLE=OFF`）。 |
| `DEVICE_ENABLE` | `ON` | Device Access v3 总开关（`DEVICE_MOCK_ENABLE=ON` 构建桌面模拟驱动库）。 |
| `XML_ENABLE` / `SVG_ENABLE` | `ON` / `ON` | 独立控制 Expat XML DOM 与 SVG 矢量/图片能力。 |
| `BACKDROP_FILTER_ENABLE` | `ON` | 控制 CSS `backdrop-filter` 背景采样与滤镜。 |
| `WOFF2_ENABLE` / `WEBP_ENABLE` | 自动 | 控制 Brotli WOFF2 字体与静态 WebP 解码。 |
| `ASTER_INDEXED_DB` / `ASTER_SYSTEM_INTL` | 自动 | 控制 IndexedDB 与系统 ICU `Intl` 集成。 |
| `ASTER_USE_EXTERNAL_LIBS` | `OFF` | 链接系统/预编共享库（支持按库覆盖 `ASTER_USE_EXTERNAL_{CAIRO,PIXMAN,FREETYPE,PNG,ZLIB,JPEG,EXPAT}`）。 |
| `ASTER_SANITIZE` | `OFF` | 为运行时及私有图形库开启 ASan + UBSan 检测。 |

## Device Access v3 细粒度裁剪

板级驱动代码可 `#include <aster/device_config.h>` 按生效宏条件编译：

- 按设备类：`-DDEVICE_<CLASS>_ENABLE=ON|OFF`（`GPIO`/`UART`/`BLE`/`WLAN` 默认开；`I2C`/`SPI`/`PWM`/`ADC`/`DAC`/`CAN`/`BLOCK`/`KV`/`SENSOR`/`POWER` 默认关）。
- 按方法：`-DDEVICE_<CLASS>_<METHOD>_ENABLE=OFF`（如 `-DDEVICE_I2C_SCAN_ENABLE=OFF`、`-DDEVICE_CAN_WRITE_ENABLE=OFF`）。
- 按事件：`-DDEVICE_<CLASS>_EVENT_<EVENT>_ENABLE=OFF`（如 `-DDEVICE_UART_EVENT_DATA_ENABLE=OFF`）。

## 常用构建配方

### 1. 外部工程子目录接入（无屏设备 + JS）
```cmake
add_subdirectory(vendor/Aster aster-build EXCLUDE_FROM_ALL)
add_library(board_uart STATIC uart_provider.c)
target_link_libraries(board_uart PRIVATE aster)

add_executable(board_app main.c)
target_link_libraries(board_app PRIVATE board_uart aster_script aster_posix)
```

### 2. 极简无窗口 GUI（单后端、去 Playground、带控制台）
```sh
cmake -S . -B build-hmi -DCMAKE_BUILD_TYPE=Release \
  -DASTER_BUILD_PLAYGROUNDS=OFF -DASTER_HEADLESS_ONLY=ON \
  -DASTER_BACKEND_CAIRO=ON -DASTER_BACKEND_THORVG=OFF \
  -DENABLE_CMD_CONSOLE=ON -DDEVICE_MOCK_ENABLE=OFF
```

### 3. 完整联网 Web 运行时（HTTPS + WSS）
```sh
cmake -S . -B build-net -DCMAKE_BUILD_TYPE=Release \
  -DASTER_BUILD_PLAYGROUNDS=OFF \
  -DNET_ENABLE=ON -DHTTP_ENABLE=ON -DWEBSOCKET_ENABLE=ON -DTLS_ENABLE=ON
```
