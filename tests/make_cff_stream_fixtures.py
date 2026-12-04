# Aster | A S T E R | 2026-11-18
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Original small CFF programs; no font tooling dependency required to build."""
from pathlib import Path
import json
import hashlib
import shutil
import struct
import sys
import zipfile


def integer(n):
    if -107 <= n <= 107:
        return bytes([n + 139])
    if -32768 <= n <= 32767:
        return b'\x1c' + struct.pack('>h', n)
    raise ValueError(n)


def code(*values):
    return b''.join(bytes([v[0]]) if isinstance(v, tuple) else integer(v) for v in values)


def index(items):
    if not items:
        return b'\0\0'
    offsets = [1]
    for item in items:
        offsets.append(offsets[-1] + len(item))
    width = max(1, (offsets[-1].bit_length() + 7) // 8)
    return struct.pack('>HB', len(items), width) + b''.join(n.to_bytes(width, 'big') for n in offsets) + b''.join(items)


def dict_int(n):
    return b'\x1d' + struct.pack('>i', n)


def font(kind):
    # A calls local0 -> global0 -> local1; B terminates from a subroutine;
    # C calls an empty subroutine then resumes its parent.
    locals_ = [code(100, 0, (5,), -107, (29,), (11,)),
               code(-100, 0, (5,), 0, -100, (5,), (11,)),
               code(100, 100, (5,), (14,)), b'']
    globals_ = [code(0, 100, (5,), -106, (10,), (11,))]
    sub = -107
    if kind == 'recursive':
        locals_[0] = code(-107, (10,), (11,))
    elif kind == 'bad-call':
        sub = 107
    glyphs = [code((14,)), code(600, 100, 0, (21,), sub, (10,), (14,)),
              code(600, 100, 0, (21,), -105, (10,), (14,)),
              code(600, 100, 0, (21,), -104, (10,), 100, 100, (5,), (14,))]
    name = index([b'AsterStream']);strings = index([]);global_index = index(globals_)
    # Top DICT uses fixed-size operands, so its size is independent of offsets.
    start = 4 + len(name) + len(index([bytes(23)])) + len(strings) + len(global_index)
    charset = b'\0' + struct.pack('>HHH', 34, 35, 36)  # standard SIDs A, B, C
    chars = index(glyphs);private = dict_int(6) + b'\x13';local_index = bytearray(index(locals_))
    if kind == 'bad-offset':
        local_index[4] = 250  # second offset exceeds this INDEX, though more file bytes follow
    top = dict_int(start) + b'\x0f' + dict_int(start + len(charset)) + b'\x11'
    top += dict_int(len(private)) + dict_int(start + len(charset) + len(chars)) + b'\x12'
    result = b'\x01\x00\x04\x04' + name + index([top]) + strings + global_index + charset + chars + private + local_index
    if kind == 'bad-offset':
        result += bytes(300)
    return result


root = Path(sys.argv[1]);root.mkdir(parents=True, exist_ok=True)
(root/'index.html').write_text('<!doctype html>')
for kind in ('valid', 'recursive', 'bad-call', 'bad-offset'):
    (root/f'{kind}.cff').write_bytes(font(kind))
if len(sys.argv)>2:
    references=json.loads(Path(__file__).with_name('cff_stream_expected.json').read_text())['cases']
    for name in ('AdobeVFPrototype.ac.otf','SourceSansPro-Regular.ac.otf'):
        source=Path(sys.argv[2])/name
        expected=next(c['font_sha256'] for c in references if c['name']==name)
        assert hashlib.sha256(source.read_bytes()).hexdigest()==expected, name
        shutil.copyfile(source,root/name)
with zipfile.ZipFile(root.with_suffix('.astp'), 'w', compression=zipfile.ZIP_STORED) as package:
    for path in sorted(root.iterdir()):
        if path.is_file() and path.name != 'ready':package.write(path, path.name)
(root/'ready').write_text(json.dumps({'cases': 4}) + '\n')
