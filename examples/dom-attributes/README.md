<!-- Aster | A S T E R | 2026-11-17
@link: https://shezw.com | @author: shezw | @email: hello@shezw.com -->
# 属性节点示例

切换主题直接修改已有 `Attr.value`；移除属性后同一对象仍能修改和重新挂回。
第三个按钮将克隆节点及其属性迁入另一个文档。页面同时使用 live NamedNodeMap
和 Window 的 ID 命名访问。

```sh
python3 tests/make_view_fixtures.py build-custom/runtime/attribute-fixtures examples/dom-attributes build-custom/runtime/text-fixtures/app
./build-custom/runtime/aster_view_demo --app build-custom/runtime/attribute-fixtures/app --backend cairo
./build-custom/runtime/aster_view_demo --app build-custom/runtime/attribute-fixtures/app.astp --backend thorvg
ctest --test-dir build-gfx-asan -R 'aster_(attribute|window_names|select_wpt)' --output-on-failure
```

字体来自现有文字测试资源；目录和包共用代码。更多 DOM / 属性接口见 [DOM & CSS API](../../docs/api/web/dom-css-layout.md)（[中文](../../docs/zh-CN/api/web/dom-css-layout.md)）。
