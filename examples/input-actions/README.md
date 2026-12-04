<!-- Aster | A S T E R | 2026-11-16
     @link: https://shezw.com | @author: shezw | @email: hello@shezw.com -->
# Input actions

本地交互示例：鼠标点击、Tab/Shift+Tab、Enter/Space、轮滚、两指独立拖动及主题切换。核心输入来自 Aster 队列；窗口由开发宿主提供。Linux 的 SDL/X11 仅用于开发验证，不是目标设备依赖。

从 Aster 工程根目录执行（沿用已有构建目录也可）：

```sh
cmake -S . -B build-alpha -DASTER_BUILD_PLAYGROUNDS=OFF -DNET_ENABLE=OFF
cmake --build build-alpha --target aster_view_demo -j 8
build-alpha/runtime/aster_view_demo --app build-alpha/runtime/input-fixtures/app --backend cairo
build-alpha/runtime/aster_view_demo --app build-alpha/runtime/input-fixtures/app.astp --backend thorvg
ctest --test-dir build-alpha --output-on-failure -R aster_view_input_render_comparison
```

构建会复制固定测试字体并生成等价 `.astp`，字体使用 STORE。`--record events.ainp` 记录实际 SDL 输入，`--replay events.ainp` 即时回放；当前回放不模拟原事件间隔，重置事件时间到本次实例。可与 `--headless --frames 1 --dump result.argb` 合用。

Linux 虚拟窗口验证使用 `tests/view_input_x11.py BUILD OUTPUT APP`，需要 Xvfb、xdotool、xwd。它单独设置软件窗口呈现选项。某些系统 SDL/libdbus 组合的 ASan GUI 运行需显式设置 `LSAN_OPTIONS=suppressions=.../tests/lsan_sdl_dbus.supp:print_suppressions=1`；该规则仅供 GUI 宿主测试，不能用于核心内存验收。输入事件模型见 [Document / Script / View & Input API](../../docs/api/embedded/document-script-view.md)（[中文](../../docs/zh-CN/api/embedded/document-script-view.md)）。

当前示例不包含可编辑文本控件，触摸设备仍需单独实测；鼠标及标准化多指记录不能替代真实硬件输入测试。
