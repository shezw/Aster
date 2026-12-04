<!-- Aster | A S T E R | 2026-11-16
 @link: https://shezw.com | @author: shezw | @email: hello@shezw.com -->
# Document view example

An early stage-4 HTML/CSS/QuickJS example. Readings are deterministic simulated
data, updated every 250 ms through DOM text and inline CSS. It exercises ordinary
block/inline layout and Flexbox (equal-width cards, bottom-aligned chart bars,
wrapping multilingual footer), local external styles/scripts, themes via custom
properties, rounded boxes and English/Chinese/Arabic text. It has no interactive
controls yet; Escape closes the desktop window.

Build the combined document/graphics configuration, then run:

```sh
cmake --build build-gfx-asan -j 6
ASAN_OPTIONS=symbolize=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=0 \
  build-gfx-asan/runtime/aster_view_demo \
  --app build-gfx-asan/runtime/view-fixtures/app --backend cairo
```

Use `--backend thorvg` to select the other compiled backend, or
`--app build-gfx-asan/runtime/view-fixtures/app.astp` for the equivalent package.
`--frames 120` bounds a desktop test. `--headless --frames 1 --dump out.argb`
renders an 800×480 native-endian premultiplied ARGB frame for automated comparison.

The build fixture copies the pinned fonts from the text tests. The host explicitly
registers their CSS family names; automatic `@font-face` loading is still pending.
Memory output reports the owner heap and separately the external display target
and process RSS. It does not yet establish the final Alpha static/stack budget.

On Linux, a real SDL/X11 window can run under Xvfb for automated display tests.
For leak-sanitizer diagnostics with SDL 2.30+, run an isolated session with
`dbus-run-session -- xvfb-run -a ...` and set `SDL_SHUTDOWN_DBUS_ON_QUIT=1`
for the test process to release libdbus global caches.
This is a diagnostic host setting, not a runtime or production default.
