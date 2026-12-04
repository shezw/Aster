# Aster | A S T E R | 2026-11-25
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Check ICU directly, independently of Aster's UTF-32/line adapter."""
import ctypes as c
import json
from pathlib import Path
import sys

lib = c.CDLL(str(Path(sys.argv[1]).resolve()))
suffix = sys.argv[3] if len(sys.argv) > 3 else ''
def bind(name, result, args):
    fn = getattr(lib, name + suffix)
    fn.restype, fn.argtypes = result, args
    return fn
open_bidi = bind('ubidi_open', c.c_void_p, [])
close_bidi = bind('ubidi_close', None, [c.c_void_p])
set_para = bind('ubidi_setPara', None, [c.c_void_p,c.POINTER(c.c_uint16),c.c_int32,c.c_uint8,c.c_void_p,c.POINTER(c.c_int32)])
get_levels = bind('ubidi_getLevels', c.POINTER(c.c_uint8), [c.c_void_p,c.POINTER(c.c_int32)])
get_base = bind('ubidi_getParaLevel', c.c_uint8, [c.c_void_p])
reorder = bind('ubidi_reorderVisual', None, [c.POINTER(c.c_uint8),c.c_int32,c.POINTER(c.c_int32)])
obj = open_bidi()
failures, count = [], 0
for line_number, line in enumerate(Path(sys.argv[2]).read_text().splitlines(), 1):
    line = line.split('#', 1)[0].strip()
    if not line:
        continue
    chars, direction, base, wanted, order = line.split(';')
    points = [int(v,16) for v in chars.split()]
    expected = [int(v) if v != 'x' else -1 for v in wanted.split()]
    expected_order = [int(v) for v in order.split()]
    units, offsets = [], []
    for cp in points:
        offsets.append(len(units))
        units.extend([cp] if cp <= 0xffff else [0xd800+((cp-0x10000)>>10),0xdc00+((cp-0x10000)&1023)])
    text = (c.c_uint16 * len(units))(*units)
    error = c.c_int32()
    set_para(obj,text,len(units),254 if int(direction)==2 else int(direction),None,c.byref(error))
    values = get_levels(obj,c.byref(error))
    if error.value > 0:
        raise RuntimeError((line_number,error.value))
    levels = [values[i] for i in offsets]
    indices = (c.c_int32 * len(points))()
    reorder((c.c_uint8 * len(points))(*levels),len(points),indices)
    actual_order = [i for i in indices if expected[i] >= 0]
    want_parity = {v&1 for v in expected if v >= 0}
    actual_parity = {v&1 for v in levels}
    equivalent = len(want_parity)==1 and want_parity==actual_parity
    ok = (all(w<0 or w==v for w,v in zip(expected,levels)) or equivalent)
    ok = ok and get_base(obj)==int(base) and actual_order==expected_order
    count += 1
    if not ok:
        failures.append(dict(line=line_number,expected=expected,actual=levels,expected_order=expected_order,actual_order=actual_order))
close_bidi(obj)
print(json.dumps(dict(cases=count,failures=len(failures),details=failures),indent=2))
sys.exit(bool(failures))
