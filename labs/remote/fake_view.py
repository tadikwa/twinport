"""Stand-in for the runner's second view, to test host and client without the game.

Writes moving bars to Local\\TwinPortSecondView in the runner's layout (TPV1
header, sequence odd while writing, DXGI format 87 = BGRA) at about 30 frames/s.
Usage: python fake_view.py [WIDTHxHEIGHT] [seconds]
"""
import mmap
import struct
import sys
import time

from game_video import HEADER_BYTES, MAGIC, NAME, PIXEL_BYTES


def main():
    width, height = map(int, (sys.argv[1] if len(sys.argv) > 1 else "1920x1080").split("x"))
    seconds = float(sys.argv[2]) if len(sys.argv) > 2 else 60
    pitch = (width * 4 + 255) // 256 * 256  # D3D12 row alignment, like the runner
    view = mmap.mmap(-1, HEADER_BYTES + PIXEL_BYTES, tagname=NAME)
    start = time.monotonic()
    sequence = frame = 0
    while time.monotonic() - start < seconds:
        shift = (frame * 8) % width
        line = b"".join(bytes(((x + shift) % 256, (x * 2) % 256, 255 - (x + shift) % 256, 255))
                        for x in range(0, width))
        line = line.ljust(pitch, b"\0")
        sequence += 1
        struct.pack_into("<Q", view, 8, sequence)  # odd: writing
        view[HEADER_BYTES:HEADER_BYTES + pitch * height] = line * height
        struct.pack_into("<IIQQQIIIIQ", view, 0, MAGIC, 1, sequence, frame, frame, width, height, pitch, 87,
                         int((time.monotonic() - start) * 1e6))
        sequence += 1
        struct.pack_into("<Q", view, 8, sequence)  # even: whole
        frame += 1
        time.sleep(max(0, start + frame / 30 - time.monotonic()))
    view.close()


if __name__ == "__main__":
    main()
