<!-- Aster | A S T E R | 2026-11-17
@link: https://shezw.com | @author: shezw | @email: hello@shezw.com -->
# Field station

Aster 的综合本地应用示例。800×480，888 个 DOM 节点、105 条样式规则、
50 行传感器列表、四张独立的 256×256 RGBA PNG。包含主题切换、动态数据、
中英阿文字与组合字符，以及文本输入、复选框、单选框、range、textarea、select。
数据由确定性本地模拟产生；Start/Pause 控制定时更新，Update 推进一次数据。
Apply settings 更新本次运行中的应用状态，Reset 恢复控件默认值，不声称持久化存储。

## 构建和运行

在 Aster 根目录，使用已配置的双后端构建目录：

```sh
cmake --build build-gfx-asan --target aster_view_demo aster_alpha_application_test
build-gfx-asan/runtime/aster_view_demo --app build-gfx-asan/runtime/alpha-fixtures/app --backend cairo --budget-mib 16
build-gfx-asan/runtime/aster_view_demo --app build-gfx-asan/runtime/alpha-fixtures/app.astp --backend thorvg --budget-mib 16
```

构建时将已固定版本的 Noto 字体和许可证复制进应用，并生成确定性的 `.astp`。
字体以 STORE 保存，图片和应用文件使用 DEFLATE。源码目录不复制庞大的字体文件。
四张图片来自 `tools/dashboard_images.py`，可以重新生成。

宿主默认预算为 8 MiB。完整应用支持 8／16 MiB 双后端及目录／`.astp` 包运行，网络版可在活动 WSS 期间联合执行 HTTPS GET / POST。

表单按钮执行本地应用动作。完整能力与 API 参考见 [DOM / CSS / Layout API](../../docs/api/web/dom-css-layout.md)（[中文](../../docs/zh-CN/api/web/dom-css-layout.md)）。
