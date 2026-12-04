<!-- Aster | A S T E R | 2026-11-18
@link: https://shezw.com | @author: shezw | @email: hello@shezw.com -->
# 内联 SVG 图标

四份 `symbol` 定义通过五个 `use` 实例显示，两个时钟共用路径并分别继承颜色。
两个色块展示线性／径向渐变。按钮分别修改 `color`、共享路径 `d`、透明度、
渐变变换和色标，两后端消费相同的绘制结果。
示例只使用本地 HTML，不依赖通用 XML 或网络。

从 Aster 根目录运行（已有带桌面宿主的 Alpha 构建）：

```sh
python3 tests/make_svg_inline_fixtures.py \
  build-alpha/runtime/svg-inline-fixtures build-alpha/runtime/text-fixtures/app
build-alpha/runtime/aster_view_demo \
  --app build-alpha/runtime/svg-inline-fixtures/app --backend cairo
build-alpha/runtime/aster_view_demo \
  --app build-alpha/runtime/svg-inline-fixtures/app.astp --backend thorvg
```

生成器加入三种既有本地字体，字体在 ZIP 中使用 STORE，并附加启动断言：
检查图标尺寸、主题按钮的 currentColor 传播、路径按钮的 DOM 修改、渐变方向和色标更新，成功输出 `SVG_ICONS_PASS`。
原始 `index.html` 不含测试断言，打开后可直接交互。
必须启用 `SVG_ENABLE`；关闭时仍可运行 HTML，但不会显示 SVG 子树。

当前支持范围及接口说明见 [SVG API](../../docs/api/web/svg.md)（[中文](../../docs/zh-CN/api/web/svg.md)）。
