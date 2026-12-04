<!-- Aster | A S T E R | 2026-11-18
@link: https://shezw.com | @author: shezw | @email: hello@shezw.com -->
# SVG 图片示例

五个 HTML 图片元素使用三份 SVG 文件：两个尺寸的共用图标、两个视口的媒体查询图片，
以及带根节点变换、透明度和引用裁剪的图片。黑色图标不继承页面红色或 img 的绿色。
示例是静态的；JS 在 `imageEvents` 中记录图片加载结果。

在 Aster 根目录、已有双后端桌面构建时运行：

```sh
python3 tests/make_svg_image_fixtures.py \
  build-alpha/runtime/text-fixtures/app /tmp/aster-svg-images
# 桌面演示宿主固定声明三种字体；专项图片测试只使用第一种。
cp build-alpha/runtime/text-fixtures/app/NotoNaskhArabic-Regular.ttf /tmp/aster-svg-images/app/
cp build-alpha/runtime/text-fixtures/app/NotoSansCJKsc-Regular.otf /tmp/aster-svg-images/app/
python3 tools/pack.py /tmp/aster-svg-images/app /tmp/aster-svg-images/demo.astp
build-alpha/runtime/aster_view_demo --app /tmp/aster-svg-images/app --backend cairo
build-alpha/runtime/aster_view_demo --app /tmp/aster-svg-images/demo.astp --backend thorvg
```

要求 `SVG_ENABLE=ON`、`XML_ENABLE=ON`。本地示例不要求网络。
生成器也会加入损坏、超限和静态隔离测试素材，这些不进入示例页面。
基础脚本操作仍使用 `image.src`、`image.onload` 和 `image.onerror`；
矢量图内部的节点不向宿主 JS 暴露。

[SVG 支持范围与资源约束](../../docs/api/web/svg.md)（[中文](../../docs/zh-CN/api/web/svg.md)）。
