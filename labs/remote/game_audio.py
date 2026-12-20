"""The game's sound for the remote player: WASAPI process loopback on the host, waveOut on the client.

Only the game's process tree is captured (Windows 10 2004 or later), never the rest of the computer.
48 kHz, stereo, 16 bits, 20 ms chunks. Every queue is bounded: late sound is dropped, never accumulated.
Without capture or output device the game goes on, silent on the client.
"""
import asyncio
from collections import deque
import ctypes
from ctypes import POINTER, WINFUNCTYPE, byref, c_int32, c_uint32, c_uint64, c_ubyte, c_void_p, cast, string_at
from ctypes.wintypes import DWORD, WORD
from fractions import Fraction
import logging
import threading
import time
import uuid

from aiortc import MediaStreamTrack
from av import AudioFrame

LOG = logging.getLogger("twinport.audio")
RATE, SAMPLES = 48_000, 960
CHUNK = SAMPLES * 4  # bytes of 20 ms
GAME = "vodka-coop.exe"


class WaveFormat(ctypes.Structure):
    _pack_ = 1
    _fields_ = [("tag", WORD), ("channels", WORD), ("rate", DWORD), ("bytes_per_second", DWORD),
                ("align", WORD), ("bits", WORD), ("extra", WORD)]


def pcm():
    return WaveFormat(1, 2, RATE, RATE * 4, 4, 16, 0)


class ProcessEntry(ctypes.Structure):
    _fields_ = [("size", DWORD), ("usage", DWORD), ("pid", DWORD), ("heap", c_void_p), ("module", DWORD),
                ("threads", DWORD), ("parent", DWORD), ("priority", c_int32), ("flags", DWORD),
                ("name", ctypes.c_wchar * 260)]


def find_process(name):
    kernel = ctypes.WinDLL("kernel32")
    kernel.CreateToolhelp32Snapshot.restype = c_void_p
    kernel.Process32FirstW.argtypes = kernel.Process32NextW.argtypes = (c_void_p, POINTER(ProcessEntry))
    kernel.CloseHandle.argtypes = (c_void_p,)
    snapshot = kernel.CreateToolhelp32Snapshot(2, 0)
    if snapshot in (None, c_void_p(-1).value):
        return None
    entry = ProcessEntry(size=ctypes.sizeof(ProcessEntry))
    try:
        more = kernel.Process32FirstW(snapshot, byref(entry))
        while more:
            if entry.name.lower() == name:
                return entry.pid
            more = kernel.Process32NextW(snapshot, byref(entry))
    finally:
        kernel.CloseHandle(snapshot)
    return None


# ---- the few COM calls needed, by position in each interface's table

def guid(text):
    return (c_ubyte * 16).from_buffer_copy(uuid.UUID(text).bytes_le)


IID_CLIENT = guid("1CB9AD4C-DBFA-4c32-B178-C2F568A703B2")
IID_CAPTURE = guid("C8ADBD64-E71E-48a0-A4DE-185C395CD317")
HANDLER_IIDS = {uuid.UUID(i).bytes_le for i in (
    "00000000-0000-0000-C000-000000000046",    # IUnknown
    "41D949AB-9862-444A-80F6-C261334DA5EB",    # IActivateAudioInterfaceCompletionHandler
    "94EA2B94-E9CC-49E0-C0FF-EE64CA8F5B90")}   # IAgileObject: called from any thread


def call(this, index, *args, types=()):
    method = cast(cast(this, POINTER(c_void_p))[0], POINTER(c_void_p))[index]
    result = WINFUNCTYPE(c_int32, c_void_p, *types)(method)(this, *args)
    if result < 0:
        raise OSError(f"appel audio {index} : 0x{result & 0xFFFFFFFF:08X}")
    return result


class Handler:
    """IActivateAudioInterfaceCompletionHandler, alive as long as this object is."""

    def __init__(self):
        self.done = threading.Event()
        query = WINFUNCTYPE(c_int32, c_void_p, c_void_p, POINTER(c_void_p))(self.query)
        count = WINFUNCTYPE(c_uint32, c_void_p)(lambda _this: 1)
        completed = WINFUNCTYPE(c_int32, c_void_p, c_void_p)(self.completed)
        self.keep = (query, count, completed)
        self.table = (c_void_p * 4)(*(cast(f, c_void_p) for f in (query, count, count, completed)))
        self.object = c_void_p(ctypes.addressof(self.table))
        self.pointer = c_void_p(ctypes.addressof(self.object))

    def query(self, this, iid, out):
        known = string_at(iid, 16) in HANDLER_IIDS
        out[0] = this if known else None
        return 0 if known else -2147467262  # E_NOINTERFACE

    def completed(self, _this, _operation):
        self.done.set()
        return 0


class LoopbackParams(ctypes.Structure):
    _fields_ = [("type", c_int32), ("pid", DWORD), ("mode", c_int32)]


class BlobVariant(ctypes.Structure):
    _fields_ = [("vt", WORD), ("reserved", WORD * 3), ("size", DWORD), ("data", c_void_p)]


def activate(pid):
    """IAudioClient on the sound of this process and its children."""
    api = ctypes.WinDLL("mmdevapi").ActivateAudioInterfaceAsync
    api.argtypes, api.restype = (ctypes.c_wchar_p, c_void_p, c_void_p, c_void_p, POINTER(c_void_p)), c_int32
    params = LoopbackParams(1, pid, 0)
    variant = BlobVariant(vt=65, size=ctypes.sizeof(params), data=ctypes.addressof(params))
    handler, operation = Handler(), c_void_p()
    result = api("VAD\\Process_Loopback", byref(IID_CLIENT), byref(variant), handler.pointer, byref(operation))
    if result < 0:
        raise OSError(f"capture refusée : 0x{result & 0xFFFFFFFF:08X}")
    if not handler.done.wait(5):
        HUNG.append((handler, params, variant))  # Windows may still call it
        raise OSError("capture sans réponse")
    status, client = c_int32(), c_void_p()
    try:
        call(operation, 3, byref(status), byref(client), types=(POINTER(c_int32), POINTER(c_void_p)))
    finally:
        call(operation, 2)
    if status.value < 0 or not client:
        raise OSError(f"capture refusée : 0x{status.value & 0xFFFFFFFF:08X}")
    return client


HUNG = []


class GameAudio(threading.Thread):
    """Captures the game's sound while at least one track listens; follows a restarted game."""

    def __init__(self, process=GAME):
        super().__init__(name="game-audio", daemon=True)
        self.process = process
        self.tracks = ()
        self.ended = threading.Event()
        self.listen = threading.Event()
        self.packets = 0

    def add(self, track):
        self.tracks += (track,)
        self.listen.set()

    def remove(self, track):
        self.tracks = tuple(t for t in self.tracks if t is not track)
        if not self.tracks:
            self.listen.clear()

    def stop(self):
        self.ended.set()
        self.listen.set()

    def run(self):
        ctypes.WinDLL("ole32").CoInitializeEx(None, 0)
        said = None
        while not self.ended.is_set():
            self.listen.wait()
            if self.ended.is_set():
                return
            pid = find_process(self.process)
            if pid:
                try:
                    self.capture(pid)
                    said = None
                except OSError as error:
                    if str(error) != said:
                        said = str(error)
                        LOG.warning("Son du jeu indisponible : %s", error)
            self.ended.wait(2)

    def capture(self, pid):
        kernel = ctypes.WinDLL("kernel32")
        kernel.CreateEventW.restype = kernel.OpenProcess.restype = c_void_p
        kernel.WaitForSingleObject.argtypes = (c_void_p, DWORD)
        kernel.CloseHandle.argtypes = (c_void_p,)
        client, capture, wake, game = activate(pid), c_void_p(), kernel.CreateEventW(None, 0, 0, None), None
        try:
            game = kernel.OpenProcess(0x00100000, 0, pid)  # SYNCHRONIZE
            # shared, loopback | event | convert to this format, 40 ms
            call(client, 3, 0, 0x80060000, 400_000, 0, byref(pcm()), None,
                 types=(c_int32, DWORD, ctypes.c_int64, ctypes.c_int64, c_void_p, c_void_p))
            call(client, 13, wake, types=(c_void_p,))
            call(client, 14, byref(IID_CAPTURE), byref(capture), types=(c_void_p, POINTER(c_void_p)))
            call(client, 10)
            LOG.info("Son du jeu capturé (48 kHz stéréo).")
            pending = bytearray()
            while self.listen.is_set() and not self.ended.is_set():
                kernel.WaitForSingleObject(wake, 200)
                if not game or kernel.WaitForSingleObject(game, 0) == 0:
                    return  # the game closed
                size = c_uint32()
                while call(capture, 5, byref(size), types=(POINTER(c_uint32),)) >= 0 and size.value:
                    data, frames, flags = c_void_p(), c_uint32(), DWORD()
                    call(capture, 3, byref(data), byref(frames), byref(flags), None, None,
                         types=(POINTER(c_void_p), POINTER(c_uint32), POINTER(DWORD), POINTER(c_uint64), POINTER(c_uint64)))
                    count = frames.value * 4
                    pending += bytes(count) if flags.value & 2 else string_at(data, count)  # 2: silent
                    call(capture, 4, frames, types=(c_uint32,))
                    self.packets += 1
                while len(pending) >= CHUNK:
                    chunk = bytes(pending[:CHUNK])
                    del pending[:CHUNK]
                    for track in self.tracks:
                        track.push(chunk)
        finally:
            for pointer in (capture, client):
                if pointer:
                    if pointer is client:
                        try:
                            call(client, 11)
                        except OSError:
                            pass
                    call(pointer, 2)
            if game:
                kernel.CloseHandle(game)
            kernel.CloseHandle(wake)


class GameAudioTrack(MediaStreamTrack):
    """One client's 20 ms frames on a steady clock: silence when nothing plays, the oldest chunk dropped when late."""
    kind = "audio"
    DEPTH = 4  # 80 ms at most between the capture and the encoder

    def __init__(self, source=None):
        super().__init__()
        self.chunks = deque(maxlen=self.DEPTH)
        self.source, self.start_at, self.number = source, None, 0
        if source:
            source.add(self)

    def push(self, chunk):
        self.chunks.append(chunk)

    async def recv(self):
        now = time.monotonic()
        if self.start_at is None or now - (self.start_at + self.number * .02) > .5:  # first, or stalled: no burst
            self.start_at = now - self.number * .02
        await asyncio.sleep(max(0, self.start_at + self.number * .02 - now))
        try:
            data = self.chunks.popleft()
        except IndexError:
            data = bytes(CHUNK)
        frame = AudioFrame(format="s16", layout="stereo", samples=SAMPLES)
        frame.planes[0].update(data)
        frame.sample_rate, frame.time_base, frame.pts = RATE, Fraction(1, RATE), self.number * SAMPLES
        self.number += 1
        return frame

    def stop(self):
        super().stop()
        if self.source:
            self.source.remove(self)
            self.source = None


class WaveHeader(ctypes.Structure):
    _fields_ = [("data", c_void_p), ("length", DWORD), ("recorded", DWORD), ("user", c_void_p), ("flags", DWORD),
                ("loops", DWORD), ("next", c_void_p), ("reserved", c_void_p)]


class Speaker:
    """Default output of the client. At most 120 ms wait to be played; a lost device is tried again every 2 s."""
    DEPTH, LEAD = 6, 3

    def __init__(self):
        self.dll = ctypes.WinDLL("winmm")
        self.dll.waveOutOpen.argtypes = (POINTER(c_void_p), c_uint32, c_void_p, c_void_p, c_void_p, DWORD)
        for name in ("waveOutPrepareHeader", "waveOutUnprepareHeader", "waveOutWrite"):
            getattr(self.dll, name).argtypes = (c_void_p, c_void_p, c_uint32)
        self.dll.waveOutReset.argtypes = self.dll.waveOutClose.argtypes = (c_void_p,)
        self.device, self.retry_at, self.queued = None, 0.0, deque()
        self.muted = False
        self.played = self.dropped = 0

    def play(self, data):
        if not self.device and not self.open():
            return
        while self.queued and self.queued[0][0].flags & 1:  # WHDR_DONE
            self.free(self.queued.popleft())
        if len(self.queued) >= self.DEPTH:
            self.dropped += 1
            return
        if not self.queued:  # (re)start: a little silence first, so that network jitter is not heard
            for _ in range(self.LEAD):
                self.write(bytes(CHUNK))
        self.write(bytes(CHUNK) if self.muted else data)
        self.played += 1

    def open(self):
        if time.monotonic() < self.retry_at:
            return False
        self.retry_at = time.monotonic() + 2
        device = c_void_p()
        if self.dll.waveOutOpen(byref(device), 0xFFFFFFFF, byref(pcm()), None, None, 0) != 0:
            return False
        self.device = device
        return True

    def write(self, data):
        if not self.device:
            return
        buffer = ctypes.create_string_buffer(data, len(data))
        header = WaveHeader(data=ctypes.addressof(buffer), length=len(data))
        size = ctypes.sizeof(header)
        if (self.dll.waveOutPrepareHeader(self.device, byref(header), size) != 0
                or self.dll.waveOutWrite(self.device, byref(header), size) != 0):
            self.close()
            return
        self.queued.append((header, buffer))

    def free(self, item):
        self.dll.waveOutUnprepareHeader(self.device, byref(item[0]), ctypes.sizeof(item[0]))

    def close(self):
        if self.device:
            self.dll.waveOutReset(self.device)
            while self.queued:
                self.free(self.queued.popleft())
            self.dll.waveOutClose(self.device)
            self.device = None


async def play_track(track, speaker):
    """Client: the received sound to the speaker, until the stream ends."""
    while True:
        frame = await track.recv()
        speaker.play(bytes(frame.planes[0])[:frame.samples * 4])


if __name__ == "__main__":
    async def check():
        track = GameAudioTrack()
        for n in range(10):
            track.push(bytes([n]) * CHUNK)
        begin = time.monotonic()
        frames = [await track.recv() for _ in range(10)]
        assert [bytes(f.planes[0])[0] for f in frames] == [6, 7, 8, 9] + [0] * 6  # oldest dropped, then silence
        assert [f.pts for f in frames] == [n * SAMPLES for n in range(10)]
        assert .15 < time.monotonic() - begin < .35
        assert find_process("explorer.exe") and find_process("absent-twinport.exe") is None
    asyncio.run(check())
    print("game_audio ok")
