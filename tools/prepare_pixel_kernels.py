# Aster | A S T E R | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Select unchanged kernels from verified upstream sources without Python on target."""
from pathlib import Path
import sys

pillow, cairo, output = map(Path, sys.argv[1:])
output.mkdir(parents=True, exist_ok=True)
imaging = pillow / "src/libImaging"
license_text = "/*\n" + (pillow / "LICENSE").read_text() + "\n*/\n"

def save(name, text):
    path = output / name
    if not path.exists() or path.read_text() != text:
        path.write_text(text)

def section(source, start, end):
    first = source.index(start)
    return source[first:source.index(end, first + len(start))]

def function(source, start):
    return section(source, start, "\n}\n") + "\n}\n"

box = (imaging / "BoxBlur.c").read_text()
reduce = (imaging / "Reduce.c").read_text()
save("box.inc", license_text + section(box, "typedef UINT8 pixel[4];", "Imaging\nImagingHorizontalBoxBlur("))
utils = (imaging / "ImagingUtils.h").read_text()
save("reduce.inc", license_text + section(utils, "#ifdef WORDS_BIGENDIAN", "#define SHIFTFORDIV255") +
     function(reduce, "UINT32\ndivision_UINT32(") + function(reduce, "void\nImagingReduceNxN("))
convert = (imaging / "Convert.c").read_text()
unpack = (imaging / "Unpack.c").read_text()
save("cmyk.inc", license_text + "static " + function(convert, "void\ncmyk2rgb(") +
     function(unpack, "static void\nunpackCMYKI("))
png = (cairo / "src/cairo-png.c").read_text()
save("cairo_rows.inc", png[:png.index("#include")] + "\n" +
     function(png, "static void\nunpremultiply_data (") +
     function(png, "static inline int\nmultiply_alpha (") +
     function(png, "static void\npremultiply_data (") +
     function(png, "static void\nconvert_bytes_to_data ("))

spline = (cairo / "src/cairo-spline.c").read_text()
# Retain each complete upstream copyright and license block, including the
# second comment following the mode/prologue comment in Cairo source files.
def notice(source):
    return source[:source.index("#include")]

save("cairo_bounds.inc", notice(spline) +
     "static " + function(spline, "cairo_status_t\n_cairo_spline_bound ("))
edge = (cairo / "src/cairo-path-in-fill.c").read_text()
save("cairo_geometry.inc", notice(spline) +
     function(spline, "static void\n_de_casteljau (") +
     function(spline, "static double\n_cairo_spline_error_squared (") +
     notice(edge) + function(edge, "static void\n_cairo_in_fill_add_edge ("))

dash = (cairo / "src/cairo-stroke-dash.c").read_text()
dash_header = (cairo / "src/cairo-stroke-dash-private.h").read_text()
save("cairo_dash.inc", notice(dash) +
     section(dash_header, "typedef struct _cairo_stroker_dash", "cairo_private void") +
     "static " + function(dash, "void\n_cairo_stroker_dash_start (") +
     "static " + function(dash, "void\n_cairo_stroker_dash_step ("))
