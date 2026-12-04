<!-- Aster | A S T E R | 2026-11-17
@link: https://shezw.com | @author: shezw | @email: hello@shezw.com -->
# 定位布局示例

按钮改变绝对定位卡片的位置、滚动容器及复位。右上角标签固定在视口，卡片内部圆点跟随卡片；多语言文字使用共享文字链路。

```sh
python3 tests/make_view_fixtures.py build-custom/runtime/position-fixtures examples/position-lab build-custom/runtime/text-fixtures/app
./build-custom/runtime/aster_view_demo --app build-custom/runtime/position-fixtures/app --backend cairo
./build-custom/runtime/aster_view_demo --app build-custom/runtime/position-fixtures/app.astp --backend thorvg
ctest --test-dir build-gfx-asan -R 'aster_(view_position|positioning)' --output-on-failure
```

更多定位与布局能力见 [DOM / CSS / Layout API](../../docs/api/web/dom-css-layout.md)（[中文](../../docs/zh-CN/api/web/dom-css-layout.md)）。
