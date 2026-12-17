"""Tiny deterministic VP8 source. Draws directly into software YUV planes."""
import asyncio
from fractions import Fraction
import time

from aiortc import VideoStreamTrack
from aiortc.mediastreams import MediaStreamError
from av import VideoFrame

WIDTH, HEIGHT, FPS = 160, 90, 5
CLOCK = 90_000
SEAT_COLORS = {2: (78, 162, 85), 3: (133, 95, 169), 4: (196, 60, 142)}
GLYPHS = {
    "P": ("11110", "10001", "10001", "11110", "10000", "10000", "10000"),
    "2": ("11110", "00001", "00001", "01110", "10000", "10000", "11111"),
    "3": ("11110", "00001", "00001", "01110", "00001", "00001", "11110"),
    "4": ("10010", "10010", "10010", "11111", "00010", "00010", "00010"),
}


class SeatVideo(VideoStreamTrack):
    def __init__(self, seat):
        super().__init__()
        self.seat = seat
        self.started = None
        self.frame_number = 0

    async def recv(self):
        if self.readyState != "live":
            raise MediaStreamError
        now = time.monotonic()
        if self.started is None:
            self.started = now
        index = max(self.frame_number, int((now - self.started) * FPS))
        await asyncio.sleep(max(0, self.started + index / FPS - now))
        if self.readyState != "live":
            raise MediaStreamError
        self.frame_number = index + 1
        frame = VideoFrame(WIDTH, HEIGHT, "yuv420p")
        luma, u, v = SEAT_COLORS[self.seat]
        plane = frame.planes[0]
        stride = plane.line_size
        pixels = bytearray([luma]) * plane.buffer_size

        for offset, char in ((43, "P"), (83, str(self.seat))):
            for row, pattern in enumerate(GLYPHS[char]):
                for col, bit in enumerate(pattern):
                    if bit == "1":
                        for dy in range(5):
                            start = (24 + row * 5 + dy) * stride + offset + col * 5
                            pixels[start:start + 5] = bytes([239 if luma < 160 else 18]) * 5
        for y in range(74, 81):
            start = y * stride + 10 + (index * 5) % 121
            pixels[start:start + 16] = bytes([239 if luma < 160 else 18]) * 16
        plane.update(pixels)
        for chroma, value in zip(frame.planes[1:], (u, v)):
            chroma.update(bytes([value]) * chroma.buffer_size)
        frame.pts = index * (CLOCK // FPS)
        frame.time_base = Fraction(1, CLOCK)
        self.sent_at = time.monotonic()
        return frame
