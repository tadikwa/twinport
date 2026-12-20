"""The remote player's pad, handed to the game plugin through Local\\TwinPortRemotePad.

The plugin (story_probe, coop_input_bridge.cpp ReadRemotePad) lends the
highest free controller slot to this pad while its state is younger than
250 ms, so it joins with Start like a local pad. The game's own input, the
first player's, never sees it.
Layout: magic "TPR1", sequence (odd while writing), GetTickCount64, XINPUT_GAMEPAD.
"""
import ctypes
import mmap
import struct

NAME = "Local\\TwinPortRemotePad"
MAGIC = 0x31525054
# Browser standard gamepad order (client windows_io.XInput) to XINPUT_GAMEPAD buttons.
MASK = (0x1000, 0x2000, 0x4000, 0x8000, 0x0100, 0x0200, 0, 0,
        0x0020, 0x0010, 0x0040, 0x0080, 0x0001, 0x0002, 0x0004, 0x0008, 0)
_ticks = ctypes.windll.kernel32.GetTickCount64
_ticks.restype = ctypes.c_uint64


def gamepad(state):
    """{"axes": [lx, -ly, rx, -ry], "buttons": [17]} in -1..1 / 0..1 to XINPUT_GAMEPAD fields."""
    axes, buttons = state["axes"], state["buttons"]
    pressed = sum(bit for bit, value in zip(MASK, buttons) if bit and value >= .5)
    stick = lambda v: max(-32768, min(32767, round(v * 32767)))
    return (pressed, round(buttons[6] * 255), round(buttons[7] * 255),
            stick(axes[0]), stick(-axes[1]), stick(axes[2]), stick(-axes[3]))


class RemotePad:
    def __init__(self):
        self.view = mmap.mmap(-1, 32, tagname=NAME)
        self.sequence = struct.unpack_from("<I", self.view, 4)[0] & ~1

    def write(self, state, age=0.0):
        """age: seconds since the state was received; the plugin drops states older than 250 ms."""
        fields = gamepad(state)
        self.sequence = (self.sequence + 2) & 0xFFFFFFFE
        struct.pack_into("<II", self.view, 0, MAGIC, self.sequence | 1)
        struct.pack_into("<QHBBhhhh", self.view, 8, _ticks() - min(int(age * 1000), 60_000), *fields)
        struct.pack_into("<I", self.view, 4, self.sequence)

    def motors(self):
        """What the game asks of P2's motors, [low, high] in 0..255; None once the request is older than 400 ms."""
        word = struct.unpack_from("<I", self.view, 28)[0]
        return [word & 255, word >> 8 & 255] if word and (_ticks() - (word >> 16)) % 65536 < 400 else None

    def close(self):
        self.view.close()


if __name__ == "__main__":
    zero = {"axes": [0.0] * 4, "buttons": [0.0] * 17}
    assert gamepad(zero) == (0, 0, 0, 0, 0, 0, 0)
    start_up = {"axes": [1.0, -1.0, 0.0, 0.5], "buttons": [1.0] + [0.0] * 6 + [1.0] + [0.0, 1.0] + [0.0] * 7}
    assert gamepad(start_up) == (0x1000 | 0x0010, 0, 255, 32767, 32767, 0, -16384), gamepad(start_up)
    pad = RemotePad()
    pad.write(start_up)
    magic, sequence, tick, buttons = struct.unpack_from("<IIQH", pad.view, 0)
    assert magic == MAGIC and sequence % 2 == 0 and tick > 0 and buttons == 0x1010
    assert pad.motors() is None
    struct.pack_into("<I", pad.view, 28, 200 | 40 << 8 | (_ticks() & 0xFFFF) << 16)
    assert pad.motors() == [200, 40]
    struct.pack_into("<I", pad.view, 28, 200 | (_ticks() - 900 & 0xFFFF) << 16)
    assert pad.motors() is None
    pad.write(zero, .3)
    assert _ticks() - struct.unpack_from("<Q", pad.view, 8)[0] >= 300
    print("remote_pad ok")
