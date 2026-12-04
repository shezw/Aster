# Aster | A S T E R | 2026-11-19
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Independent XYZ-based reference for explicit missing-component witnesses.

Inputs below are the endpoints required by Color4's analogous-component rules,
not a second implementation of Aster's source-space/missing-mask conversion.
Matrices: https://drafts.csswg.org/css-color-4/#color-conversion-code
"""
import math

def multiply(matrix, values):
    return [sum(a*b for a,b in zip(row, values)) for row in matrix]

def to_lab(rgb):
    linear = [v/12.92 if v <= .04045 else ((v+.055)/1.055)**2.4 for v in rgb]
    xyz = multiply([
        [.4123907992659595, .357584339383878, .1804807884018343],
        [.2126390058715104, .715168678767756, .0721923153607337],
        [.0193308187155919, .119194779794626, .950532152249661]], linear)
    lms = multiply([
        [.819022437996703, .3619062600528904, -.1288737815209879],
        [.0329836539323885, .9292868615863434, .0361446663506424],
        [.0481771893596242, .2642395317527308, .6335478284694309]], xyz)
    return multiply([
        [.2104542553, .793617785, -.0040720468],
        [1.9779984951, -2.428592205, .4505937099],
        [.0259040371, .7827717662, -.808675766]],
        [math.copysign(abs(v)**(1/3), v) for v in lms])

def to_rgb(lab):
    lms = multiply([[1, .3963377774, .2158037573],
                    [1, -.1055613458, -.0638541728],
                    [1, -.0894841775, -1.291485548]], lab)
    xyz = multiply([
        [1.2268798733741557, -.5578149965554813, .2813910501772158],
        [-.0405757626243137, 1.1122868293970594, -.071711066661517],
        [-.0763729497467214, -.4214933239627914, 1.5869240244272422]], [v**3 for v in lms])
    linear = multiply([
        [3.2409699419045226, -1.537383177570094, -.4986107602930034],
        [-.9692436362808796, 1.8759675015077202, .0415550574071756],
        [.0556300796969937, -.2039769588889765, 1.0569715142428786]], xyz)
    return [12.92*v if v <= .0031308 else 1.055*v**(1/2.4)-.055
            for v in [max(0, min(1, x)) for x in linear]]

BLUE = to_lab([0, 0, 1])
GRAY = to_lab([.5, .5, .5])
RED = to_lab([1, 0, 0])
BLACK = [0, 0, 0]
BORROW_LIGHTNESS = [BLUE[0], 0, 0]
BORROW_OPPONENTS = [GRAY[0], BLUE[1], BLUE[2]]
CASES = {
    'hsl-lightness-none': (BORROW_LIGHTNESS, BLUE, 1),
    'hsl-pair-none': (BORROW_OPPONENTS, BLUE, 1),
    'hsl-pair-reverse': (BLUE, BORROW_OPPONENTS, 1),
    'hsl-both-lightness-none': (BLACK, BLACK, 1),
    'hsl-pair-alpha-none': (BORROW_OPPONENTS, BLUE, .5),
    'hwb-both-color-none': (BLACK, BLACK, 1),
    'rgb-both-color-none': (BLACK, BLACK, 1),
    'hwb-both-alpha-none': (BLACK, BLACK, 0),
}
# Observed older WebKit conversion keeps individual L/alpha but loses sets.
WEBKIT = {**CASES, 'hsl-pair-none': (GRAY, BLUE, 1),
          'hsl-pair-reverse': (BLUE, GRAY, 1),
          'hsl-pair-alpha-none': (GRAY, BLUE, .5),
          'hwb-both-color-none': (RED, RED, 1)}

def white_rgb(name, fraction, webkit=False):
    start, end, alpha = (WEBKIT if webkit else CASES)[name]
    rgb = to_rgb([a+(b-a)*fraction for a,b in zip(start, end)])
    return [255*(v*alpha+1-alpha) for v in rgb]
