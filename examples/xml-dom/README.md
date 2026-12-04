<!-- Aster | A S T E R | 2026-11-16
@link: https://shezw.com | @author: shezw | @email: hello@shezw.com -->
# XML DOM example

Run with an XML-enabled build:

```sh
./build-document-release/runtime/aster_document --app examples/xml-dom --run-ms 0
python3 tools/pack.py examples/xml-dom /tmp/xml-dom.astp
./build-document-release/runtime/aster_document --app /tmp/xml-dom.astp --run-ms 0
```

The local HTML application parses a namespaced device configuration, updates a
value, imports its subtree into a separate XML document and roundtrips the
serialized result. All APIs operate on Aster's shared DOM. The sample needs no
network. It does not enable SVG rendering, XML page navigation, XPath or XSLT.
