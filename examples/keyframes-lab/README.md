<!-- Aster | A S T E R | 2026-11-17
@link: https://shezw.com | @author: shezw | @email: hello@shezw.com -->
# Keyframes lab

本地 HTML/CSS/JS 动画示例：中文／阿拉伯文、位移、旋转、透明度、文字及背景／
边框颜色；两个动画共享运行时时间，支持暂停、恢复、重启和调速。
Run sequence 会依次执行这些操作，最后保持暂停，供固定时钟验收。

构建 `aster_view_demo` 后，运行：

```sh
build-gfx-asan/runtime/aster_view_demo --app build-gfx-asan/runtime/keyframes-fixtures/app --backend cairo
build-gfx-asan/runtime/aster_view_demo --app build-gfx-asan/runtime/keyframes-fixtures/app.astp --backend thorvg
```

`aster_keyframes_demo_render` 使用标准指针输入点击 Run sequence，运行相同本地
应用，比较目录／包内加载的像素一致性，以及两个后端的抗锯齿容差。该测试的
外部 800×480 显示目标单列；此示例不替代第六阶段的固定 8 MiB 基线应用。

信号条通过父节点关键帧中的 `--signal-size`／`--signal-color` 驱动子节点宽度和颜色；暂停、恢复和包内运行沿用同一份应用。

Restart 使用 `requestAnimationFrame` 在帧回调阶段重新启动动画；连续点击会取消前一个待执行的重启回调。
