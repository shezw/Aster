<!-- Aster | A S T E R | 2026-11-19
@link: https://shezw.com | @author: shezw | @email: hello@shezw.com -->
# SVG 输入示例

两个圆点可独立拖动；指针捕获保证拖出图形后仍接收移动，多指互不覆盖状态。
Tab 和方向键共用标准焦点/键盘输入。JS 通过 getScreenCTM 的逆矩阵把客户端位置
转换为 SVG 用户坐标，不能把 offsetX 当作 viewBox 坐标直接使用。
焦点描边由示例 CSS 提供，文字使用 HTML，未依赖尚未实现的 SVG text。

从 Aster 根目录，将示例和宿主默认字体装入目录及 `.astp`：

```sh
python3 tests/make_svg_input_fixtures.py \
  build-gfx-asan/runtime/svg-input-fixtures build-gfx-asan/runtime/text-fixtures/app
build-gfx-asan/runtime/aster_view_demo \
  --app build-gfx-asan/runtime/svg-input-fixtures/app --backend cairo
build-gfx-asan/runtime/aster_view_demo \
  --app build-gfx-asan/runtime/svg-input-fixtures/app.astp --backend thorvg
```

运行时需 `SVG_ENABLE=ON`；无需 XML 或网络。示例检查 SVG 方法是否存在，
旧固件或关闭 SVG 的固件显示明确提示。生成器另输出 `actions.ainp`，供宿主
`--replay` 重放鼠标拖动、键盘及双指事件；这不能替代真实触控设备验证。
能力范围见 [SVG API](../../docs/api/web/svg.md)（[中文](../../docs/zh-CN/api/web/svg.md)）。
