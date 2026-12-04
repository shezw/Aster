<!-- Aster | A S T E R | 2026-11-18
@link: https://shezw.com | @author: shezw | @email: hello@shezw.com -->
# PNG / JPEG demo

Displays baseline/progressive JPEG, 4:2:0, grayscale, EXIF orientation and PNG together.
The button switches an existing image; the startup check verifies natural dimensions
and deliberate GIF rejection. Both rendering backends use the same decoded bitmap.

```sh
cmake --build build-alpha --target aster_view_demo
./build-alpha/runtime/aster_view_demo --app build-alpha/runtime/image-formats-fixtures/app --backend cairo
./build-alpha/runtime/aster_view_demo --app build-alpha/runtime/image-formats-fixtures/app.astp --backend thorvg
python3 tests/jpeg_view.py build-alpha/runtime/aster_view_demo build-alpha/runtime/image-formats-fixtures
```

The build assembles pinned JPEG samples, existing PNGs and font assets into directory
and package fixtures. No network is needed by the demo. This small example's8MiB heap
budget does not prove the complete Alpha application's RAM acceptance.
