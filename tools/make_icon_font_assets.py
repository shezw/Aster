# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Regenerate original Aster test fonts with fontTools 4.68.0 (builds need no Python package)."""
from pathlib import Path
import hashlib
import json
import fontTools
from fontTools.ttLib.woff2 import compress
from fontTools.fontBuilder import FontBuilder
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.pens.t2CharStringPen import T2CharStringPen
from fontTools.feaLib.builder import addOpenTypeFeaturesFromString
assert fontTools.__version__ == '4.68.0'
root = Path(__file__).resolve().parent.parent / 'tests/assets/icon-fonts'
root.mkdir(parents=True, exist_ok=True)
# Coordinates use a 1000-unit em, with y positive above the baseline. Both
# font outlines and the SVG reference derive from these explicitly stored polygons.
polygons = {
    '.notdef': [[(100, 0), (100, 700), (800, 700), (800, 0)],
                [(200, 100), (700, 100), (700, 600), (200, 600)]],
    'space': [],
    'home': [[(100, 300), (500, 750), (900, 300), (800, 300), (800, 0),
              (570, 0), (570, 230), (430, 230), (430, 0), (200, 0), (200, 300)]],
    'check': [[(100, 300), (220, 420), (400, 240), (780, 700), (900, 580), (400, 0)]],
    'arrow': [[(100, 270), (600, 270), (430, 100), (550, 0), (950, 350),
               (550, 700), (430, 600), (600, 430), (100, 430)]],
}
for char in 'home':
    polygons[char] = [[(50, 0), (50, 500), (250, 500), (250, 0)]]
glyphs = list(polygons)
advances = {name: 1000 if name not in 'home' and name != 'space' else 300 for name in glyphs}
advances['home'] = 1000
cmap = {32: 'space', 0xE000: 'home', 0xE001: 'check', 0xE002: 'arrow'}
cmap.update({ord(char): char for char in 'home'})
files = []
for extension in ('ttf', 'otf'):
    ttf = extension == 'ttf'
    family = 'Aster Icons ' + extension.upper()
    psname = 'AsterIcons' + extension.upper() + '-Regular'
    builder = FontBuilder(1000, isTTF=ttf)
    builder.font.recalcTimestamp = False
    builder.setupGlyphOrder(glyphs)
    builder.setupCharacterMap(cmap)
    outlines = {}
    for name, contours in polygons.items():
        pen = TTGlyphPen(None) if ttf else T2CharStringPen(advances[name], None)
        for contour in contours:
            pen.moveTo(contour[0])
            for point in contour[1:]:
                pen.lineTo(point)
            pen.closePath()
        outlines[name] = pen.glyph() if ttf else pen.getCharString()
    if ttf:
        builder.setupGlyf(outlines)
    else:
        builder.setupCFF(psname, {'FullName': family + ' Regular', 'FamilyName': family,
                                 'Weight': 'Regular'}, outlines, {})
    builder.setupHorizontalMetrics({name: (advances[name], min((x for c in polygons[name] for x, _ in c), default=0)) for name in glyphs})
    builder.setupHorizontalHeader(ascent=800, descent=-200, lineGap=0)
    builder.setupNameTable({'familyName': family, 'styleName': 'Regular', 'fullName': family + ' Regular',
                           'psName': psname, 'uniqueFontIdentifier': psname + ':1.0', 'version': 'Version 1.0',
                           'copyright': 'Original Aster test fixture, shezw, 2026', 'licenseDescription': 'MIT'})
    builder.setupOS2(sTypoAscender=800, sTypoDescender=-200, sTypoLineGap=0,
                    usWinAscent=800, usWinDescent=200, sxHeight=500, sCapHeight=700)
    builder.setupPost()
    addOpenTypeFeaturesFromString(builder.font, 'feature liga { sub h o m e by home; } liga;')
    builder.font['head'].created = builder.font['head'].modified = 2082844800
    file = root / ('AsterIcons.' + extension)
    builder.save(file)
    files.append({'name': file.name, 'bytes': file.stat().st_size, 'sha256': hashlib.sha256(file.read_bytes()).hexdigest()})
for extension in ('otf', 'ttf'):
    file = root / ('AsterIcons-' + extension + '.woff2')
    compress(root / ('AsterIcons.' + extension), file)
    files.append({'name': file.name, 'bytes': file.stat().st_size, 'sha256': hashlib.sha256(file.read_bytes()).hexdigest()})
(root / 'manifest.json').write_text(json.dumps({'generator': 'fontTools 4.68.0', 'license': 'MIT',
    'codepoints': {hex(k): v for k,v in cmap.items()}, 'glyph_order': glyphs,
    'units_per_em': 1000, 'ascent': 800, 'descent': 200, 'advances': advances,
    'polygons': polygons, 'ligature': {'text': 'home', 'glyph': 'home'}, 'files': files}, indent=2) + '\n')
