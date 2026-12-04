<!-- Aster | A S T E R | 2026-11-16
     @link: https://shezw.com | @author: shezw | @email: hello@shezw.com -->
# Smooth scrolling example

Two multilingual lists scroll with real platform time. The scrollend handlers
then select fixed final positions. No default wheel/touch scrolling is claimed.

```sh
python3 tests/make_view_fixtures.py /tmp/aster-scroll-motion examples/scroll-motion build-custom/runtime/text-fixtures/app
build-custom/runtime/aster_view_demo --app /tmp/aster-scroll-motion/app --backend cairo
build-custom/runtime/aster_view_demo --app /tmp/aster-scroll-motion/app.astp --backend thorvg
```

Escape closes the desktop host. Both graphics backends use the same application.
