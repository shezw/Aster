<!-- Aster | A S T E R | 2026-11-16
@link: https://shezw.com | @author: shezw | @email: hello@shezw.com -->
# Scroll view witness

Tab focuses either list. The arrow keys move 40 CSS pixels, Page Up and Page Down move seven eighths of the visible extent, and Home and End move to the top or bottom. Space pages down and Shift+Space pages up. At an edge the next scrollable ancestor can consume the key. The status line follows changes from the keyboard, mouse wheel or script.

Text fields, selection controls and sliders retain their own keys. A cancelled keydown skips the default scroll action. Drag either list with a finger, or use one finger on each to scroll independently. With a mouse, drag a thumb or click its track to page. The right-to-left list places its vertical bar on the left. See [DOM / CSS / Layout API](../../docs/api/web/dom-css-layout.md) and [Compositor & `--aster-*` Extensions](../../docs/api/web/aster-extensions.md) for scrolling behavior.

```sh
python3 tests/make_view_fixtures.py /tmp/aster-scroll-example examples/scroll-view build-gfx-asan/runtime/text-fixtures/app
build-gfx-asan/runtime/aster_view_demo --app /tmp/aster-scroll-example/app --backend cairo
build-gfx-asan/runtime/aster_view_demo --app /tmp/aster-scroll-example/app.astp --backend thorvg
```

For instrumented builds, set `ASAN_OPTIONS=symbolize=0` if the local symbolizer
hangs. `--headless --frames 1 --dump /tmp/scroll.argb` produces the 800×480,
native-endian premultiplied ARGB render target. This is a renderer output,
not an operating-system screenshot. Fonts use ZIP STORE; sources use DEFLATE.
