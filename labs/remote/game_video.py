"""The second player's real view: the runner's shared frame, encoded by NVENC, sent by WebRTC.

The runner (layout "viewer") writes each frame of the second view to
Local\\TwinPortSecondView: a 4096-byte header "TPV1" with a sequence that is
odd while it writes, then the pixels. One thread copies each new frame,
scales it on the CPU (swscale) and encodes it with h264_nvenc. The H.264
packets go to aiortc as they are (RTCRtpSender packs av.Packet without
encoding again).
"""
import asyncio
from fractions import Fraction
import logging
import mmap
import struct
import threading
import time

import av
from aiortc.mediastreams import MediaStreamError, MediaStreamTrack

NAME = "Local\\TwinPortSecondView"
HEADER_BYTES, PIXEL_BYTES = 4096, 64 << 20
MAGIC = 0x31565054  # "TPV1"
# DXGI formats the runner may publish, as FFmpeg pixel formats.
# 103: NV12 scaled on the card, luma rows then interleaved chroma half rows.
FORMATS = {24: "x2bgr10le", 28: "rgba", 29: "rgba", 87: "bgra", 91: "bgra", 103: "nv12"}
CLOCK = 90_000
LOG = logging.getLogger("twinport.video")


def read_header(view):
    magic, version, sequence, frame, _published, width, height, pitch, fmt, written_us = struct.unpack_from(
        "<IIQQQIIIIQ", view, 0)
    return magic, version, sequence, frame, width, height, pitch, fmt, written_us


def copy_frame(view, last_sequence):
    """The newest whole frame (header, pixels), or None while nothing new is there."""
    for _ in range(3):
        magic, version, sequence, frame, width, height, pitch, fmt, written_us = read_header(view)
        if magic != MAGIC or version != 1 or not sequence or sequence & 1 or sequence == last_sequence:
            return None
        if not (1 <= width <= 8192 and 1 <= height <= 8192) or fmt not in FORMATS:
            return None
        nv12 = FORMATS[fmt] == "nv12"
        size = pitch * (height * 3 // 2 if nv12 else height)
        if pitch < (width if nv12 else width * 4) or (nv12 and (width | height) & 1) or size > PIXEL_BYTES or HEADER_BYTES + size > len(view):
            return None
        pixels = view[HEADER_BYTES:HEADER_BYTES + size]
        if struct.unpack_from("<Q", view, 8)[0] == sequence:
            return (sequence, frame, width, height, pitch, FORMATS[fmt], written_us), pixels
    return None


def to_video_frame(info, pixels):
    _sequence, _frame, width, height, pitch, fmt, _written = info
    picture = av.VideoFrame(width, height, fmt)
    # (start, rows, row bytes) of each plane in the shared frame
    planes = [(0, height, width), (pitch * height, height // 2, width)] if fmt == "nv12" else [(0, height, width * 4)]
    for plane, (start, rows, row) in zip(picture.planes, planes):
        data = pixels[start:start + pitch * rows]
        if plane.line_size == pitch:
            plane.update(data[:plane.buffer_size])
        else:  # D3D12 rows are 256-byte aligned; FFmpeg's may differ
            plane.update(b"".join(data[y * pitch:y * pitch + row].ljust(plane.line_size, b"\0") for y in range(rows)))
    return picture


class SecondViewEncoder(threading.Thread):
    """Reads the shared frame and keeps the latest encoded packets for the tracks."""

    def __init__(self, size=(1920, 1080), bitrate=12_000_000, gop=30):
        super().__init__(name="second-view-encoder", daemon=True)
        self.size, self.bitrate, self.gop = size, bitrate, gop
        self.stopped = threading.Event()
        self.listeners = set()  # (loop, asyncio.Queue)
        self.lock = threading.Lock()
        self.codec = None
        self.stats = {"frames": 0, "bytes": 0, "copy_ms": 0.0, "scale_ms": 0.0, "encode_ms": 0.0, "age_ms": 0.0}
        self.start_us = None

    def subscribe(self):
        queue = asyncio.Queue(maxsize=4)
        entry = (asyncio.get_running_loop(), queue)
        with self.lock:
            self.listeners.add(entry)
            self.codec = None  # a new viewer needs a key frame: start the stream again
        return entry

    def unsubscribe(self, entry):
        with self.lock:
            self.listeners.discard(entry)

    def open_codec(self):
        codec = av.CodecContext.create("h264_nvenc", "w")
        codec.width, codec.height = self.size
        codec.pix_fmt = "nv12"
        codec.time_base = Fraction(1, CLOCK)
        codec.bit_rate = self.bitrate
        codec.gop_size = self.gop
        codec.max_b_frames = 0
        codec.options = {"preset": "p1", "tune": "ull", "zerolatency": "1", "rc": "cbr", "profile": "baseline"}
        return codec

    def run(self):
        view = mmap.mmap(-1, HEADER_BYTES + PIXEL_BYTES, tagname=NAME)
        last = 0
        report = time.monotonic() + 5
        while not self.stopped.is_set():
            with self.lock:
                listeners = tuple(self.listeners)
            t0 = time.perf_counter()
            got = copy_frame(view, last) if listeners else None
            if not got:
                time.sleep(.002)
                continue
            info, pixels = got
            last = info[0]
            t1 = time.perf_counter()
            picture = to_video_frame(info, pixels)
            if (picture.width, picture.height) != tuple(self.size) or info[5] != "nv12":
                picture = picture.reformat(width=self.size[0], height=self.size[1], format="nv12")
            t2 = time.perf_counter()
            with self.lock:
                if self.codec is None:
                    self.codec = self.open_codec()
                codec = self.codec
            picture.pts = int(time.monotonic() * CLOCK)
            picture.time_base = Fraction(1, CLOCK)
            packets = codec.encode(picture)
            t3 = time.perf_counter()
            for packet in packets:
                packet.time_base = Fraction(1, CLOCK)
                for loop, queue in listeners:
                    loop.call_soon_threadsafe(self.offer, queue, packet)
            s = self.stats
            s["frames"] += 1
            s["bytes"] += sum(p.size for p in packets)
            s["copy_ms"] += (t1 - t0) * 1000
            s["scale_ms"] += (t2 - t1) * 1000
            s["encode_ms"] += (t3 - t2) * 1000
            if time.monotonic() >= report:
                n = max(1, s["frames"])
                LOG.info("vue P2 %sx%s -> %sx%s, %.1f im/s, %.1f Mbit/s, copie %.1f ms, échelle %.1f ms, NVENC %.1f ms",
                         info[2], info[3], *self.size, n / 5, s["bytes"] * 8 / 5e6,
                         s["copy_ms"] / n, s["scale_ms"] / n, s["encode_ms"] / n)
                self.stats = {k: 0 for k in s}
                report = time.monotonic() + 5
        view.close()

    def offer(self, queue, packet):
        if queue.full():  # the viewer is late: drop what waits and restart on a key frame
            while not queue.empty():
                queue.get_nowait()
            with self.lock:
                self.codec = None
            return
        queue.put_nowait(packet)

    def stop(self):
        self.stopped.set()


class GameVideo(MediaStreamTrack):
    kind = "video"

    def __init__(self, encoder):
        super().__init__()
        self.encoder = encoder
        self.entry = None

    async def recv(self):
        if self.readyState != "live":
            raise MediaStreamError
        if self.entry is None:
            self.entry = self.encoder.subscribe()
        return await self.entry[1].get()

    def stop(self):
        if self.entry:
            self.encoder.unsubscribe(self.entry)
            self.entry = None
        super().stop()
