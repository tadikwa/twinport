"""Build src/twinport.ico from the pixel art in src/art.h (standard library only).

Usage: python -I tools/make-icon.py [--preview out.png]
The icon holds 16, 32, 48 and 256 px images, nearest-neighbour scaled from ART_COMPUTER.
--preview writes every ART_* sprite at 4x on a gray background, to review the drawings.
"""
import os
import re
import struct
import sys
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PALETTE = {
    'K': (0, 0, 0), 'W': (255, 255, 255), 'L': (192, 192, 192), 'D': (128, 128, 128),
    'G': (0, 224, 0), 'g': (0, 112, 0), 'Y': (255, 255, 128), 'O': (192, 160, 0),
    'B': (0, 0, 128), 'R': (128, 64, 0),
}


def load_art():
    text = open(os.path.join(ROOT, 'src', 'art.h'), encoding='utf-8').read()
    art = {}
    for name, body in re.findall(r'(ART_\w+)\[16\] = \{(.*?)\};', text, re.S):
        rows = re.findall(r'"([^"]*)"', body)
        assert len(rows) == 16 and all(len(r) == 16 for r in rows), name
        assert all(c == '.' or c in PALETTE for r in rows for c in r), name
        art[name] = rows
    return art


def rgba(rows, scale):
    out = []
    for r in rows:
        line = bytearray()
        for c in r:
            px = bytes((0, 0, 0, 0)) if c == '.' else bytes(PALETTE[c] + (255,))
            line += px * scale
        out += [bytes(line)] * scale
    return out


def png(lines, width, height):
    raw = b''.join(b'\0' + l for l in lines)
    def chunk(t, d):
        return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, 6, 0, 0, 0)) +
            chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b''))


def ico(rows):
    images = []
    for size in (16, 32, 48, 256):
        images.append((size, png(rgba(rows, size // 16), size, size)))
    head = struct.pack('<HHH', 0, 1, len(images))
    offset = 6 + 16 * len(images)
    entries, data = b'', b''
    for size, blob in images:
        entries += struct.pack('<BBBBHHII', size % 256, size % 256, 0, 0, 1, 32, len(blob), offset + len(data))
        data += blob
    return head + entries + data


def preview(art, path):
    scale, pad = 4, 8
    cell = 16 * scale + pad
    width, height = cell * len(art) + pad, cell + pad
    lines = [bytearray(bytes((192, 192, 192, 255)) * width) for _ in range(height)]
    for i, rows in enumerate(art.values()):
        for y, line in enumerate(rgba(rows, scale)):
            for x in range(16 * scale):
                px = line[x * 4:x * 4 + 4]
                if px[3]:
                    ox = (pad + i * cell + x) * 4
                    lines[pad + y][ox:ox + 4] = px
    open(path, 'wb').write(png([bytes(l) for l in lines], width, height))


if __name__ == '__main__':
    art = load_art()
    if len(sys.argv) == 3 and sys.argv[1] == '--preview':
        preview(art, sys.argv[2])
    else:
        out = os.path.join(ROOT, 'src', 'twinport.ico')
        open(out, 'wb').write(ico(art['ART_COMPUTER']))
        print('wrote', out)
