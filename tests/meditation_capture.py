# Aster | Meditation console and submitted-frame verification | 2026-11-26
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Decode two independently captured PNGs and compare the final framebuffer."""
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import zlib


def png(path):
    data = path.read_bytes()
    assert data.startswith(b'\x89PNG\r\n\x1a\n')
    pos, compressed = 8, bytearray()
    while pos < len(data):
        size, = struct.unpack_from('>I', data, pos)
        kind = data[pos + 4:pos + 8]
        chunk = data[pos + 8:pos + 8 + size]
        assert zlib.crc32(kind + chunk) == struct.unpack_from('>I', data, pos + 8 + size)[0]
        pos += 12 + size
        if kind == b'IHDR':
            assert struct.unpack('>IIBBBBB', chunk) == (83, 47, 8, 6, 0, 0, 0)
        elif kind == b'IDAT':
            compressed.extend(chunk)
        elif kind == b'IEND':
            assert pos == len(data)
            break
    scan = zlib.decompress(compressed)
    stride = 83 * 4 + 1
    assert len(scan) == 47 * stride and all(scan[y*stride] == 0 for y in range(47))
    return b''.join(scan[y*stride+1:(y+1)*stride] for y in range(47))


def main(binary, backend):
    with tempfile.TemporaryDirectory() as name:
        root = Path(name)
        frame = root / 'target.argb'
        commands = """document.body.style.cssText='margin:0;background:#1268ae'
let path='first frame.png'
aster.capture({path})
aster.capture({path:13})
aster.capture({path:'missing/fail.png'})
aster.capture((Promise.resolve().then(()=>{document.body.style.background='#de5b28'}), {path:'second.png'}))
.exit
"""
        env = {**os.environ, 'SDL_VIDEODRIVER': 'meditation-no-video-driver'}
        env.pop('DISPLAY', None)
        env.pop('WAYLAND_DISPLAY', None)
        result = subprocess.run([binary, '--console', '--backend', backend, '--viewport', '83x47',
                                 '--dump', str(frame)], cwd=name, input=commands,
                                env=env, text=True, capture_output=True, timeout=20, check=True)
        assert 'video=meditation' in result.stdout and result.stdout.count('Captured 83x47') == 2, result
        assert 'nonempty string path' in result.stderr and 'missing/fail.png' in result.stderr, result
        first = png(root/'first frame.png')
        second = png(root/'second.png')
        assert first == bytes.fromhex('1268aeff')*(83*47)
        assert second == bytes.fromhex('de5b28ff')*(83*47)
        expected = (0xffde5b28).to_bytes(4, sys.byteorder)*(83*47)
        assert frame.read_bytes() == expected
        assert sorted(p.name for p in root.iterdir()) == ['first frame.png','second.png','target.argb']
        print(f'{backend}: two 83x47 RGBA frames matched every pixel')


if __name__ == '__main__':
    main(str(Path(sys.argv[1]).resolve()), sys.argv[2])
