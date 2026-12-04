<!-- Aster | A S T E R | 2026-11-17
@link: https://shezw.com | @author: shezw | @email: hello@shezw.com -->
# Select 设置面板

包含多语言单选下拉框、分组/禁用选项、多选传感器列表、端口列表和表单重置。界面由本地 HTML/CSS 构建，脚本监听 input/change 更新摘要；控件状态、绘制和输入行为由 Aster 原生实现。

在包含图形和文字依赖的构建目录运行：

```sh
cmake --build build-custom -j 6
./build-custom/runtime/aster_view_demo --app build-custom/runtime/select-fixtures/app --backend cairo
./build-custom/runtime/aster_view_demo --app build-custom/runtime/select-fixtures/app.astp --backend thorvg
ctest --test-dir build-custom -R 'select' --output-on-failure
```

CMake 生成的目录/包包含固定字体；直接加载源码目录缺少这些字体。Cairo 和 ThorVG 使用相同控件实现，运行时选择后端。

鼠标点开下拉框，方向键/Home/End 导航，Enter 提交，Escape 取消；多选列表支持 Ctrl/Meta 切换及 Shift 范围选择，触摸点按可以直接切换。轮滚或键盘可移动列表，可输入前缀查找。当前不支持触控拖动滚动及完整 Unicode 大小写折叠。窗口通过系统关闭按钮关闭，`--escape-quit` 仅供需要该行为的开发工具显式使用。

完整控件支持与能力矩阵见 [Web Coverage](../../docs/web-coverage.md)（[中文](../../docs/zh-CN/web-coverage.md)）。
