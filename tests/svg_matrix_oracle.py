# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Independent affine calculations for the explicit SVG interaction fixtures.

No production geometry imports: matrices follow authored coordinate frames,
with rectangle extrema calculated from four transformed corners.
"""
import math

I = [1, 0, 0, 1, 0, 0]

def translate(x, y):
    return [1, 0, 0, 1, x, y]

def scale(x, y=None):
    return [x, 0, 0, x if y is None else y, 0, 0]

def rotate(degrees):
    c, s = math.cos(math.radians(degrees)), math.sin(math.radians(degrees))
    return [c, s, -s, c, 0, 0]

def compose(*matrices):
    # Explicit 3x3 multiplication avoids depending on Aster's six-slot code.
    result = [[1, 0, 0], [0, 1, 0], [0, 0, 1]]
    for a, b, c, d, e, f in matrices:
        rhs = [[a, c, e], [b, d, f], [0, 0, 1]]
        result = [[sum(result[i][k]*rhs[k][j] for k in range(3)) for j in range(3)] for i in range(3)]
    return [result[0][0], result[1][0], result[0][1], result[1][1], result[0][2], result[1][2]]

def rectangle(matrix, box):
    a, b, c, d, e, f = matrix
    x, y, w, h = box
    points = [(a*u+c*v+e, b*u+d*v+f) for u in (x, x+w) for v in (y, y+h)]
    left, top = min(p[0] for p in points), min(p[1] for p in points)
    return [left, top, max(p[0] for p in points)-left, max(p[1] for p in points)-top]

def expected(case, node, field):
    rows = {}
    if case == 'outer-css-transform':
        viewbox = scale(2)
        # Content origin=(17,10); root CSS origin=(34,37) in layout space.
        screen = compose(translate(9, 11), scale(1.2), translate(34, 37), translate(5, 6),
                         rotate(15), translate(-34, -37), translate(17, 10), viewbox)
        for name in ('svg', 'shape'):
            rows[name, 'ctm'], rows[name, 'screen'] = viewbox, screen
    elif case == 'nested-matrix-chain':
        outer, parent = scale(2), translate(3, 7)
        nested = compose(rotate(10), translate(10, 5), scale(.5), translate(-2, -4))
        group, shape = translate(7, 9), scale(1.5, .75)
        for name, ctm, screen in (
            ('svg', outer, outer),
            ('nested', compose(outer, parent, nested), compose(outer, parent, nested)),
            ('group', compose(nested, group), compose(outer, parent, nested, group)),
            ('shape', compose(nested, group, shape), compose(outer, parent, nested, group, shape)),
        ):
            rows[name, 'ctm'], rows[name, 'screen'] = ctm, screen
        local = [10, 12, 20, 15]
        boxes = {'shape': local, 'group': rectangle(shape, local),
                 'nested': rectangle(compose(group, shape), local),
                 'svg': rectangle(compose(parent, nested, group, shape), local)}
        for name, box in boxes.items():
            rows[name, 'bbox'] = box
            client = [0, 0, 120, 100] if name == 'svg' else rectangle(rows['shape', 'screen'], local)
            rows[name, 'rect'], rows[name, 'rects'] = client, [client]
    elif case == 'outer-svg-transform':
        viewbox = compose(scale(2), translate(-5, -10))
        css = compose(translate(60, 50), translate(8, 9), scale(1.5), translate(-60, -50))
        screen = compose(css, viewbox)
        for name in ('svg', 'shape'):
            rows[name, 'ctm'], rows[name, 'screen'] = viewbox, screen
            box = rectangle(css, [0, 0, 120, 100]) if name == 'svg' else rectangle(screen, [10, 12, 20, 15])
            rows[name, 'rect'], rows[name, 'rects'] = box, [box]
    elif case == 'hidden-transformed' and node == 'group' and field == 'bbox':
        rows[node, field] = rectangle(rotate(15), [10, 12, 20, 15])
    key = node, field
    return (True, rows[key]) if key in rows else (False, None)
