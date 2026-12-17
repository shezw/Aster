# Meditation 无屏虚拟显示、截图与控制台 API

[English](../../../api/graphics/meditation-capture.md) | 简体中文

**Meditation**（`platform/meditation`）在进程内存缓冲中模拟显示器，布局、合成、定时器、输入回放与脏区提交与真实显示宿主走完全一致的路径，零 SDL / 窗口系统依赖。

## 1. 无屏交互控制台与 PNG 截图

使用 `-DASTER_HEADLESS_ONLY=ON -DENABLE_CMD_CONSOLE=ON` 构建：

```sh
cmake -S . -B build-meditation -DASTER_BUILD_PLAYGROUNDS=OFF \
  -DASTER_HEADLESS_ONLY=ON -DENABLE_CMD_CONSOLE=ON
cmake --build build-meditation --target aster_view_demo

./build-meditation/runtime/aster --console --viewport 800x480
./build-meditation/runtime/aster --console --app path/to/app --backend cairo
```

### 控制台命令与管道批处理
```js
document.body.innerHTML = '<h1>Hello Aster</h1>'
aster.capture({ path: 'frame.png' })
```

| 命令 / 选项 | 行为 |
| --- | --- |
| `aster.capture({ path })` | 仅控制台宿主可用的截图指令（网页脚本本身无法写宿主文件）；在当轮提交后导出 RGBA PNG。 |
| `.multi` / `.end` / `.cancel` | 多行 JS 输入块（单条上限 64 KiB）。 |
| `.exit` 或 `Ctrl+D` | 退出。可通过标准输入管道批量执行（stdout 输出求值结果，stderr 输出页面 `console.log`）。 |
| `--ca <roots.pem>` + `--deny-remote-local` | 启用受信 HTTPS/WSS 访问（需构建时开 `-DNET_ENABLE=ON -DHTTP_ENABLE=ON -DTLS_ENABLE=ON`）。 |

## 2. 非交互回放与局部帧追踪

| CLI 参数 | 用途 |
| --- | --- |
| `--meditation --app <dir\|.astp> --frames N --dump out.argb` | 无屏渲染 `N` 帧并导出原始预乘 ARGB 像素。 |
| `--record events.ainp` / `--replay events.ainp` | 录制或确定性回放可移植 `AIN1` 输入流。 |
| `--replay-click-targets '.btn' '#submit'` | 在定时回放中按当前视口实时解析 CSS 选择器命中坐标并注入点击事件。 |
| `--frame-trace trace.bin` | 逐帧记录实际提交画面（`F`）与投递输入（`I`）的带时间戳轨迹。 |
| `--frame-trace-region x,y,w,h` | 仅截取目标物理像素子区域写入 `trace.bin`（不影响整视口布局与脏区计算）。 |
| `--user-agent <str>` / `--desktop-ua` | 设置自定义 ASCII `User-Agent`（≤ 255 字节）或启用宿主内置桌面兼容 User-Agent。 |
| `--scrollbar-mode overlay\|classic` / `--classic-scrollbar-width <1..64>` | 覆盖滚动条模式与经典槽宽（CSS px，与 `ASTER_SCROLLBAR_MODE` / `ASTER_CLASSIC_SCROLLBAR_WIDTH` 语义一致）。 |
| `--turn-budget-ms <ms>` / `--turn-max-microtasks <n>` / `--no-turn-budget` / `--latency-report` | 配置无屏或交互运行中的 `aster_pump_turn()` 回合预算，并在退出时输出延迟统计（`--meditation` / `--frames` 默认沿用 `aster_pump_for()`，传入 `--turn-budget-ms` 或 `--turn-max-microtasks` 时启用）。 |

- **Meditation Inspector 响应性**：运行 `--meditation --inspector ...` 时，宿主在阻塞 `<script>` 网络拉取期间持续轮询 Inspector 命令，`Runtime.quit` 与远程调试保持及时响应，不再等待拉取超时。

## 3. C11 嵌入接口（`platform/meditation`）

`platform/meditation` 采用纯 C11 实现，与窗口及操作系统文件 API 完全解耦：

- `aster_meditation_resize(&target, w, h)` — 分配 `w × h × 4` 字节像素缓冲（新缓冲成功后才释放旧缓冲），可直接传给 `aster_view_render_changes()`。
- `aster_meditation_png(&target, write_cb, ctx)` — 逐行将预乘 ARGB 转为直通 RGBA，并用内置 `miniz` DEFLATE 通过宿主写回调输出 PNG（额外内存仅一行像素 + 压缩器，与高度无关）。
- `aster_meditation_close(&target)` — 释放虚拟显示缓冲。
