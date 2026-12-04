<!-- Aster | A S T E R | 2026-11-17
@link: https://shezw.com | @author: shezw | @email: hello@shezw.com -->
# Layer lab

`cmake --build build-custom` 生成 `build-custom/runtime/stack-fixtures/app` 和
等价 `.astp` 包。运行：

```sh
build-custom/runtime/aster_view_demo --app build-custom/runtime/stack-fixtures/app --backend cairo
build-custom/runtime/aster_view_demo --app build-custom/runtime/stack-fixtures/app.astp --backend thorvg
```

点击 Swap layers 改变卡片的 z-index；点击 Group opacity 对卡片和固定徽标统一
合成透明度；点击 Scroll scene 滚动内容。点击重叠处的卡片，底部显示实际接收点击
的卡片名称。固定徽标参与祖先透明组，但位置不随场景滚动。

自动验收为 `ctest --test-dir build-custom -R aster_stacking_render --output-on-failure`。
同一份 12 条输入记录驱动两个后端和两种资源装载方式；验证七个应用状态、采样
颜色、目录／包像素一致性，以及有容差的双后端图像对照。
