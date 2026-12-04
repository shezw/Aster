<!-- Aster | A S T E R | 2026-11-16
@link: https://shezw.com | @author: shezw | @email: hello@shezw.com -->
# Range controls

本地设置面板，展示整数、小数、负值、RTL 滑轨及表单重置。鼠标/触控拖动，方向键调节，Home/End 到达边界，PageUp/PageDown 大步调节。JS 更新数值和进度条。

完成正式运行时的构建后运行（构建目录可替换）：

```sh
build-custom/runtime/aster_view_demo --app build-custom/runtime/range-fixtures/app --backend cairo
build-custom/runtime/aster_view_demo --app build-custom/runtime/range-fixtures/app.astp --backend thorvg
ctest --test-dir build-custom --output-on-failure -R 'aster_(numeric_.*|number_native|view_range_.*)'
```

构建自动生成带字体的目录应用与等价 `.astp`。`input` 实时更新，`change` 表示用户完成操作；脚本修改 value 不发这两个事件。两个手指可同时调节两个控件；取消手势保留当前值，不提交 change。

当前为水平滑轨，支持 CSS 尺寸、颜色、方向和普通盒样式。完整控件与表单能力见 [Web Coverage](../../docs/web-coverage.md)（[中文](../../docs/zh-CN/web-coverage.md)）。
