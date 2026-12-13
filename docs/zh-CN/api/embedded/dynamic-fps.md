# 动态帧率分级（DFPS）与统一帧节拍器（`aster.h`）

[English](../../../api/embedded/dynamic-fps.md) | 简体中文

头文件：`include/aster/aster.h` · JS 接口：`globalThis.aster.fps`

Aster 内核提供统一的相位锁定帧节拍器与活动度遥测，**不内置硬编码帧率策略**；具体何时升档、降档或停帧由宿主系统（OS/平台宿主）或应用层决定，以便在嵌入式设备上按交互与能耗需求精确控制屏幕刷新频率。

## 1. 离散帧率档位（`AsterFpsTier`）

| 档位 | 解析值（Hz） | 帧间隔 | 行为说明 |
| --- | ---: | ---: | --- |
| `ASTER_FPS_0` | `0` | `UINT64_MAX` | 暂停周期性动画、平滑滚动与跟随型 `rAF`；输入、定时器与显式渲染仍可即时唤醒。 |
| `ASTER_FPS_1` | `1` | `1000 ms` | 超低频状态刷新（时钟、传感器仪表等）。 |
| `ASTER_FPS_5` | `5` | `200 ms` | 低频背景动效。 |
| `ASTER_FPS_10` | `10` | `100 ms` | 省电动画 / 慢渐变。 |
| `ASTER_FPS_30` | `30` | `33.33 ms` | 常规嵌入式 HMI 平衡档。 |
| `ASTER_FPS_60` | `60` | `16.67 ms` | 默认档位。 |
| `ASTER_FPS_90` | `90` | `11.11 ms` | 高刷档（若高于 `ASTER_MAX_FPS` 自动钳位）。 |
| `ASTER_FPS_120` | `120` | `8.33 ms` | 高刷档（若高于 `ASTER_MAX_FPS` 自动钳位）。 |
| `ASTER_FPS_MAX` | `ASTER_MAX_FPS` | `1e9 / ASTER_MAX_FPS` | 编译期上限，默认 `120`。 |

## 2. 编译期配置

| CMake / 预处理器选项 | 默认值 | 说明 |
| --- | --- | --- |
| `ASTER_MAX_FPS` | `120` | `ASTER_FPS_MAX` 对应的上限帧率（合法范围 `1..1000`）；更高档位自动钳位至该上限。 |
| `ASTER_FIXED_JS_FRAMES` | `0` | `0` 表示 JS `requestAnimationFrame` 跟随当前动态帧率；设为 `1\|5\|10\|30\|60\|90\|120\|MAX` 时编译期硬锁定 JS 帧率，运行期不可解锁（`aster_set_js_fps_fixed` 返回 `ASTER_DENIED`）。 |

## 3. 宿主 / 系统 C API

- **启动配置（`AsterConfig`）**：`fps_tier`（默认 `ASTER_FPS_60`）、`fixed_js_frames` 与 `fixed_js_fps`、`allow_script_fps_control`（默认 `true`，设为 `false` 时仅允许系统/宿主控频）。
- **运行期控制与查询**：
  - `aster_set_fps_tier(a, tier)` / `aster_get_fps_tier(a)` / `aster_get_fps(a)` / `aster_get_frame_interval_ns(a)`
  - `aster_get_js_fps(a)` / `aster_get_js_frame_interval_ns(a)` / `aster_is_js_fps_fixed(a)` / `aster_set_js_fps_fixed(a, fixed, tier)`
  - `aster_fps_max()` / `aster_fps_tier_valid(tier)` / `aster_fps_resolve(tier)` / `aster_fps_interval_ns(tier)` / `aster_fps_parse_tier(text, &tier)`
- **变更通知与遥测（供外部调频策略使用）**：
  - `aster_set_fps_observer(a, cb, ctx)`：宿主或脚本切档均同步回调，便于联动屏幕刷新率、TE 分频或触控轮询。
  - `aster_frame_metrics(a)`：返回 `AsterFrameMetrics`（`flags` 含 `INPUT`、`SCROLL`、`CSS_MOTION`、`RAF`、`UI_MOTION`、`DIRTY`、`VISIBLE` 活动位，及最近一次 `pump`/`render`/`present` 耗时、脏像素数与累计渲染帧数）。
  - `aster_frame_report_present(a, present_ns)`：宿主回传实际推屏耗时。

## 4. 环境变量与宿主 CLI 参数

- **POSIX 环境变量**（经 `aster_posix_apply_environment`）：
  - `ASTER_FPS=0|1|5|10|30|60|90|120|max`
  - `ASTER_FIXED_JS_FRAMES=follow|off|0|1|5|10|30|60|90|120|max`
  - `ASTER_ALLOW_SCRIPT_FPS=0|1`
- **宿主 CLI**（`aster_view_demo`、`aster_document`）：
  - `--fps <tier>`、`--fixed-js-fps <tier>`、`--deny-script-fps`

## 5. 应用层 JS 接口（`globalThis.aster.fps`）

```js
aster.fps.get();       // 当前生效帧率（Hz 数值，如 60）
aster.fps.getTier();   // 当前档位：0|1|5|10|30|60|90|120|"max"
aster.fps.set(30);     // 成功返回 true；宿主禁用脚本控频返回 false；非法档位抛 RangeError
aster.fps.getJsFps();  // 当前生效 rAF 帧率（默认跟随 get()，锁定模式返回固定值）
aster.fps.isJsFixed(); // JS rAF 是否处于固定锁定状态
aster.fps.max;         // 只读编译期上限（ASTER_MAX_FPS）
aster.fps.MAX;         // "max"
aster.fps.tiers;       // 冻结的合法档位数组
```

## 相关文档

- [核心与平台契约（`aster.h`）](core-platform.md)
- [CMake 裁剪配置](cmake-profiles.md)
