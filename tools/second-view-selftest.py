"""TwinPort second view: checks the shared frame between the runner's layout
(larp-gpu coopview::Header) and the viewer, without the game.

Writes a known 10-bit picture into Local\\TwinPortSecondView as the runner
would, runs `twinport_second_view.exe --snapshot`, and checks the BMP.
Usage: python -I tools/second-view-selftest.py <twinport_second_view.exe> <scratch folder>
"""
import mmap
import os
import struct
import subprocess
import sys

HEADER_BYTES = 4096
PIXEL_BYTES = 64 << 20
MAGIC = 0x31565054  # "TPV1"
R10G10B10A2 = 24


def main(viewer, scratch):
    width, height, pitch = 64, 32, 320  # pitch wider than the row, as D3D12 pads to 256
    shared = mmap.mmap(-1, HEADER_BYTES + PIXEL_BYTES, tagname="Local\\TwinPortSecondView")
    pixels = bytearray(pitch * height)
    for y in range(height):
        for x in range(width):
            r, g, b = x * 16, y * 32, 1023 - x * 16
            struct.pack_into("<I", pixels, y * pitch + x * 4, r | (g << 10) | (b << 20) | (3 << 30))
    # magic, version, sequence, frame, published, width, height, row_pitch, format, written_us (56 bytes)
    header = struct.pack("<IIQQQIIIIQ", MAGIC, 1, 2, 4242, 1, width, height, pitch, R10G10B10A2, 0)
    assert len(header) == 56
    shared[HEADER_BYTES:HEADER_BYTES + len(pixels)] = bytes(pixels)
    shared[0:len(header)] = header
    out = os.path.join(scratch, "second-view-selftest.bmp")
    code = subprocess.run([viewer, "--snapshot", out], timeout=20).returncode
    if code != 0:
        sys.exit(f"viewer exit code {code}")
    data = open(out, "rb").read()
    offset = struct.unpack_from("<I", data, 10)[0]
    w, h = struct.unpack_from("<ii", data, 18)
    if (w, h) != (width, -height):
        sys.exit(f"size {w}x{h}")
    for x, y in [(0, 0), (10, 5), (63, 31)]:
        bgr = data[offset + (y * width + x) * 4: offset + (y * width + x) * 4 + 3]
        want = ((1023 - x * 16) >> 2, (y * 32) >> 2, (x * 16) >> 2)
        if tuple(bgr) != want:
            sys.exit(f"pixel {x},{y}: {tuple(bgr)} != {want}")
    shared.close()
    print("second view self-test: ok (10-bit picture, padded rows, seqlock header)")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
