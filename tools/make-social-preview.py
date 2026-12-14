"""Draw the 1280x640 GitHub social preview in the app's style (rain, block title, grid).

Original art only: no font file, no game image. Same seed = same PNG.
Usage: python tools/make-social-preview.py OUT.png [--title T] [--subtitle S] [--footer F] [--punk]
--punk adds the red accent of the launcher: two bolts beside the title and a red frame on the footer.
"""

import argparse
import random
from PIL import Image, ImageDraw

W, H = 1280, 640
GLYPHS = {  # 5x7, rows top to bottom
    "A": "01110100011000111111100011000110001", "B": "11110100011000111110100011000111110",
    "C": "01110100011000010000100001000101110", "D": "11110100011000110001100011000111110",
    "E": "11111100001000011110100001000011111", "F": "11111100001000011110100001000010000",
    "G": "01110100011000010111100011000101111", "H": "10001100011000111111100011000110001",
    "I": "01110001000010000100001000010001110", "J": "00111000100001000010000101001001100",
    "K": "10001100101010011000101001001010001", "L": "10000100001000010000100001000011111",
    "M": "10001110111010110101100011000110001", "N": "10001100011100110101100111000110001",
    "O": "01110100011000110001100011000101110", "P": "11110100011000111110100001000010000",
    "Q": "01110100011000110001101011001001101", "R": "11110100011000111110101001001010001",
    "S": "01111100001000001110000010000111110", "T": "11111001000010000100001000010000100",
    "U": "10001100011000110001100011000101110", "V": "10001100011000110001100010101000100",
    "W": "10001100011000110101101011010101010", "X": "10001100010101000100010101000110001",
    "Y": "10001100010101000100001000010000100", "Z": "11111000010001000100010001000011111",
    "0": "01110100011001110101110011000101110", "1": "00100011000010000100001000010001110",
    "2": "01110100010000100010001000100011111", "8": "01110100011000101110100011000101110",
    "9": "01110100011000101111000010001001100", "-": "00000000000000001110000000000000000",
    ".": "00000000000000000000000000000001100", "/": "00001000010001000100010001000010000",
    " ": "0" * 35,
}


BOLT = ["   XXXXX", "  XXXXX ", "  XXXX  ", " XXXX   ", " XXXXXXX", "   XXXX ",
        "  XXXX  ", "  XXX   ", " XXX    ", " XX     ", "XX      ", "X       "]  # same as the launcher


def bolt(d, x, y, scale, mirror):
    for shade, (dx, color) in enumerate(((scale // 3, (88, 0, 0)), (0, (208, 24, 24)))):
        for r, row in enumerate(BOLT):
            for c in range(8):
                if row[7 - c if mirror else c] == "X":
                    px, py = x + c * scale + dx, y + r * scale + dx
                    d.rectangle([px, py, px + scale - 1, py + scale - 1], fill=color)


def text_width(s, block):
    return len(s) * 6 * block - block


def block_text(d, s, y, block, color, shade=None):
    x0 = (W - text_width(s, block)) // 2
    for n, ch in enumerate(s.upper()):
        g = GLYPHS[ch]
        for i, bit in enumerate(g):
            if bit == "1":
                x, yy = x0 + n * 6 * block + (i % 5) * block, y + (i // 5) * block
                if shade:
                    d.rectangle([x + 2, yy + 2, x + block + 1, yy + block + 1], fill=shade)
                d.rectangle([x, yy, x + block - 1, yy + block - 1], fill=color)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("out")
    p.add_argument("--title", default="TWINPORT")
    p.add_argument("--subtitle", default="LOCAL CO-OP KIT")
    p.add_argument("--footer", default="TWO CONTROLLERS. ONE WORLD.")
    p.add_argument("--block", type=int, default=22, help="title block size")
    p.add_argument("--sub-block", type=int, default=7, help="subtitle block size")
    p.add_argument("--punk", action="store_true")
    a = p.parse_args()
    for s in (a.title, a.subtitle, a.footer):
        missing = set(s.upper()) - GLYPHS.keys()
        assert not missing, f"no glyph for {missing}"
    rnd = random.Random(98)
    img = Image.new("RGB", (W, H), (0, 0, 0))
    d = ImageDraw.Draw(img)
    horizon = 440
    for x in range(8, W, 14):  # rain: 3x5 cells drawn at 2x
        head, length = rnd.randrange(-5, 40), rnd.randrange(5, 16)
        for i in range(length):
            row = head - i
            y = row * 12
            if row < 0 or y >= horizon - 10:
                continue
            level = max(30, 150 - i * 130 // length)
            c = (150, 230, 150) if i == 0 else (0, level, 0)
            bits = rnd.getrandbits(15) | 0x12
            for k in range(15):
                if bits >> k & 1:
                    px, py = x + (k % 3) * 2, y + (k // 3) * 2
                    d.rectangle([px, py, px + 1, py + 1], fill=c)
    cx = W // 2
    for i in range(10):  # grid
        y = horizon + i * i * (H - horizon) // 64
        if y < H:
            d.line([0, y, W, y], fill=(0, 90 + i * 16, 0))
    for k in range(-24, 25):
        d.line([cx + k * 14, horizon, cx + k * 140, H + 90], fill=(0, 150, 0))
    d.line([0, horizon, W, horizon], fill=(0, 210, 0), width=2)
    block_text(d, a.title, 150, a.block, (96, 255, 96), (0, 90, 0))
    if a.punk:
        tw, scale = text_width(a.title, a.block), a.block * 2 // 5
        top = 150 + (7 * a.block - 12 * scale) // 2
        bolt(d, cx - tw // 2 - 11 * scale, top, scale, False)
        bolt(d, cx + tw // 2 + 3 * scale, top, scale, True)
    sub_y = 150 + 7 * a.block + 40
    block_text(d, a.subtitle, sub_y, a.sub_block, (200, 255, 200))
    sw = text_width(a.subtitle, a.sub_block)
    for x0 in (cx - sw // 2 - 110, cx + sw // 2 + 30):
        line_y = sub_y + 3 * a.sub_block
        d.rectangle([x0, line_y + 1, x0 + 80, line_y + 6], fill=(160, 255, 160))
    fw = text_width(a.footer, 4)
    frame = (208, 24, 24) if a.punk else (0, 200, 0)
    d.rectangle([cx - fw // 2 - 24, 520, cx + fw // 2 + 24, 580], fill=(0, 0, 0), outline=frame, width=2)
    block_text(d, a.footer, 536, 4, (120, 255, 120))
    img.save(a.out, optimize=True)


if __name__ == "__main__":
    main()
