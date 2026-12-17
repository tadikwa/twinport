"""The second player's real view: the runner's shared frame, encoded by NVENC, sent by WebRTC.

The runner (layout "viewer") writes each frame of the second view to
Local\\TwinPortSecondView: a 4096-byte header "TPV1" with a sequence that is
odd while it writes, then the pixels. One thread copies each new frame,
scales it on the CPU (swscale) and encodes it with h264_nvenc. The H.264
packets go to aiortc as they are (RTCRtpSender packs av.Packet without
encoding again).

R5: where the runner encodes the view itself (NVENC on its D3D12 device), it
writes H.264 access units to Local\\TwinPortSecondViewH264 ("TPH1", a ring
of 8 units) and nothing to the shared frame; they are sent as they are.
"""
import asyncio
from fractions import Fraction
import logging
import mmap
import os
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
DUMP = os.environ.get("TWINPORT_HOST_DUMP")  # path prefix: <prefix>.h264 and <prefix>.txt

RING_NAME = "Local\\TwinPortSecondViewH264"
RING_MAGIC = 0x31485054  # "TPH1"
RING_HEADER, RING_UNITS, UNIT_BYTES, UNIT_HEAD = 4096, 8, 1 << 20, 64


class H264Ring:
    """The runner's H.264 units, in order. next() gives (bytes, key, frame), None for nothing new, LOST for a gap."""
    LOST = "lost"

    def __init__(self, view):
        self.view = view
        self.expected = 0
        self.seen, self.seen_at = 0, 0.0

    def live(self):
        """Units still arriving. False after 1 s without one: the runner's encoder halted or fell back
        to the shared frame (R4), which is then read instead of waiting on a ring that no longer moves."""
        magic, version, written = struct.unpack_from("<IIQ", self.view, 0)
        if magic != RING_MAGIC or version != 1 or not written:
            return False
        now = time.monotonic()
        if written != self.seen:
            self.seen, self.seen_at = written, now
        return now - self.seen_at < 1.0

    def ask_key(self):
        asked = struct.unpack_from("<I", self.view, 16)[0]
        struct.pack_into("<I", self.view, 16, (asked + 1) & 0xFFFFFFFF)

    def next(self):
        written = struct.unpack_from("<Q", self.view, 8)[0]
        n = self.expected
        if not n or written - n >= RING_UNITS - 1:  # first read, or left behind: from the newest on
            self.expected = written + 1
            return self.LOST if n else None
        if written < n:
            return None
        at = RING_HEADER + (n - 1) % RING_UNITS * UNIT_BYTES
        number, length, key, frame, _written_us = struct.unpack_from("<QIIQQ", self.view, at)
        if number != n or length > UNIT_BYTES - UNIT_HEAD:
            self.expected = written + 1
            return self.LOST
        data = bytes(self.view[at + UNIT_HEAD:at + UNIT_HEAD + length])
        if struct.unpack_from("<Q", self.view, at)[0] != n:  # written over while copied
            self.expected = written + 1
            return self.LOST
        self.expected = n + 1
        return data, bool(key), frame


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
        self.ring = None
        self.need_key = True  # passthrough: drop units until a key frame
        self.encoder = "h264_nvenc"
        self.failures = 0  # in a row; the stream starts again after each one
        self.waiting = set()  # queues that take nothing before a key frame (new, or emptied when late)

    def subscribe(self):
        queue = asyncio.Queue(maxsize=4)
        entry = (asyncio.get_running_loop(), queue)
        self.waiting.add(queue)
        with self.lock:
            self.listeners.add(entry)
            self.restart()  # a new viewer needs a key frame
        return entry

    def unsubscribe(self, entry):
        with self.lock:
            self.listeners.discard(entry)
        self.waiting.discard(entry[1])

    def open_codec(self):
        codec = av.CodecContext.create(self.encoder, "w")
        codec.width, codec.height = self.size
        codec.pix_fmt = "nv12"
        codec.time_base = Fraction(1, CLOCK)
        codec.bit_rate = self.bitrate
        codec.gop_size = self.gop
        codec.max_b_frames = 0
        if self.encoder == "h264_nvenc":
            codec.options = {"preset": "p1", "tune": "ull", "zerolatency": "1", "rc": "cbr", "profile": "baseline"}
        else:
            codec.options = {"preset": "ultrafast", "tune": "zerolatency", "profile": "baseline"}
        return codec

    def key_frame(self):
        """The viewer lost a picture (RTCP PLI/FIR): the stream starts again on a key frame."""
        with self.lock:
            self.restart()

    def restart(self):
        """Start the stream again on a key frame (called with the lock held)."""
        self.codec = None
        self.need_key = True
        if self.ring:
            self.ring.ask_key()

    def pass_unit(self, listeners):
        """R5: one unit of the runner's H.264 to the viewers. False while none is new."""
        t0 = time.perf_counter()
        unit = self.ring.next()
        if unit is None:
            return False
        if unit is H264Ring.LOST:
            with self.lock:
                self.restart()
            self.stats["lost"] = self.stats.get("lost", 0) + 1
            return True
        data, key, _frame = unit
        with self.lock:
            if self.need_key and not key:
                # an ask made before the runner opened its ring is never seen: ask again while waiting
                now = time.monotonic()
                if now - self.stats.get("asked_at", 0) > 0.5:
                    self.stats["asked_at"] = now
                    self.ring.ask_key()
                return True
            self.need_key = False
        if DUMP:  # tests only: the P2 stream as the runner encoded it, and its frame numbers
            with open(DUMP + ".h264", "ab") as f:
                f.write(data)
            with open(DUMP + ".txt", "a", encoding="ascii") as f:
                f.write(f"{_frame} {int(key)} {len(data)} {time.monotonic():.4f}\n")
        packet = av.Packet(data)
        packet.pts = int(time.monotonic() * CLOCK)
        packet.time_base = Fraction(1, CLOCK)
        for loop, queue in listeners:
            loop.call_soon_threadsafe(self.offer, queue, packet, bool(key))
        s = self.stats
        s["frames"] += 1
        s["bytes"] += len(data)
        s["copy_ms"] += (time.perf_counter() - t0) * 1000
        return True

    def run(self):
        """Keeps the video alive: a failure (NVENC lost, driver reset, bad frame) restarts the stream."""
        while not self.stopped.is_set():
            started = time.monotonic()
            try:
                self.pump()
                return
            except Exception as error:
                with self.lock:  # nobody asks a key frame of a ring being closed
                    ring, self.ring = self.ring, None
                    self.restart()
                for view in (getattr(self, "view", None), ring and ring.view):
                    if view is not None and not view.closed:
                        view.close()
                if time.monotonic() - started > 30:
                    self.failures = 0  # it had been working: a new failure, not the same one again
                self.failures += 1
                LOG.warning("vue P2 : échec %d de l'encodeur %s (%s: %s), reprise", self.failures, self.encoder,
                            type(error).__name__, error)
                if self.failures >= 3 and self.encoder == "h264_nvenc" and "libx264" in av.codecs_available:
                    # shortcut: no way back to NVENC before the host restarts; retry it if drivers recover often
                    self.encoder, self.size, self.bitrate = "libx264", (1280, 720), min(self.bitrate, 6_000_000)
                    LOG.warning("vue P2 : NVENC indisponible, encodage processeur libx264 1280x720")
                self.stopped.wait(min(2.0, 0.25 * 2 ** (self.failures - 1)))

    def pump(self):
        self.view = view = mmap.mmap(-1, HEADER_BYTES + PIXEL_BYTES, tagname=NAME)
        self.ring = H264Ring(mmap.mmap(-1, RING_HEADER + RING_UNITS * UNIT_BYTES, tagname=RING_NAME))
        last = 0
        report = time.monotonic() + 5
        r5 = None
        while not self.stopped.is_set():
            with self.lock:
                listeners = tuple(self.listeners)
            now_r5 = bool(listeners) and self.ring.live()
            if listeners and now_r5 != r5:
                LOG.info("vue P2 : %s", "H.264 du runner (R5)" if now_r5 else "image partagée, encodage ici (R4)")
                with self.lock:
                    self.restart()  # the other producer's stream starts on its own key frame
                r5 = now_r5
            if now_r5:
                if not self.pass_unit(listeners):
                    time.sleep(.001)
                if time.monotonic() >= report:
                    s, n = self.stats, max(1, self.stats["frames"])
                    LOG.info("vue P2 H.264 du runner (R5), %.1f im/s, %.1f Mbit/s, lecture %.2f ms, pertes %d",
                             s["frames"] / 5, s["bytes"] * 8 / 5e6, s["copy_ms"] / n, s.get("lost", 0))
                    self.stats = {k: 0 for k in s}
                    report = time.monotonic() + 5
                continue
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
                    loop.call_soon_threadsafe(self.offer, queue, packet, packet.is_keyframe)
            s = self.stats
            s["frames"] += 1
            s["bytes"] += sum(p.size for p in packets)
            s["copy_ms"] += (t1 - t0) * 1000
            s["scale_ms"] += (t2 - t1) * 1000
            s["encode_ms"] += (t3 - t2) * 1000
            if time.monotonic() >= report:
                n = max(1, s["frames"])
                LOG.info("vue P2 %sx%s -> %sx%s, %.1f im/s, %.1f Mbit/s, copie %.1f ms, échelle %.1f ms, %s %.1f ms",
                         info[2], info[3], *self.size, n / 5, s["bytes"] * 8 / 5e6,
                         s["copy_ms"] / n, s["scale_ms"] / n, self.encoder, s["encode_ms"] / n)
                self.stats = {k: 0 for k in s}
                report = time.monotonic() + 5
                self.failures = 0
        view.close()
        self.ring.view.close()

    def offer(self, queue, packet, key):
        # Event loop thread. Packets planned before a restart may still come: none until a key frame.
        if queue in self.waiting:
            if not key:
                return
            self.waiting.discard(queue)
        if queue.full():  # the viewer is late: drop what waits and restart on a key frame
            while not queue.empty():
                queue.get_nowait()
            self.waiting.add(queue)
            with self.lock:
                self.restart()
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
        packet = await self.entry[1].get()
        self.sent_at = time.monotonic()  # the host's lease on P2's commands follows it
        return packet

    def stop(self):
        if self.entry:
            self.encoder.unsubscribe(self.entry)
            self.entry = None
        super().stop()
