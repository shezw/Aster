# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Authored hit geometry, independent of Aster's paths and hit implementation."""
import math
from svg_matrix_oracle import compose, expected, scale, translate


def result(x, y, names):
    return dict(x=x, y=y, first=names[0] if names[0] not in ('BODY', 'HTML') else None, all=names)


def inverse_point(matrix, x, y):
    a, b, c, d, e, f = matrix
    det = a*d-b*c
    if det == 0:
        return None
    return ((d*(x-e)-c*(y-f))/det, (a*(y-f)-b*(x-e))/det)


def rectangle(point, box):
    return point is not None and box[0] <= point[0] <= box[0]+box[2] and box[1] <= point[1] <= box[1]+box[3]


def authored(name, x, y):
    """Return a full expected hit row, or None outside this oracle's scope."""
    names = ['svg', 'BODY', 'HTML']
    hit = False
    if name.startswith('policy/'):
        _, policy, visibility, paint = name.split('/')
        radius = math.hypot(x-40, y-40)
        fill, stroke = radius <= 20, 16 <= radius <= 24
        visible = visibility == 'visible'
        painted_fill = 'fill="none"' not in paint
        painted_stroke = 'stroke="none"' not in paint
        # SVG2 15.6: geometry, paint availability and visibility are separate.
        hit = {
            'auto': visible and (fill and painted_fill or stroke and painted_stroke),
            'visiblePainted': visible and (fill and painted_fill or stroke and painted_stroke),
            'none': False,
            'all': fill or stroke,
            'visible': visible and (fill or stroke),
            'painted': fill and painted_fill or stroke and painted_stroke,
            'fill': fill,
            'visibleFill': visible and fill,
            'stroke': stroke,
            'visibleStroke': visible and stroke,
            'bounding-box': rectangle((x, y), [20, 20, 40, 40]),
        }[policy]
    elif name in ('nested-matrix-chain', 'outer-svg-transform'):
        known, matrix = expected(name, 'shape', 'screen')
        assert known
        hit = rectangle(inverse_point(matrix, x, y), [10, 12, 20, 15])
        if name == 'nested-matrix-chain':
            known, viewport = expected(name, 'nested', 'screen')
            assert known
            hit &= rectangle(inverse_point(viewport, x, y), [2, 4, 80, 60])
        else:
            # Root CSS transform is applied around the border-box centre.
            css = compose(translate(60, 50), translate(8, 9), scale(1.5), translate(-60, -50))
            if not rectangle(inverse_point(css, x, y), [0, 0, 120, 100]):
                names = ['BODY', 'HTML']
                hit = False
    elif name == 'singular-ancestor':
        # scale(0,2) projects every descendant point to screen x=0. All
        # authored sample x values are positive, hence none intersects it.
        assert x > 0
    elif name in ('invalid paint reference', 'invalid paint fallback none'):
        # SVG2 13.2: an unresolved paint server without a fallback paints none.
        # Aster uses the resolved actual paint for painted hit policies.
        pass
    elif name == 'HTML rounded clip':
        inside = 20 <= x < 80 and 20 <= y < 80
        cx, cy = (40 if x < 40 else 60), (40 if y < 40 else 60)
        if (x < 40 or x > 60) and (y < 40 or y > 60):
            inside &= math.hypot(x-cx, y-cy) <= 20
        names = ['shape', 'svg', 'wrapper', 'BODY', 'HTML'] if inside else ['BODY', 'HTML']
        return result(x, y, names)
    elif name == 'HTML inert ancestor':
        return result(x, y, ['BODY', 'HTML'])
    else:
        return None
    return result(x, y, (['shape'] if hit else [])+names)


def review(engine, name, native, browser):
    """Accept only the observed difference, with an independent native check.

    Return (classification, reason). A known incomplete feature is never a
    conformance pass. Any new point/value discrepancy still raises an error.
    """
    x, y = native['x'], native['y']
    assert (x, y) == (browser['x'], browser['y'])
    if name == 'HTML scrolling clip' and (x, y) == (45, 45):
        assert native == result(x, y, ['shape', 'svg', 'scroller', 'BODY', 'HTML'])
        assert browser == result(x, y, ['scroller', 'BODY', 'HTML'])
        return 'known-incomplete', 'Aster has no default scrollbar yet; browsers reserve scrollbar space in this scrollport'
    assert engine == 'webkit', (engine, name, native, browser)
    oracle = authored(name, x, y)
    assert oracle is not None and native == oracle, (name, native, oracle)
    if name.startswith('policy/') and (x, y) == (40, 17):
        _, policy, visibility, paint = name.split('/')
        assert policy in ('all', 'stroke') or (visibility == 'visible' and policy in ('visible', 'visibleStroke'))
        assert 'stroke="none"' in paint
        assert browser == result(x, y, ['svg', 'BODY', 'HTML'])
        return 'browser-difference', 'SVG2 15.6 ignores stroke paint for this policy; circle radius23 is within stroke annulus16..24'
    points = {'nested-matrix-chain': (60, 50), 'outer-svg-transform': (5, 5), 'singular-ancestor': (15, 25)}
    if name in points and (x, y) == points[name]:
        alternate = ['shape', 'svg', 'BODY', 'HTML'] if name == 'singular-ancestor' else ['svg', 'BODY', 'HTML']
        assert browser == result(x, y, alternate)
        return 'browser-difference', 'Authored3x3 frame composition and inverse rectangle test; singular scale has no area at positive x'
    if name == 'HTML rounded clip' and (x, y) == (21, 21):
        assert browser == result(x, y, ['shape', 'svg', 'BODY', 'HTML'])
        return 'browser-difference', 'Point(21,21) is sqrt(722) from corner centre(40,40), outside radius20'
    if name == 'invalid paint reference' and (x, y) in ((40, 40), (40, 20)):
        assert browser == result(x, y, ['shape', 'svg', 'BODY', 'HTML'])
        return 'browser-difference', 'Unresolved paint without fallback renders none; Aster and Blink use resolved paint for painted hit testing'
    raise AssertionError(('unreviewed SVG hit difference', engine, name, native, browser))
