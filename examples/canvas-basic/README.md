<!-- Aster | A S T E R | 2026-11-19
@link: https://shezw.com | @author: shezw | @email: hello@shezw.com -->
# Canvas 本地示例

```sh
cmake --build build-gfx-asan --target aster_canvas_fixtures aster_view_demo -j 6
build-gfx-asan/runtime/aster_view_demo --app build-gfx-asan/runtime/canvas-fixtures/app --backend cairo --budget-mib 8
```

`--backend thorvg` 使用同一应用；入口可换成 `canvas-fixtures/app.astp`。
构建目标会复制宿主所需的固定字体，源码目录本身不附带重复字体文件。

Draw 按钮更新柱形和旋转叠加图，range 改变柱高，Clear 清除画布。上方曲线与圆环使用当前路径和 stroke。
左下方条纹圆使用 arc/clip 限制矩形填充，restore 后继续普通绘制。
中间两块圆角标记由同一个 Path2D 经 addPath 复制/平移，绘制时检查区域内部与间隙的命中结果。
右上角色块由 ImageData/putImageData 直接写入；其下两块使用 drawImage，从独立 Canvas
分别进行最近邻放大与平滑裁切，验证采样状态与来源快照。Canvas 固有像素尺寸 320×180，
CSS 显示尺寸 640×300；两者有意分开，验证位图缩放和 CSS 盒子。

当前示例涵盖矩形、路径/`Path2D`/`roundRect`/命中查询、裁剪、变换、`drawImage`、渐变/图案、虚线、合成、文字和像素 API；完整接口与边界见 [Canvas 2D API](../../docs/api/web/canvas-2d.md)（[中文](../../docs/zh-CN/api/web/canvas-2d.md)）。

渐变色条使用 `createLinearGradient` / `addColorStop` 和 `fillStyle`。

图案色带使用 `createPattern` 与 `setTransform`，清空、按钮重绘和 range 更新共用同一对象；图案源为另一个 Canvas 的不可变快照。

圆角标记内的英文和中文由共享字体链路整形，使用 `fillText` 绘制。

右侧黑／灰色条来自 `alpha: false` 的独立 Canvas：未绘制部分为不透明黑色，半透明白色叠加后得到灰色，可通过 `getContextAttributes()` 读取。

顶端虚线使用 `setLineDash([8, 4])`，经过 `save`/`restore` 保持其他实线绘制。

顶部重叠色块使用 `multiply` 合成模式。
