"""The second player's HUD, from the game plugin to the remote client.

The runner sends that player's frames before the overlay draws, so the plugin
(story_probe, view_hud::publish_remote) writes the HUD to Local\\TwinPortSecondViewHud
and the client draws it over its picture (hud_draw.py).
Layout: magic "TPHD", sequence (odd while writing), GetTickCount64, length, reserved,
then one UTF-8 line per item in the frame's 0..1:
"R x y w h rrggbbaa" or "T x y scale font align rrggbbaa text".
"""
import ctypes
import mmap
import struct

NAME = "Local\\TwinPortSecondViewHud"
MAGIC = 0x44485054
SIZE = 65536
HEADER = 24
STALE_MS = 250  # the plugin writes every game tick; older means its HUD is off (menu open, view stopped)
_ticks = ctypes.windll.kernel32.GetTickCount64
_ticks.restype = ctypes.c_uint64


class RemoteHud:
    def __init__(self):
        self.view = mmap.mmap(-1, SIZE, tagname=NAME)

    def read(self):
        """The last complete list as text, "" when there is none or it is stale, None while the plugin writes."""
        for _ in range(3):
            magic, seq, tick, length = struct.unpack_from("<IIQI", self.view, 0)
            if magic != MAGIC:
                return ""
            if seq & 1:
                continue
            text = bytes(self.view[HEADER:HEADER + min(length, SIZE - HEADER)])
            if struct.unpack_from("<I", self.view, 4)[0] != seq:
                continue
            if _ticks() - tick > STALE_MS:
                return ""
            return text.decode("utf-8", "replace")
        return None

    def close(self):
        self.view.close()


if __name__ == "__main__":
    hud = RemoteHud()
    assert hud.read() == ""
    body = b"R 0.5000 0.2500 0.1000 0.0200 0c0e12c3\n"
    struct.pack_into("<IIQII", hud.view, 0, MAGIC, 3, _ticks(), len(body), 0)
    assert hud.read() is None  # odd: the plugin is writing
    hud.view[HEADER:HEADER + len(body)] = body
    struct.pack_into("<I", hud.view, 4, 4)
    assert hud.read() == body.decode()
    struct.pack_into("<Q", hud.view, 8, _ticks() - 1000)
    assert hud.read() == ""
    print("remote_hud ok")
