# Aster | A S T E R | 2026-11-17
# @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
"""Generate the dashboard's four original 256x256 RGBA chart illustrations."""
import math, struct, sys, zlib
from pathlib import Path

def chunk(kind, data):
    return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))

def generate(destination):
    destination = Path(destination)
    destination.mkdir(parents=True, exist_ok=True)
    charts = [('temperature', (165, 92, 49), (249, 234, 215)), ('humidity', (48, 113, 154), (220, 239, 245)),
              ('light', (151, 127, 31), (249, 241, 204)), ('power', (43, 118, 81), (220, 238, 224))]
    for index, (name, ink, background) in enumerate(charts):
        rows = bytearray()
        for y in range(256):
            rows.append(0)
            for x in range(256):
                line = 132 + 32 * math.sin(x / 37 + index) + 15 * math.cos(x / 19 + index)
                color = background
                if x % 48 == 16 or y % 48 == 16:
                    color = tuple(round(.15 * a + .85 * b) for a, b in zip(ink, background))
                if 16 <= x < 240 and line < y < 228:
                    color = tuple(round(.28 * a + .72 * b) for a, b in zip(ink, background))
                if 16 <= x < 240 and abs(y - line) < 4:
                    color = ink
                if (x - 198) ** 2 + (y - 52) ** 2 < 17 ** 2:
                    color = ink
                rows.extend((*color, 255))
        png = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', 256, 256, 8, 6, 0, 0, 0))
        (destination / (name + '.png')).write_bytes(png + chunk(b'IDAT', zlib.compress(rows, 9)) + chunk(b'IEND', b''))

if __name__ == '__main__':
    generate(sys.argv[1])
