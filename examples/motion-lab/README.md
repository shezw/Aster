<!-- Aster | A S T E R | 2026-11-17
@link: https://shezw.com | @author: shezw | @email: hello@shezw.com -->
# Motion lab

Build `aster_view_demo`, then run from the Aster repository:

```sh
build-custom/runtime/aster_view_demo --app build-custom/runtime/motion-fixtures/app --backend cairo
build-custom/runtime/aster_view_demo --app build-custom/runtime/motion-fixtures/app.astp --backend thorvg
```

Move/reverse interrupts a running transition. Change theme animates text,
background and border colors. Fade adjusts group opacity. The moving card remains
clickable. Run sequence performs timed interruptions; event names and elapsed
times appear below the scene. The same local files are packaged with STORE fonts
and DEFLATE HTML/CSS/JS. No network is used.

Keyframe animations are not yet enabled. Frame rates from this desktop demo are
not MCU performance claims.
