<!-- Aster | A S T E R | 2026-11-16
@link: https://shezw.com | @author: shezw | @email: hello@shezw.com -->
# Feature-query example

```sh
./build-document-release/runtime/aster_document --app examples/feature-queries --run-ms 0
python3 tools/pack.py examples/feature-queries /tmp/feature-queries.astp
./build-document-release/runtime/aster_document --app /tmp/feature-queries.astp --run-ms 0
```

This local application uses the same feature queries in JavaScript and CSS.
It selects Flexbox and a green background when Grid is unavailable. The document
host prints the selected computed values without needing fonts or a display.
The example is not a scrolling, control or full stage-4 acceptance application.
