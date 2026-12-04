<!-- Aster | A S T E R | 2026-11-17
@link: https://shezw.com | @author: shezw | @email: hello@shezw.com -->
# Transform lab

构建生成 `build-custom/runtime/transform-fixtures/app` 和等价 `.astp` 包。

```sh
build-custom/runtime/aster_view_demo --app build-custom/runtime/transform-fixtures/app --backend cairo
build-custom/runtime/aster_view_demo --app build-custom/runtime/transform-fixtures/app.astp --backend thorvg
```

Rotate card 改变琥珀色卡片角度；Scale card 切换缩放；Scroll scene 滚动内容。
点击旋转后的卡片可查看实际接收点击的卡片名称。右侧竖向滑块由普通 range 控件
旋转 90° 得到，拖动可改变底部的 Level。

自动回放：`ctest --test-dir build-custom -R aster_transform_render --output-on-failure`。
10 条输入、6 个状态；两后端、目录和包使用同一份记录。原生控件测试另行验证
旋转文本选区、IME 光标矩形、列表选择和滑块拖动。
