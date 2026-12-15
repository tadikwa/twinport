"""P2's HUD over its decoded picture, in the client window, drawn as the in-game overlay draws it.

The lines come from the plugin through the host (remote_hud.py): "R x y w h rrggbbaa" or
"T x y scale font align rrggbbaa text", in the picture's 0..1. The picture and the HUD are composed
in memory and shown with one BitBlt, so the HUD never flickers over the video.
"""
import ctypes
from ctypes import wintypes

TEXT_SCALE = 0.06  # overlay_d3d12.cpp kTextScale: text pixel size = scale * picture height * 0.06
FACES = (("Segoe UI", 400), ("Segoe UI", 700), ("Bahnschrift", 400))  # the overlay's fonts 0, 1, 2

user32, gdi32 = ctypes.WinDLL("user32"), ctypes.WinDLL("gdi32")
HANDLE = wintypes.HANDLE
for name, args, res in (
        ("CreateCompatibleDC", (HANDLE,), HANDLE), ("CreateCompatibleBitmap", (HANDLE, ctypes.c_int, ctypes.c_int), HANDLE),
        ("SelectObject", (HANDLE, HANDLE), HANDLE), ("DeleteObject", (HANDLE,), wintypes.BOOL),
        ("DeleteDC", (HANDLE,), wintypes.BOOL), ("SetBkMode", (HANDLE, ctypes.c_int), ctypes.c_int),
        ("SetTextColor", (HANDLE, wintypes.DWORD), wintypes.DWORD), ("SetTextAlign", (HANDLE, wintypes.UINT), wintypes.UINT),
        ("TextOutW", (HANDLE, ctypes.c_int, ctypes.c_int, wintypes.LPCWSTR, ctypes.c_int), wintypes.BOOL),
        ("BitBlt", (HANDLE,) + (ctypes.c_int,) * 4 + (HANDLE, ctypes.c_int, ctypes.c_int, wintypes.DWORD), wintypes.BOOL),
        ("GdiAlphaBlend", (HANDLE,) + (ctypes.c_int,) * 4 + (HANDLE,) + (ctypes.c_int,) * 4 + (wintypes.DWORD,), wintypes.BOOL),
        ("CreateFontW", (ctypes.c_int,) * 5 + (wintypes.DWORD,) * 8 + (wintypes.LPCWSTR,), HANDLE),
        ("CreateDIBSection", (HANDLE, ctypes.c_void_p, wintypes.UINT, ctypes.POINTER(ctypes.c_void_p), HANDLE, wintypes.DWORD), HANDLE)):
    fn = getattr(gdi32, name)
    fn.argtypes, fn.restype = args, res


def parse(text):
    """Lines to draw items; a malformed line is skipped, never drawn somewhere wrong."""
    items = []
    for line in text.splitlines():
        p = line.split(" ", 7)
        try:
            if p[0] == "R" and len(p) == 6:
                items.append(("R", *map(float, p[1:5]), int(p[5], 16)))
            elif p[0] == "T" and len(p) == 8 and p[7]:
                items.append(("T", float(p[1]), float(p[2]), float(p[3]), int(p[4]), int(p[5]), int(p[6], 16), p[7]))
        except ValueError:
            continue
    return items


class Painter:
    """Memory surface, 1x1 colour source and fonts, kept between frames; used from one thread."""

    def __init__(self):
        self.dc = self.bitmap = None
        self.size = (0, 0)
        self.fonts = {}
        self.dot_dc = gdi32.CreateCompatibleDC(None)
        header = (ctypes.c_uint32 * 10)(40, 1, 1, 1 | (32 << 16), 0, 0, 0, 0, 0, 0)  # BITMAPINFOHEADER 1x1, 32 bpp
        self.dot_bits = ctypes.c_void_p()
        self.dot = gdi32.CreateDIBSection(self.dot_dc, header, 0, ctypes.byref(self.dot_bits), None, 0)
        gdi32.SelectObject(self.dot_dc, self.dot)

    def surface(self, window_dc, w, h):
        if self.size != (w, h):
            if self.dc:
                gdi32.DeleteDC(self.dc)
                gdi32.DeleteObject(self.bitmap)
            self.dc = gdi32.CreateCompatibleDC(window_dc)
            self.bitmap = gdi32.CreateCompatibleBitmap(window_dc, w, h)
            gdi32.SelectObject(self.dc, self.bitmap)
            gdi32.SetBkMode(self.dc, 1)  # TRANSPARENT
            self.size = (w, h)
        return self.dc

    def font(self, face, px):
        key = (face, px)
        if key not in self.fonts:
            name, weight = FACES[face if 0 <= face < len(FACES) else 0]
            self.fonts[key] = gdi32.CreateFontW(px, 0, 0, 0, weight, 0, 0, 0, 1, 0, 0, 4, 0, name)  # 4: antialiased
        return self.fonts[key]

    def items(self, dc, w, h, items):
        for item in items:
            rgba = item[-2] if item[0] == "T" else item[-1]
            r, g, b, a = rgba >> 24, (rgba >> 16) & 255, (rgba >> 8) & 255, rgba & 255
            if item[0] == "R":
                _, x, y, iw, ih, _ = item
                x0, y0 = round(x * w), round(y * h)
                x1, y1 = round((x + iw) * w), round((y + ih) * h)
                if x1 > x0 and y1 > y0 and a:
                    ctypes.c_uint32.from_address(self.dot_bits.value).value = (r << 16) | (g << 8) | b
                    gdi32.GdiAlphaBlend(dc, x0, y0, x1 - x0, y1 - y0, self.dot_dc, 0, 0, 1, 1, a << 16)
            else:
                _, x, y, scale, face, align, _, text = item
                px = round(scale * h * TEXT_SCALE)
                if px < 1 or not a:
                    continue
                gdi32.SelectObject(dc, self.font(face, px))
                gdi32.SetTextAlign(dc, {1: 6, 2: 2}.get(align, 0))  # TA_TOP with TA_CENTER (6) or TA_RIGHT (2)
                gdi32.SetTextColor(dc, r | (g << 8) | (b << 16))
                gdi32.TextOutW(dc, round(x * w), round(y * h), text, len(text))

    def present(self, window_dc, x, y, w, h, stretch, items):
        """stretch(dc, x, y) draws the picture at w x h; the HUD goes on top, then one copy to the window."""
        dc = self.surface(window_dc, w, h)
        stretch(dc, 0, 0)
        self.items(dc, w, h, items)
        gdi32.BitBlt(window_dc, x, y, w, h, dc, 0, 0, 0x00CC0020)


if __name__ == "__main__":
    text = ("R 0.5000 0.2500 0.1000 0.0200 ff0000ff\nT 0.5 0.1 0.35 1 1 5aebfff5 P1 12 m\n"
            "T 0.5 0.1 nope 1 1 ffffffff bad\nR 0.1 0.1 0.1\nT 0.9 0.9 0.35 0 2 ffffffff 30 | 120\n")
    items = parse(text)
    assert [i[0] for i in items] == ["R", "T", "T"], items
    assert items[1][7] == "P1 12 m" and items[1][6] == 0x5aebfff5 and items[2][5] == 2
    painter = Painter()
    screen = user32.GetDC(None)
    try:
        dc = painter.surface(screen, 320, 180)
        painter.items(dc, 320, 180, items)
        gdi32.GetPixel.argtypes, gdi32.GetPixel.restype = (HANDLE, ctypes.c_int, ctypes.c_int), wintypes.DWORD
        assert gdi32.GetPixel(dc, 176, 46) & 0xFF > 200  # red inside the rectangle (x 160..192, y 45..48)
        assert gdi32.GetPixel(dc, 10, 170) == 0  # nothing drawn elsewhere
    finally:
        user32.ReleaseDC(None, screen)
    print("hud_draw ok")
