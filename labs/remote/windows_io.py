"""Windows XInput and DPAPI. No native driver installation."""
from ctypes import Structure, POINTER, WinDLL, byref, c_ubyte, c_wchar_p, c_void_p, cast, string_at
from ctypes.wintypes import BYTE, DWORD, SHORT, WORD, BOOL
from dataclasses import asdict
import json
from pathlib import Path

from client_core import Trust
from lan import b64, unb64


class Gamepad(Structure):
    _fields_ = [("buttons", WORD), ("lt", BYTE), ("rt", BYTE),
                ("lx", SHORT), ("ly", SHORT), ("rx", SHORT), ("ry", SHORT)]


class InputState(Structure):
    _fields_ = [("packet", DWORD), ("pad", Gamepad)]


class Vibration(Structure):
    _fields_ = [("low", WORD), ("high", WORD)]


class XInput:
    def __init__(self, slot=None):
        dll = WinDLL("xinput1_4.dll")
        self.get = dll.XInputGetState
        self.get.argtypes, self.get.restype = (DWORD, POINTER(InputState)), DWORD
        self.set = dll.XInputSetState
        self.set.argtypes, self.set.restype = (DWORD, POINTER(Vibration)), DWORD
        self.shaken = None  # (slot, low, high) last sent, None at rest
        self.fixed = slot  # None: the first controller found
        self.selected = slot

    def read(self):
        state = InputState()
        slots = range(4) if self.selected is None else (self.selected,)
        for slot in slots:
            if self.get(slot, byref(state)) != 0:
                continue
            self.selected = slot
            g = state.pad
            mask = [0x1000, 0x2000, 0x4000, 0x8000, 0x0100, 0x0200, 0, 0,
                    0x0020, 0x0010, 0x0040, 0x0080, 0x0001, 0x0002, 0x0004, 0x0008, 0]
            values = [float(bool(g.buttons & bit)) for bit in mask]
            values[6:8] = [g.lt / 255, g.rt / 255]
            axes = [max(-1, min(1, x / 32767)) if abs(x) > 4000 else 0 for x in (g.lx, -g.ly, g.rx, -g.ry)]
            return {"axes": axes, "buttons": values}
        self.selected = self.fixed
        return None

    def rumble(self, low=0, high=0):
        """Motors in 0..255 on the controller being read; the one left behind stops."""
        wanted = (self.selected, low, high) if self.selected is not None and (low or high) else None
        if wanted == self.shaken:
            return
        if self.shaken and (not wanted or wanted[0] != self.shaken[0]):
            self.set(self.shaken[0], byref(Vibration()))
        if wanted:
            self.set(wanted[0], byref(Vibration(low * 257, high * 257)))
        self.shaken = wanted


class Blob(Structure):
    _fields_ = [("length", DWORD), ("data", POINTER(c_ubyte))]


def dpapi(data, decrypt=False):
    crypt = WinDLL("crypt32", use_last_error=True)
    func = crypt.CryptUnprotectData if decrypt else crypt.CryptProtectData
    func.argtypes = (POINTER(Blob), c_void_p if decrypt else c_wchar_p, c_void_p, c_void_p,
                     c_void_p, DWORD, POINTER(Blob))
    func.restype = BOOL
    src = (c_ubyte * len(data)).from_buffer_copy(data)
    original = Blob(len(src), cast(src, POINTER(c_ubyte)))
    output = Blob()
    if not func(byref(original), None, None, None, None, 1, byref(output)):
        raise OSError("Impossible d’utiliser le stockage protégé DPAPI.")
    free = WinDLL("kernel32").LocalFree
    free.argtypes, free.restype = (c_void_p,), c_void_p
    try:
        return string_at(output.data, output.length)
    finally:
        free(output.data)


class Credentials:
    def __init__(self, path: Path):
        self.path = path
        self.records = json.loads(path.read_text(encoding="utf-8")) if path.exists() else {}

    def get(self, host_id):
        data = self.records.get(host_id)
        if data:
            # Protect the CA and bearer together, so edits or a copy to
            # another profile cannot silently establish a new trust anchor.
            return Trust(**json.loads(dpapi(unb64(data, 32_768), decrypt=True)))
        return None

    def put(self, host_id, trust):
        self.path.parent.mkdir(parents=True, exist_ok=True)
        self.records[host_id] = b64(dpapi(json.dumps(asdict(trust), ensure_ascii=True).encode("ascii")))
        tmp = self.path.with_suffix(".tmp")
        tmp.write_text(json.dumps(self.records), encoding="utf-8")
        tmp.replace(self.path)
