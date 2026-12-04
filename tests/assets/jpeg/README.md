<!-- Aster | A S T E R | 2026-11-18
@link: https://shezw.com | @author: shezw | @email: hello@shezw.com -->
# JPEG decoder fixtures

Generated 32×24 four-color blocks; no third-party photographs. Baseline/progressive,
4:4:4/4:2:2/4:2:0, grayscale and CMYK files plus independently decoded RGBA references.
`manifest.json` pins every asset. `tools/make_jpeg_test_assets.py` optionally regenerates
with Pillow11.3.0; normal builds use these files and require no Pillow dependency.
EXIF endian/orientation, malformed, large metadata, oversize and archive CRC variants
are constructed deterministically by `tests/make_image_fixtures.py`.

256×256 and800×480 deterministic RGB rasters also supply baseline/progressive
resource measurements. Their JPEGs are pinned; full-size RGBA oracle copies are
unnecessary for these memory scenarios and are not bundled.
