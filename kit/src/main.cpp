// TwinPort: local co-op controller kit. Two controllers. One world.
// A small Win32 app that shows the pads, lets two players pick theirs, and saves the choice in
// twinport.cfg for any game that reads it (see include/twinport.h and INTEGRATION.md).
// Every pixel is drawn at 1x into a 676x470 bitmap, then scaled by an integer factor,
// so the Windows 95 look stays exact on any display.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <xinput.h>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "art.h"
#define TWINPORT_IMPLEMENTATION
#include "../include/twinport.h"

#define VERSION_TEXT L"0.1.0"
static const int W = 676, H = 470;

// ---------------------------------------------------------------- colors and fonts
static const COLORREF C_FACE = RGB(192, 192, 192), C_LIGHT = RGB(223, 223, 223), C_WHITE = RGB(255, 255, 255),
                      C_SHADOW = RGB(128, 128, 128), C_BLACK = RGB(0, 0, 0), C_NAVY = RGB(0, 0, 128),
                      C_GREEN = RGB(0, 128, 0), C_TERM = RGB(64, 255, 64), C_TERM_DIM = RGB(0, 150, 0),
                      C_TERM_ERR = RGB(255, 96, 96), C_TERM_WARN = RGB(255, 255, 96);

static HFONT fUi, fUiBold, fTitle, fButton, fTerm, fSmall;

static HFONT MakeFont(const wchar_t *face, int height, int weight) {
    return CreateFontW(-height, 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                       NONANTIALIASED_QUALITY, DEFAULT_PITCH, face);
}

// ---------------------------------------------------------------- application state
struct Line { std::wstring text; COLORREF color; };

static HINSTANCE g_inst;
static HWND g_main, g_popup, g_about;
static int g_scale = 1;
static std::wstring g_exeDir;  // folder of this exe: README.md and INTEGRATION.md
static std::wstring g_dir;     // folder shared with the game: twinport.cfg and twinport-live.txt
static bool g_badArg = false;
static int g_pads = -1, g_scroll = 0, g_hot = 0, g_pressed = 0, g_focus = 0, g_menuOpen = -1;
static bool g_cursorOn = true;
static std::vector<Line> g_console;
static unsigned g_seed = 0x5EED1234;

enum {
    ID_NONE, ID_MIN, ID_MAX, ID_CLOSE, ID_MENU0, ID_MENU1, ID_MENU2,
    ID_SWAP, ID_CONTROLLERS, ID_FOLDER, ID_GUIDE, ID_EXIT, ID_CONSOLE,
};
enum { CMD_OPEN_FOLDER = 100, CMD_EXIT, CMD_CONTROLLERS, CMD_REFRESH, CMD_GUIDE, CMD_README, CMD_ABOUT };
enum { WM_APP_POPUP_CLOSED = WM_APP + 1 };

struct Ctl { int id; RECT rc; };
static const Ctl CTLS[] = {
    {ID_MIN, {586, 6, 610, 26}}, {ID_MAX, {612, 6, 636, 26}}, {ID_CLOSE, {642, 6, 666, 26}},
    {ID_MENU0, {8, 34, 50, 54}}, {ID_MENU1, {54, 34, 106, 54}}, {ID_MENU2, {110, 34, 156, 54}},
    {ID_SWAP, {102, 152, 278, 174}},
    {ID_CONTROLLERS, {21, 362, 176, 415}}, {ID_FOLDER, {192, 362, 337, 415}}, {ID_GUIDE, {352, 362, 499, 415}}, {ID_EXIT, {514, 362, 657, 415}},
    {ID_CONSOLE, {302, 199, 659, 335}},
};
static const int FOCUS_ORDER[] = {ID_SWAP, ID_CONTROLLERS, ID_FOLDER, ID_GUIDE, ID_EXIT};
static const int MENUS = 3;
static const wchar_t *MENU_NAMES[MENUS] = {L"&File", L"&Tools", L"&Help"};
static const RECT BANNER = {300, 71, 660, 190};

static RECT CtlRect(int id) {
    for (auto &c : CTLS) if (c.id == id) return c.rc;
    return RECT{};
}
static int HitTest(POINT p) {
    for (auto &c : CTLS) if (PtInRect(&c.rc, p)) return c.id;
    return ID_NONE;
}
static bool Enabled(int id) { return id != ID_MAX; }

static void Log(const std::wstring &text, COLORREF color = C_TERM) {
    g_console.push_back({text, color});
    if (g_console.size() > 400) g_console.erase(g_console.begin());
    g_scroll = 0;
    InvalidateRect(g_main, nullptr, FALSE);
}

// ---------------------------------------------------------------- drawing helpers (1x logical pixels)
static void Fill(HDC dc, int l, int t, int r, int b, COLORREF c) {
    SetDCBrushColor(dc, c);
    RECT rc{l, t, r, b};
    FillRect(dc, &rc, (HBRUSH)GetStockObject(DC_BRUSH));
}
static void Frame(HDC dc, RECT r, COLORREF tl, COLORREF br) {
    Fill(dc, r.left, r.top, r.right, r.top + 1, tl);
    Fill(dc, r.left, r.top, r.left + 1, r.bottom, tl);
    Fill(dc, r.left, r.bottom - 1, r.right, r.bottom, br);
    Fill(dc, r.right - 1, r.top, r.right, r.bottom, br);
}
static RECT Inset(RECT r, int n) { return RECT{r.left + n, r.top + n, r.right - n, r.bottom - n}; }
static void Raised(HDC dc, RECT r) { Frame(dc, r, C_WHITE, C_BLACK); Frame(dc, Inset(r, 1), C_LIGHT, C_SHADOW); }
static void Pushed(HDC dc, RECT r) { Frame(dc, r, C_BLACK, C_WHITE); Frame(dc, Inset(r, 1), C_SHADOW, C_LIGHT); }
static void Sunken(HDC dc, RECT r) { Frame(dc, r, C_SHADOW, C_WHITE); Frame(dc, Inset(r, 1), C_BLACK, C_LIGHT); }
static void Etched(HDC dc, RECT r) {
    Frame(dc, RECT{r.left, r.top, r.right - 1, r.bottom - 1}, C_SHADOW, C_SHADOW);
    Frame(dc, RECT{r.left + 1, r.top + 1, r.right, r.bottom}, C_WHITE, C_WHITE);
    Fill(dc, r.left + 1, r.top + 1, r.right - 2, r.top + 2, C_WHITE);
}
static void EtchedLine(HDC dc, int l, int r, int y) { Fill(dc, l, y, r, y + 1, C_SHADOW); Fill(dc, l, y + 1, r, y + 2, C_WHITE); }

static COLORREF ArtColor(char c) {
    switch (c) {
    case 'K': return C_BLACK; case 'W': case 'w': return C_WHITE; case 'L': return C_FACE; case 'D': return C_SHADOW;
    case 'H': return C_LIGHT; case 'G': return RGB(0, 224, 0); case 'g': return RGB(0, 112, 0);
    case 'Y': return RGB(255, 255, 128); case 'O': return RGB(192, 160, 0); case 'B': return C_NAVY; case 'R': return RGB(128, 64, 0);
    }
    return CLR_INVALID;
}
static void Art(HDC dc, const char *const *rows, int n, int x, int y, int s, bool gray = false) {
    for (int r = 0; r < n; r++)
        for (int c = 0; rows[r][c]; c++) {
            COLORREF col = ArtColor(rows[r][c]);
            if (col == CLR_INVALID) continue;
            if (gray) col = (rows[r][c] == 'K' || rows[r][c] == 'g' || rows[r][c] == 'D') ? C_SHADOW : C_LIGHT;
            Fill(dc, x + c * s, y + r * s, x + (c + 1) * s, y + (r + 1) * s, col);
        }
}
static void Text(HDC dc, const std::wstring &s, RECT r, HFONT f, COLORREF c, UINT fmt) {
    SelectObject(dc, f);
    SetTextColor(dc, c);
    SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, s.c_str(), (int)s.size(), &r, fmt | DT_NOCLIP);
}
static void GrayText(HDC dc, const std::wstring &s, RECT r, HFONT f, UINT fmt) {
    RECT w = r; OffsetRect(&w, 1, 1);
    Text(dc, s, w, f, C_WHITE, fmt);
    Text(dc, s, r, f, C_SHADOW, fmt);
}
static void FocusRect(HDC dc, RECT r) {
    for (int x = r.left; x < r.right; x += 2) { Fill(dc, x, r.top, x + 1, r.top + 1, C_BLACK); Fill(dc, x, r.bottom - 1, x + 1, r.bottom, C_BLACK); }
    for (int y = r.top; y < r.bottom; y += 2) { Fill(dc, r.left, y, r.left + 1, y + 1, C_BLACK); Fill(dc, r.right - 1, y, r.right, y + 1, C_BLACK); }
}
static void GroupBox(HDC dc, RECT r, const wchar_t *title) {
    Etched(dc, r);
    SIZE s; SelectObject(dc, fUiBold); GetTextExtentPoint32W(dc, title, (int)wcslen(title), &s);
    Fill(dc, r.left + 7, r.top - 10, r.left + 13 + s.cx, r.top + 10, C_FACE);
    Text(dc, title, RECT{r.left + 10, r.top - 10, r.right, r.top + 10}, fUiBold, C_BLACK, DT_VCENTER | DT_SINGLELINE);
}

static const char *const CHECK[7] = {"      K", "     KK", "K   KKK", "KK KKK ", "KKKKK  ", " KKK   ", "  K    "};

// 5x7 block font for the banner (same shapes as tools/make-social-preview.py)
static const char *Glyph(wchar_t ch) {
    switch (ch) {
    case 'A': return "01110100011000111111100011000110001";
    case 'C': return "01110100011000010000100001000101110";
    case 'I': return "01110001000010000100001000010001110";
    case 'L': return "10000100001000010000100001000011111";
    case 'N': return "10001100011100110101100111000110001";
    case 'O': return "01110100011000110001100011000101110";
    case 'P': return "11110100011000111110100001000010000";
    case 'R': return "11110100011000111110101001001010001";
    case 'T': return "11111001000010000100001000010000100";
    case 'W': return "10001100011000110101101011010101010";
    case '-': return "00000000000000001110000000000000000";
    }
    return "00000000000000000000000000000000000";
}
static void BlockText(HDC dc, const wchar_t *s, int x, int y, int block, int advance, COLORREF c, COLORREF shade) {
    for (; *s; s++, x += advance) {
        const char *g = Glyph(*s);
        for (int i = 0; i < 35; i++) {
            if (g[i] != '1') continue;
            int px = x + (i % 5) * block, py = y + (i / 5) * block;
            if (shade != CLR_INVALID) Fill(dc, px + 1, py + 1, px + block + 1, py + block + 1, shade);
            Fill(dc, px, py, px + block, py + block, c);
        }
    }
}

// ---------------------------------------------------------------- banner (digital rain, title, perspective grid)
struct Drop { int x, head, len, speed; };  // head in 1/4 rows, speed in 1/4 rows per tick
static std::vector<Drop> g_drops;
static unsigned g_tick = 0;
static unsigned Rand() { g_seed = g_seed * 1664525u + 1013904223u; return g_seed >> 8; }

static void InitRain() {
    // Heads start anywhere in the sky, so the rain is already falling on the first frame.
    for (int x = BANNER.left + 4; x < BANNER.right - 4; x += 7)
        g_drops.push_back({x, (int)(Rand() % 80) - 20, 5 + (int)(Rand() % 8), 1 + (int)(Rand() % 3)});
}
static void StepRain() {
    g_tick++;
    for (auto &d : g_drops) {
        d.head += d.speed;
        if (d.head / 4 - d.len > 14) { d.head = -(int)(Rand() % 40); d.len = 5 + Rand() % 8; d.speed = 1 + Rand() % 3; }
    }
}
// A 3x5 glyph that stays in its cell and only changes now and then.
static unsigned CellGlyph(int x, int row, unsigned epoch) {
    unsigned h = (unsigned)x * 73856093u ^ (unsigned)row * 19349663u ^ epoch * 83492791u;
    h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
    return (h & 0x7FFF) | 0x12;
}
static void DrawBanner(HDC dc) {
    const int L = BANNER.left, T = BANNER.top, R = BANNER.right, B = BANNER.bottom, horizon = T + 84;
    Fill(dc, L, T, R, B, C_BLACK);
    HRGN clip = CreateRectRgn(L, T, R, horizon);
    SelectClipRgn(dc, clip);
    for (auto &d : g_drops)
        for (int i = 0; i < d.len; i++) {
            int row = d.head / 4 - i, y = T + row * 6;
            if (row < 0 || y >= horizon) continue;
            int level = 200 - i * 170 / d.len;
            COLORREF c = i == 0 ? RGB(180, 255, 180) : RGB(0, std::max(40, level), 0);
            unsigned bits = CellGlyph(d.x, row, i == 0 ? g_tick : (g_tick + d.x) / 40);
            for (int k = 0; k < 15; k++)
                if (bits & (1u << k)) Fill(dc, d.x + k % 3, y + k / 3, d.x + k % 3 + 1, y + k / 3 + 1, c);
        }
    DeleteObject(clip);
    clip = CreateRectRgn(L, horizon, R, B);  // perspective grid, kept inside the banner
    SelectClipRgn(dc, clip);
    const int cx = (L + R) / 2;
    for (int i = 0; i < 9; i++) {
        int y = horizon + (i * i * (B - horizon)) / 64;
        if (y >= B) break;
        Fill(dc, L, y, R, y + 1, RGB(0, 90 + i * 18, 0));
    }
    HPEN pen = CreatePen(PS_SOLID, 1, RGB(0, 160, 0));
    HGDIOBJ old = SelectObject(dc, pen);
    for (int k = -12; k <= 12; k++) {
        MoveToEx(dc, cx + k * 6, horizon, nullptr);
        LineTo(dc, cx + k * 60, B + 40);
    }
    SelectObject(dc, old);
    DeleteObject(pen);
    SelectClipRgn(dc, nullptr);
    DeleteObject(clip);
    Fill(dc, L, horizon, R, horizon + 1, RGB(0, 200, 0));
    // title
    const int block = 5, adv = 5 * block + 6, word = 8 * adv - 6;
    BlockText(dc, L"TWINPORT", cx - word / 2, T + 25, block, adv, RGB(96, 255, 96), RGB(0, 90, 0));
    const int adv2 = 18, word2 = 11 * adv2 - 8;
    int x2 = cx - word2 / 2, y2 = T + 64;
    Fill(dc, x2 - 40, y2 + 6, x2 - 10, y2 + 8, RGB(160, 255, 160));
    Fill(dc, x2 + word2 + 10, y2 + 6, x2 + word2 + 40, y2 + 8, RGB(160, 255, 160));
    BlockText(dc, L"LOCAL CO-OP", x2, y2, 2, adv2, RGB(200, 255, 200), CLR_INVALID);
}

// ---------------------------------------------------------------- controllers: XInput and the shared files
// Device values (twinport.h): -1 auto, 0 none, 1 keyboard, 2-5 = XInput pad 0-3. The app assigns players 1 and 2.
typedef DWORD(WINAPI *XInputGetStateFn)(DWORD, XINPUT_STATE *);
typedef DWORD(WINAPI *XInputSetStateFn)(DWORD, XINPUT_VIBRATION *);
typedef DWORD(WINAPI *XInputBatteryFn)(DWORD, BYTE, XINPUT_BATTERY_INFORMATION *);
static XInputGetStateFn g_xinput;
static XInputSetStateFn g_xinputSet;
static XInputBatteryFn g_xinputBattery;
static XINPUT_STATE g_ps[4];
static int g_conn[4];
static bool g_resp[4], g_prevA[4];
static BYTE g_kind[4];
static twinport_config g_cfg = {{-1, -1, -1, -1}}, g_live;
static int g_cfgState = 0;  // 0 not saved yet, 1 read, 2 present but invalid (last good choice kept)
static bool g_liveValid;
static unsigned long g_livePid;
static HWND g_ctl;
static int g_assignFor = -1, g_vibStep = -1, g_ctlHot = -1, g_ctlPressed = -1;
static DWORD g_assignStart, g_lastFullScan;
static std::wstring g_ctlMsg;

static std::string Utf8(const std::wstring &w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}
static std::string SharedPath(const char *name) { return Utf8(g_dir) + "\\" + name; }

static bool LoadXInput() {
    if (g_xinput) return true;
    HMODULE m = LoadLibraryExW(L"xinput1_4.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!m) return false;
    g_xinput = (XInputGetStateFn)GetProcAddress(m, "XInputGetState");
    g_xinputSet = (XInputSetStateFn)GetProcAddress(m, "XInputSetState");
    g_xinputBattery = (XInputBatteryFn)GetProcAddress(m, "XInputGetBatteryInformation");
    return g_xinput != nullptr;
}
// Returns true when a pad appeared, vanished or answered for the first time. Empty slots are slow to query.
static bool ScanPads(bool emptySlotsToo) {
    bool changed = false;
    for (DWORD i = 0; i < XUSER_MAX_COUNT; i++) {
        if (!emptySlotsToo && !g_conn[i]) continue;
        XINPUT_STATE s{};
        int c = g_xinput(i, &s) == ERROR_SUCCESS;
        if (c != g_conn[i]) {
            changed = true;
            g_resp[i] = false;
            XINPUT_BATTERY_INFORMATION b{};
            g_kind[i] = c && g_xinputBattery && g_xinputBattery(i, BATTERY_DEVTYPE_GAMEPAD, &b) == ERROR_SUCCESS ? b.BatteryType : BATTERY_TYPE_UNKNOWN;
        } else if (c && s.dwPacketNumber != g_ps[i].dwPacketNumber && !g_resp[i]) {
            changed = true;
            g_resp[i] = true;
        }
        g_conn[i] = c;
        g_ps[i] = c ? s : XINPUT_STATE{};
    }
    return changed;
}
static void ReadConfig() {
    std::string path = SharedPath(TWINPORT_CONFIG_FILE);
    if (twinport_read_config(path.c_str(), &g_cfg)) g_cfgState = 1;
    else g_cfgState = GetFileAttributesW((g_dir + L"\\" TEXT(TWINPORT_CONFIG_FILE)).c_str()) == INVALID_FILE_ATTRIBUTES ? 0 : 2;
}
static void SaveConfig() {
    std::string path = SharedPath(TWINPORT_CONFIG_FILE);
    if (twinport_write_config(path.c_str(), &g_cfg)) g_cfgState = 1;
    else Log(L"[!!] Could not save " TEXT(TWINPORT_CONFIG_FILE), C_TERM_ERR);
}
// The live file counts only while the process that wrote it is running.
// shortcut: a crashed game leaves its file behind, and Windows may reuse its PID later; games clear it on exit.
static void ReadLive() {
    std::string path = SharedPath(TWINPORT_LIVE_FILE);
    unsigned long pid = 0;
    twinport_config live;
    bool ok = false;
    if (twinport_read_live(path.c_str(), &pid, &live)) {
        HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, (DWORD)pid);
        DWORD code = 0;
        if (p) { ok = GetExitCodeProcess(p, &code) && code == STILL_ACTIVE; CloseHandle(p); }
    }
    if (ok != g_liveValid || (ok && pid != g_livePid))
        Log(ok ? L"[OK] Game linked (PID " + std::to_wstring(pid) + L")" : L"[--] Game left", ok ? C_TERM : C_TERM_DIM);
    g_liveValid = ok;
    g_livePid = ok ? pid : 0;
    if (ok) g_live = live;
}
static int Slot(int p) { return twinport_pad_for(&g_cfg, p, g_conn); }
static int Effective(int p) { int s = Slot(p); return s >= 0 ? s + TWINPORT_PAD0 : g_cfg.device[p]; }
static std::wstring DeviceName(int v) {
    if (v >= TWINPORT_PAD0) return L"Pad " + std::to_wstring(v - 1);
    return v == TWINPORT_KEYBOARD ? L"Keyboard" : v == TWINPORT_NONE ? L"None" : L"Auto";
}
static std::wstring PlayerText(int p) {
    if (!g_xinput) return L"XInput unavailable";
    int v = g_cfg.device[p], s = Slot(p);
    std::wstring t = v == TWINPORT_NONE || v == TWINPORT_KEYBOARD ? DeviceName(v)
                   : s < 0 ? L"Waiting for a pad"
                   : DeviceName(s + TWINPORT_PAD0) + (g_conn[s] ? L": Connected" : L": Disconnected");
    if (g_liveValid) t += g_live.device[p] == Effective(p) ? L", in game" : L", game: " + DeviceName(g_live.device[p]);
    return t;
}
static void PollPads() {
    if (!LoadXInput()) return;
    twinport_config before = g_cfg, liveBefore = g_live;
    bool linkedBefore = g_liveValid;
    bool changed = ScanPads(true);
    ReadConfig();
    ReadLive();
    changed = changed || memcmp(&before, &g_cfg, sizeof before) || memcmp(&liveBefore, &g_live, sizeof g_live) || linkedBefore != g_liveValid;
    int n = 0;
    for (int c : g_conn) n += c;
    if (n != g_pads) {
        g_pads = n;
        Log(L"[OK] " + std::to_wstring(n) + (n == 1 ? L" controller detected" : L" controllers detected"));
    }
    if (changed) { InvalidateRect(g_main, nullptr, FALSE); if (g_ctl) InvalidateRect(g_ctl, nullptr, FALSE); }
}
static void Assigned(const std::wstring &what) {
    SaveConfig();
    g_ctlMsg = what + (g_liveValid ? L" Saved: the game switches within a second." : L" Saved.");
    Log(L"[OK] " + what);
    InvalidateRect(g_main, nullptr, FALSE);
}
static void SwapPlayers() {
    g_assignFor = -1;
    int a = Effective(0), b = Effective(1);
    g_cfg.device[0] = b;
    g_cfg.device[1] = a;
    Assigned(L"Players swapped: Player 1 = " + DeviceName(b) + L", Player 2 = " + DeviceName(a) + L".");
}

// ---------------------------------------------------------------- main window painting
static void SmallButton(HDC dc, RECT r, const std::wstring &label, bool down, bool focus) {
    Fill(dc, r.left, r.top, r.right, r.bottom, C_FACE);
    if (down) Pushed(dc, r); else Raised(dc, r);
    RECT t = r; if (down) OffsetRect(&t, 1, 1);
    Text(dc, label, t, fUi, C_BLACK, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    if (focus) FocusRect(dc, Inset(r, 3));
}
static void DrawBigButton(HDC dc, int id, const wchar_t *label, const char *const *art) {
    RECT r = CtlRect(id);
    bool def = id == ID_CONTROLLERS, down = g_pressed == id && g_hot == id, en = Enabled(id);
    Fill(dc, r.left, r.top, r.right, r.bottom, C_FACE);
    RECT b = r;
    if (def) { Frame(dc, r, C_BLACK, C_BLACK); b = Inset(r, 1); }
    if (down) Pushed(dc, b); else Raised(dc, b);
    int off = down ? 1 : 0;
    SelectObject(dc, fButton);
    SIZE sz; GetTextExtentPoint32W(dc, label, (int)wcslen(label), &sz);
    int total = 32 + 10 + sz.cx, x = (r.left + r.right - total) / 2 + off, y = (r.top + r.bottom) / 2 + off;
    Art(dc, art, 16, x, y - 16, 2, !en);
    RECT t{x + 42, y - sz.cy / 2, x + 42 + sz.cx + 2, y + sz.cy / 2 + 2};
    if (en) Text(dc, label, t, fButton, C_BLACK, DT_LEFT | DT_SINGLELINE);
    else GrayText(dc, label, t, fButton, DT_LEFT | DT_SINGLELINE);
    if (g_focus == id) FocusRect(dc, Inset(r, 5));
}
static void DrawCaptionButton(HDC dc, int id) {
    RECT r = CtlRect(id);
    Fill(dc, r.left, r.top, r.right, r.bottom, C_FACE);
    bool down = g_pressed == id && g_hot == id;
    if (down) Pushed(dc, r); else Raised(dc, r);
    int o = down ? 1 : 0, x = r.left + 7 + o, y = r.top + 5 + o;
    COLORREF c = Enabled(id) ? C_BLACK : C_SHADOW;
    if (id == ID_MIN) Fill(dc, x, y + 8, x + 8, y + 10, c);
    if (id == ID_MAX) { Frame(dc, RECT{x - 1, y - 1, x + 10, y + 10}, c, c); Fill(dc, x - 1, y, x + 10, y + 1, c); }
    if (id == ID_CLOSE)
        for (int i = 0; i < 8; i++) { Fill(dc, x + i, y + i, x + i + 2, y + i + 1, c); Fill(dc, x + 7 - i, y + i, x + 9 - i, y + i + 1, c); }
    if (!Enabled(id) && id == ID_MAX) { Frame(dc, RECT{x, y, x + 11, y + 11}, C_WHITE, C_WHITE); Frame(dc, RECT{x - 1, y - 1, x + 10, y + 10}, C_SHADOW, C_SHADOW); Fill(dc, x - 1, y, x + 10, y + 1, C_SHADOW); }
}
static void DrawConsole(HDC dc) {
    RECT r = CtlRect(ID_CONSOLE);
    Sunken(dc, r);
    Fill(dc, r.left + 2, r.top + 2, r.right - 2, r.bottom - 2, C_BLACK);
    const int lh = 18, x = r.left + 10, top = r.top + 8;
    const int rows = (r.bottom - r.top - 16) / lh - 1;  // last row is the prompt
    int last = (int)g_console.size() - g_scroll, first = std::max(0, last - rows);
    HRGN clip = CreateRectRgn(r.left + 2, r.top + 2, r.right - 2, r.bottom - 2);
    SelectClipRgn(dc, clip);
    for (int i = first, row = 0; i < last; i++, row++) {
        RECT t{x, top + row * lh, r.right - 6, top + row * lh + lh};
        Text(dc, g_console[i].text, t, fTerm, g_console[i].color, DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    }
    RECT p{x, top + rows * lh, r.right - 6, top + rows * lh + lh};
    Text(dc, L">", p, fTerm, C_TERM, DT_SINGLELINE);
    if (g_cursorOn) Fill(dc, x + 10, p.top + 13, x + 20, p.top + 15, C_TERM);
    SelectClipRgn(dc, nullptr);
    DeleteObject(clip);
}
static void Field(HDC dc, int y, const wchar_t *label, const std::wstring &value, HFONT f = fUi, COLORREF c = C_BLACK) {
    Text(dc, label, RECT{27, y, 100, y + 22}, fUi, C_BLACK, DT_VCENTER | DT_SINGLELINE);
    Sunken(dc, RECT{102, y, 278, y + 22});
    Fill(dc, 104, y + 2, 276, y + 20, C_WHITE);
    Text(dc, value, RECT{108, y, 274, y + 22}, f, c, DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
}

static void PaintMain(HDC dc) {
    Fill(dc, 0, 0, W, H, C_FACE);
    Raised(dc, RECT{0, 0, W, H});
    // caption
    Fill(dc, 3, 3, W - 3, 29, C_NAVY);
    Art(dc, ART_COMPUTER, 16, 10, 8, 1);
    Text(dc, L"TwinPort - Local Co-op Kit", RECT{34, 3, 560, 29}, fTitle, C_WHITE, DT_VCENTER | DT_SINGLELINE);
    for (int id : {ID_MIN, ID_MAX, ID_CLOSE}) DrawCaptionButton(dc, id);
    // menu bar
    for (int i = 0; i < MENUS; i++) {
        RECT r = CtlRect(ID_MENU0 + i);
        bool open = g_menuOpen == i;
        if (open) Pushed(dc, r);
        else if (g_hot == ID_MENU0 + i && g_menuOpen < 0) Frame(dc, r, C_WHITE, C_SHADOW);
        RECT t = r; if (open) OffsetRect(&t, 1, 1);
        Text(dc, MENU_NAMES[i], t, fUi, C_BLACK, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    Etched(dc, RECT{5, 60, 671, 438});
    // players
    GroupBox(dc, RECT{17, 82, 286, 186}, L"Players");
    for (int p = 0; p < 2; p++) Field(dc, 96 + p * 26, p ? L"Player 2:" : L"Player 1:", PlayerText(p));
    SmallButton(dc, CtlRect(ID_SWAP), L"Swap Players", g_pressed == ID_SWAP && g_hot == ID_SWAP, g_focus == ID_SWAP);
    // game link
    GroupBox(dc, RECT{17, 208, 286, 335}, L"Game link");
    if (g_liveValid) Field(dc, 224, L"Game:", L"Linked (PID " + std::to_wstring(g_livePid) + L")", fUiBold, C_GREEN);
    else Field(dc, 224, L"Game:", L"Waiting for a game", fUiBold, C_BLACK);
    Field(dc, 252, L"Controllers:", !g_xinput ? L"XInput unavailable" : std::to_wstring(std::max(0, g_pads)) + L" connected");
    Field(dc, 280, L"Config:", g_cfgState == 1 ? L"twinport.cfg" : g_cfgState == 2 ? L"twinport.cfg (invalid)" : L"Not saved yet (auto)",
          fUi, g_cfgState == 2 ? RGB(160, 0, 0) : C_BLACK);
    Text(dc, L"Players 3 and 4 stay on auto.", RECT{27, 306, 280, 328}, fSmall, C_SHADOW, DT_VCENTER | DT_SINGLELINE);
    // right side
    DrawBanner(dc);
    Sunken(dc, RECT{BANNER.left - 2, BANNER.top - 2, BANNER.right + 2, BANNER.bottom + 2});
    DrawConsole(dc);
    EtchedLine(dc, 17, 660, 345);
    DrawBigButton(dc, ID_CONTROLLERS, L"Pads", ART_PAD);
    DrawBigButton(dc, ID_FOLDER, L"Folder", ART_FOLDER);
    DrawBigButton(dc, ID_GUIDE, L"Guide", ART_TOOLS);
    DrawBigButton(dc, ID_EXIT, L"Exit", ART_EXIT);
    // status bar
    Frame(dc, RECT{5, 442, 492, 465}, C_SHADOW, C_WHITE);
    Frame(dc, RECT{496, 442, 671, 465}, C_SHADOW, C_WHITE);
    Text(dc, L"Build " VERSION_TEXT L"     Two controllers. One world.", RECT{12, 442, 490, 465}, fSmall, C_BLACK, DT_VCENTER | DT_SINGLELINE);
    Text(dc, g_liveValid ? L"Game linked" : L"No game", RECT{503, 442, 650, 465}, fSmall, C_BLACK, DT_VCENTER | DT_SINGLELINE);
    for (int i = 0; i < 3; i++)  // size grip: three white/gray diagonal pairs, as in Windows 95
        for (int k = 0; k < 12 - i * 4; k++) {
            int x = 658 + i * 4 + k, y = 464 - k;
            Fill(dc, x, y, x + 1, y + 1, C_WHITE);
            Fill(dc, x + 1, y, x + 2, y + 1, C_SHADOW);
            Fill(dc, x + 2, y, x + 3, y + 1, C_SHADOW);
        }
}

// Render a 1x painter into the window, scaled by g_scale.
template <class F> static void Present(HWND hwnd, int w, int h, F paint) {
    PAINTSTRUCT ps;
    HDC wdc = BeginPaint(hwnd, &ps);
    HDC mem = CreateCompatibleDC(wdc);
    HBITMAP bmp = CreateCompatibleBitmap(wdc, w, h);
    HGDIOBJ old = SelectObject(mem, bmp);
    paint(mem);
    StretchBlt(wdc, 0, 0, w * g_scale, h * g_scale, mem, 0, 0, w, h, SRCCOPY);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
    EndPaint(hwnd, &ps);
}

// ---------------------------------------------------------------- popup menus
struct Item { std::wstring text; int cmd; bool checked, disabled, sep; };
static std::vector<Item> g_items;
static int g_sel = -1, g_popupW = 0, g_popupH = 0;
static const int ITEM_H = 20, SEP_H = 8;

static int ItemTop(int i) { int y = 3; for (int k = 0; k < i; k++) y += g_items[k].sep ? SEP_H : ITEM_H; return y; }
static int ItemAt(POINT p) {
    if (p.x < 0 || p.x >= g_popupW) return -1;
    for (int i = 0; i < (int)g_items.size(); i++) {
        int t = ItemTop(i), h = g_items[i].sep ? SEP_H : ITEM_H;
        if (p.y >= t && p.y < t + h) return g_items[i].sep ? -1 : i;
    }
    return -1;
}
static void ClosePopup() {
    if (!g_popup) return;
    HWND p = g_popup;
    g_popup = nullptr;
    if (GetCapture() == p) ReleaseCapture();
    DestroyWindow(p);
    g_menuOpen = -1;
    g_pressed = 0;
    InvalidateRect(g_main, nullptr, FALSE);
}
static void Execute(int i) {
    if (i < 0 || i >= (int)g_items.size() || g_items[i].disabled || g_items[i].sep) return;
    int cmd = g_items[i].cmd;
    ClosePopup();
    PostMessageW(g_main, WM_COMMAND, cmd, 0);
}
static void OpenPopup(std::vector<Item> items, int x, int y, int minWidth) {
    ClosePopup();
    g_items = std::move(items);
    HDC dc = GetDC(g_main);
    SelectObject(dc, fUi);
    int w = minWidth;
    for (auto &it : g_items) {
        SIZE s; GetTextExtentPoint32W(dc, it.text.c_str(), (int)it.text.size(), &s);
        w = std::max(w, (int)s.cx + 48);
    }
    ReleaseDC(g_main, dc);
    g_popupW = w;
    g_popupH = ItemTop((int)g_items.size()) + 3;
    g_sel = -1;
    POINT p{x * g_scale, y * g_scale};
    ClientToScreen(g_main, &p);
    g_popup = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"TwinPortPopup", L"", WS_POPUP, p.x, p.y,
                              g_popupW * g_scale, g_popupH * g_scale, g_main, nullptr, g_inst, nullptr);
    DWM_WINDOW_CORNER_PREFERENCE corner = DWMWCP_DONOTROUND;
    DwmSetWindowAttribute(g_popup, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof corner);
    ShowWindow(g_popup, SW_SHOWNOACTIVATE);
    SetCapture(g_popup);
}
static void PaintPopup(HDC dc) {
    Fill(dc, 0, 0, g_popupW, g_popupH, C_FACE);
    Raised(dc, RECT{0, 0, g_popupW, g_popupH});
    for (int i = 0; i < (int)g_items.size(); i++) {
        auto &it = g_items[i];
        int t = ItemTop(i);
        if (it.sep) { EtchedLine(dc, 3, g_popupW - 3, t + 3); continue; }
        bool sel = i == g_sel && !it.disabled;
        if (sel) Fill(dc, 3, t, g_popupW - 3, t + ITEM_H, C_NAVY);
        RECT r{22, t, g_popupW - 6, t + ITEM_H};
        if (it.disabled) GrayText(dc, it.text, r, fUi, DT_VCENTER | DT_SINGLELINE);
        else Text(dc, it.text, r, fUi, sel ? C_WHITE : C_BLACK, DT_VCENTER | DT_SINGLELINE);
        if (it.checked) Art(dc, CHECK, 7, 9, t + 6, 1, false);
        if (it.checked && sel) for (int k = 0; k < 7; k++) for (int c = 0; CHECK[k][c]; c++) if (CHECK[k][c] == 'K') Fill(dc, 9 + c, t + 6 + k, 10 + c, t + 7 + k, C_WHITE);
    }
}
static void MovePopupSel(int dir) {
    int n = (int)g_items.size();
    for (int k = 0, i = g_sel; k < n; k++) {
        i = (i + dir + n) % n;
        if (i < 0) i = 0;
        if (!g_items[i].sep && !g_items[i].disabled) { g_sel = i; break; }
    }
    InvalidateRect(g_popup, nullptr, FALSE);
}
static void OpenMenu(int i) {
    std::vector<Item> items;
    switch (i) {
    case 0:
        items = {{L"Open shared folder", CMD_OPEN_FOLDER, false, false, false},
                 {L"", 0, false, false, true},
                 {L"Exit", CMD_EXIT, false, false, false}};
        break;
    case 1:
        items = {{L"Game Controllers...", CMD_CONTROLLERS, false, !g_xinput, false},
                 {L"Refresh", CMD_REFRESH, false, false, false}};
        break;
    case 2:
        items = {{L"Read me", CMD_README, false, false, false},
                 {L"Integration guide", CMD_GUIDE, false, false, false},
                 {L"", 0, false, false, true},
                 {L"About TwinPort...", CMD_ABOUT, false, false, false}};
        break;
    }
    RECT r = CtlRect(ID_MENU0 + i);
    g_menuOpen = i;
    OpenPopup(items, r.left, r.bottom, 150);
}

static LRESULT CALLBACK PopupProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_PAINT: Present(h, g_popupW, g_popupH, PaintPopup); return 0;
    case WM_MOUSEMOVE: {
        POINT p{GET_X_LPARAM(l) / g_scale, GET_Y_LPARAM(l) / g_scale};
        int s = ItemAt(p);
        if (s != g_sel && (s < 0 || !g_items[s].disabled)) { g_sel = s; InvalidateRect(h, nullptr, FALSE); }
        if (g_menuOpen >= 0) {  // slide across the menu bar
            POINT q{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
            MapWindowPoints(h, g_main, &q, 1);
            q.x /= g_scale; q.y /= g_scale;
            int hit = HitTest(q);
            if (hit >= ID_MENU0 && hit < ID_MENU0 + MENUS && hit - ID_MENU0 != g_menuOpen) OpenMenu(hit - ID_MENU0);
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        POINT p{GET_X_LPARAM(l) / g_scale, GET_Y_LPARAM(l) / g_scale};
        int s = ItemAt(p);
        if (s >= 0) Execute(s);
        return 0;
    }
    case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: {
        POINT p{GET_X_LPARAM(l) / g_scale, GET_Y_LPARAM(l) / g_scale};
        if (p.x < 0 || p.y < 0 || p.x >= g_popupW || p.y >= g_popupH) ClosePopup();
        return 0;
    }
    case WM_CAPTURECHANGED:
        if (g_popup == h && (HWND)l != h) PostMessageW(g_main, WM_APP_POPUP_CLOSED, 0, 0);
        return 0;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    }
    return DefWindowProcW(h, m, w, l);
}

// ---------------------------------------------------------------- About box
static const int AW = 330, AH = 236;
static int g_aboutHot = 0, g_aboutPressed = 0;
static const RECT ABOUT_OK = {125, 170, 205, 194}, ABOUT_CLOSE = {AW - 22, 6, AW - 6, 20};

static void PaintAbout(HDC dc) {
    Fill(dc, 0, 0, AW, AH, C_FACE);
    Raised(dc, RECT{0, 0, AW, AH});
    Fill(dc, 3, 3, AW - 3, 23, C_NAVY);
    Text(dc, L"About TwinPort", RECT{8, 3, AW - 30, 23}, fUiBold, C_WHITE, DT_VCENTER | DT_SINGLELINE);
    RECT c = ABOUT_CLOSE;
    bool down = g_aboutPressed == 2 && g_aboutHot == 2;
    Fill(dc, c.left, c.top, c.right, c.bottom, C_FACE);
    if (down) Pushed(dc, c); else Raised(dc, c);
    for (int i = 0; i < 6; i++) { int x = c.left + 4 + down, y = c.top + 3 + down; Fill(dc, x + i, y + i, x + i + 2, y + i + 1, C_BLACK); Fill(dc, x + 5 - i, y + i, x + 7 - i, y + i + 1, C_BLACK); }
    Art(dc, ART_COMPUTER, 16, 18, 38, 2);
    Text(dc, L"TwinPort", RECT{62, 36, AW - 10, 54}, fUiBold, C_BLACK, DT_SINGLELINE);
    Text(dc, L"Version " VERSION_TEXT, RECT{62, 54, AW - 10, 70}, fUi, C_BLACK, DT_SINGLELINE);
    Text(dc, L"Two controllers. One world.", RECT{62, 72, AW - 10, 88}, fUi, C_BLACK, DT_SINGLELINE);
    EtchedLine(dc, 62, AW - 14, 94);
    Text(dc, L"A local co-op controller kit for any game that reads twinport.cfg. MIT License: see LICENSE and INTEGRATION.md.",
         RECT{62, 100, AW - 14, 164}, fUi, C_BLACK, DT_LEFT | DT_WORDBREAK);
    bool okDown = g_aboutPressed == 1 && g_aboutHot == 1;
    Frame(dc, ABOUT_OK, C_BLACK, C_BLACK);
    if (okDown) Pushed(dc, Inset(ABOUT_OK, 1)); else Raised(dc, Inset(ABOUT_OK, 1));
    RECT t = ABOUT_OK; if (okDown) OffsetRect(&t, 1, 1);
    Text(dc, L"OK", t, fUi, C_BLACK, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    FocusRect(dc, Inset(ABOUT_OK, 4));
    Text(dc, L"A little experiment by Tadikwa.", RECT{0, AH - 22, AW - 8, AH - 6}, fSmall, C_SHADOW, DT_RIGHT | DT_SINGLELINE);
}
static void CloseAbout() {
    if (!g_about) return;
    EnableWindow(g_main, TRUE);
    DestroyWindow(g_about);
    g_about = nullptr;
    SetForegroundWindow(g_main);
}
static int AboutHit(LPARAM l) {
    POINT p{GET_X_LPARAM(l) / g_scale, GET_Y_LPARAM(l) / g_scale};
    if (PtInRect(&ABOUT_OK, p)) return 1;
    if (PtInRect(&ABOUT_CLOSE, p)) return 2;
    if (p.y < 23) return 3;
    return 0;
}
static LRESULT CALLBACK AboutProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_PAINT: Present(h, AW, AH, PaintAbout); return 0;
    case WM_NCHITTEST: {
        POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        ScreenToClient(h, &p);
        return AboutHit(MAKELPARAM(p.x, p.y)) == 3 ? HTCAPTION : HTCLIENT;
    }
    case WM_LBUTTONDOWN: g_aboutPressed = g_aboutHot = AboutHit(l); SetCapture(h); InvalidateRect(h, nullptr, FALSE); return 0;
    case WM_MOUSEMOVE: { int hot = AboutHit(l); if (hot != g_aboutHot) { g_aboutHot = hot; InvalidateRect(h, nullptr, FALSE); } return 0; }
    case WM_LBUTTONUP: {
        ReleaseCapture();
        int hit = AboutHit(l), was = g_aboutPressed;
        g_aboutPressed = 0;
        InvalidateRect(h, nullptr, FALSE);
        if (hit == was && (hit == 1 || hit == 2)) CloseAbout();
        return 0;
    }
    case WM_KEYDOWN: if (w == VK_RETURN || w == VK_ESCAPE || w == VK_SPACE) CloseAbout(); return 0;
    case WM_CLOSE: CloseAbout(); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
static void ShowAbout() {
    if (g_about) return;
    RECT r; GetWindowRect(g_main, &r);
    int w = AW * g_scale, h = AH * g_scale;
    g_about = CreateWindowExW(0, L"TwinPortAbout", L"About TwinPort", WS_POPUP | WS_SYSMENU,
                              (r.left + r.right - w) / 2, (r.top + r.bottom - h) / 2, w, h, g_main, nullptr, g_inst, nullptr);
    DWM_WINDOW_CORNER_PREFERENCE corner = DWMWCP_DONOTROUND;
    DwmSetWindowAttribute(g_about, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof corner);
    EnableWindow(g_main, FALSE);
    ShowWindow(g_about, SW_SHOW);
}

// ---------------------------------------------------------------- Game Controllers window
static const int CW = 600, CH = 362;
static const RECT CTL_CLOSE = {CW - 22, 6, CW - 6, 20};
static const wchar_t *CTL_BUTTONS[] = {L"Assign Player 1", L"Assign Player 2", L"Swap Players", L"Test Vibration", L"Refresh", L"Close"};
static RECT CtlButton(int i) { return RECT{10 + i * 97, 328, 10 + i * 97 + 92, 352}; }

static void PadButton(HDC dc, RECT r, const wchar_t *label, bool down, COLORREF lit) {
    Fill(dc, r.left, r.top, r.right, r.bottom, down ? lit : C_FACE);
    if (down) Pushed(dc, r); else Raised(dc, r);
    Text(dc, label, r, fSmall, down ? C_WHITE : C_BLACK, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}
static void DrawPad(HDC dc, int x, int y, int slot) {
    static const XINPUT_GAMEPAD none{};
    bool live = slot >= 0 && g_conn[slot];
    const XINPUT_GAMEPAD &g = live ? g_ps[slot].Gamepad : none;
    auto on = [&](WORD b) { return (g.wButtons & b) != 0; };
    auto bar = [&](int l, BYTE v) {
        RECT r{l, y, l + 60, y + 9};
        Sunken(dc, r);
        Fill(dc, r.left + 2, r.top + 2, r.right - 2, r.bottom - 2, C_WHITE);
        Fill(dc, r.left + 2, r.top + 2, r.left + 2 + v * 56 / 255, r.bottom - 2, C_NAVY);
    };
    bar(x + 20, g.bLeftTrigger);
    bar(x + 186, g.bRightTrigger);
    PadButton(dc, RECT{x + 20, y + 12, x + 80, y + 26}, L"LB", on(XINPUT_GAMEPAD_LEFT_SHOULDER), C_NAVY);
    PadButton(dc, RECT{x + 186, y + 12, x + 246, y + 26}, L"RB", on(XINPUT_GAMEPAD_RIGHT_SHOULDER), C_NAVY);
    Raised(dc, RECT{x, y + 30, x + 266, y + 150});
    auto stick = [&](int cx, int cy, SHORT sx, SHORT sy, bool click) {
        RECT r{cx - 20, cy - 20, cx + 20, cy + 20};
        Sunken(dc, r);
        Fill(dc, r.left + 2, r.top + 2, r.right - 2, r.bottom - 2, click ? C_TERM_WARN : C_WHITE);
        Fill(dc, cx - 8, cy, cx + 9, cy + 1, C_LIGHT);
        Fill(dc, cx, cy - 8, cx + 1, cy + 9, C_LIGHT);
        int dx = sx * 14 / 32768, dy = -sy * 14 / 32768;
        Fill(dc, cx + dx - 3, cy + dy - 3, cx + dx + 4, cy + dy + 4, click ? C_TERM_ERR : C_BLACK);
    };
    stick(x + 50, y + 66, g.sThumbLX, g.sThumbLY, on(XINPUT_GAMEPAD_LEFT_THUMB));
    stick(x + 176, y + 118, g.sThumbRX, g.sThumbRY, on(XINPUT_GAMEPAD_RIGHT_THUMB));
    int cx = x + 90, cy = y + 118;
    PadButton(dc, RECT{cx - 6, cy - 19, cx + 7, cy - 6}, L"", on(XINPUT_GAMEPAD_DPAD_UP), C_NAVY);
    PadButton(dc, RECT{cx - 6, cy + 7, cx + 7, cy + 20}, L"", on(XINPUT_GAMEPAD_DPAD_DOWN), C_NAVY);
    PadButton(dc, RECT{cx - 19, cy - 6, cx - 6, cy + 7}, L"", on(XINPUT_GAMEPAD_DPAD_LEFT), C_NAVY);
    PadButton(dc, RECT{cx + 7, cy - 6, cx + 20, cy + 7}, L"", on(XINPUT_GAMEPAD_DPAD_RIGHT), C_NAVY);
    int ax = x + 216, ay = y + 70;
    PadButton(dc, RECT{ax - 7, ay - 22, ax + 8, ay - 7}, L"Y", on(XINPUT_GAMEPAD_Y), RGB(176, 144, 0));
    PadButton(dc, RECT{ax - 7, ay + 8, ax + 8, ay + 23}, L"A", on(XINPUT_GAMEPAD_A), RGB(0, 144, 0));
    PadButton(dc, RECT{ax - 22, ay - 7, ax - 7, ay + 8}, L"X", on(XINPUT_GAMEPAD_X), RGB(0, 0, 192));
    PadButton(dc, RECT{ax + 8, ay - 7, ax + 23, ay + 8}, L"B", on(XINPUT_GAMEPAD_B), RGB(192, 0, 0));
    PadButton(dc, RECT{x + 101, y + 58, x + 131, y + 71}, L"Back", on(XINPUT_GAMEPAD_BACK), C_NAVY);
    PadButton(dc, RECT{x + 135, y + 58, x + 165, y + 71}, L"Start", on(XINPUT_GAMEPAD_START), C_NAVY);
    std::wstring label = live ? DeviceName(slot + TWINPORT_PAD0) : L"Not connected";
    Text(dc, label, RECT{x + 96, y + 78, x + 170, y + 92}, fSmall, live ? C_BLACK : C_SHADOW, DT_CENTER | DT_SINGLELINE);
}
static void PaintControllers(HDC dc) {
    Fill(dc, 0, 0, CW, CH, C_FACE);
    Raised(dc, RECT{0, 0, CW, CH});
    Fill(dc, 3, 3, CW - 3, 23, C_NAVY);
    Text(dc, L"Game Controllers", RECT{8, 3, CW - 30, 23}, fUiBold, C_WHITE, DT_VCENTER | DT_SINGLELINE);
    RECT c = CTL_CLOSE;
    bool down = g_ctlPressed == 6 && g_ctlHot == 6;
    Fill(dc, c.left, c.top, c.right, c.bottom, C_FACE);
    if (down) Pushed(dc, c); else Raised(dc, c);
    for (int i = 0; i < 6; i++) { int x = c.left + 4 + down, y = c.top + 3 + down; Fill(dc, x + i, y + i, x + i + 2, y + i + 1, C_BLACK); Fill(dc, x + 5 - i, y + i, x + 7 - i, y + i + 1, C_BLACK); }
    for (int p = 0; p < 2; p++) {
        RECT box{10 + p * 294, 34, 296 + p * 294, 206};
        Etched(dc, box);
        int s = Slot(p), v = g_cfg.device[p];
        std::wstring title = L" Player " + std::to_wstring(p + 1) + L": " +
                             (v == TWINPORT_NONE || v == TWINPORT_KEYBOARD ? DeviceName(v) : s < 0 ? L"waiting" : DeviceName(s + TWINPORT_PAD0)) +
                             (v == TWINPORT_AUTO ? L" (auto) " : L" ");
        SIZE sz; SelectObject(dc, fUi); GetTextExtentPoint32W(dc, title.c_str(), (int)title.size(), &sz);
        Fill(dc, box.left + 8, box.top - 7, box.left + 8 + sz.cx, box.top + 7, C_FACE);
        Text(dc, title, RECT{box.left + 8, box.top - 7, box.right, box.top + 7}, fUi, C_BLACK, DT_VCENTER | DT_SINGLELINE);
        DrawPad(dc, box.left + 10, box.top + 14, s);
    }
    RECT list{10, 212, 590, 290};
    Sunken(dc, list);
    Fill(dc, list.left + 2, list.top + 2, list.right - 2, list.bottom - 2, C_WHITE);
    static const int COL[] = {16, 72, 160, 262, 392, 492};
    static const wchar_t *HEAD[] = {L"Slot", L"Windows", L"Input", L"Reported type", L"TwinPort", L"In game"};
    for (int k = 0; k < 6; k++) Text(dc, HEAD[k], RECT{COL[k], 215, COL[k] + 110, 229}, fUiBold, C_BLACK, DT_SINGLELINE);
    for (int i = 0; i < XUSER_MAX_COUNT; i++) {
        int y = 231 + i * 14;
        std::wstring kind = g_kind[i] == BATTERY_TYPE_WIRED ? L"wired" : g_kind[i] == BATTERY_TYPE_ALKALINE || g_kind[i] == BATTERY_TYPE_NIMH ? L"battery" : L"unknown";
        std::wstring who, game;
        for (int p = 0; p < 2; p++) {
            if (Slot(p) == i) who += (who.empty() ? L"Player " : L", ") + std::to_wstring(p + 1);
            if (g_liveValid && g_live.device[p] == i + TWINPORT_PAD0) game += (game.empty() ? L"Player " : L", ") + std::to_wstring(p + 1);
        }
        std::wstring cells[6] = {L"Pad " + std::to_wstring(i + 1), g_conn[i] ? L"Detected" : L"-",
                                 !g_conn[i] ? L"" : g_resp[i] ? L"Responding" : L"Press a button",
                                 g_conn[i] ? kind : L"", who, g_liveValid ? game : L""};
        for (int k = 0; k < 6; k++) Text(dc, cells[k], RECT{COL[k], y, COL[k] + 110, y + 14}, fUi, g_conn[i] || k == 0 ? C_BLACK : C_SHADOW, DT_SINGLELINE);
    }
    std::wstring msg = g_ctlMsg;
    if (msg.empty())
        msg = g_liveValid ? L"Game linked: changes apply within a second." : L"No game linked: the choice is used when a game starts.";
    Text(dc, msg, RECT{12, 296, 588, 320}, fUi, g_assignFor >= 0 ? C_NAVY : C_BLACK, DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    for (int i = 0; i < 6; i++) SmallButton(dc, CtlButton(i), CTL_BUTTONS[i], g_ctlPressed == i && g_ctlHot == i, i == 5);
}
static void Vibrate(int slot, bool on) {
    if (slot < 0 || !g_xinputSet) return;
    XINPUT_VIBRATION v{(WORD)(on ? 40000 : 0), (WORD)(on ? 40000 : 0)};
    g_xinputSet((DWORD)slot, &v);
}
static void VibrationStep() {
    int a = Slot(0), b = Slot(1);
    if (g_vibStep == 0) { Vibrate(a, true); g_ctlMsg = a < 0 ? L"Player 1 has no controller." : L"Vibrating Player 1 (" + DeviceName(a + TWINPORT_PAD0) + L")..."; }
    if (g_vibStep == 1) { Vibrate(a, false); Vibrate(b, true); g_ctlMsg = b < 0 ? L"Player 2 has no controller." : L"Vibrating Player 2 (" + DeviceName(b + TWINPORT_PAD0) + L")..."; }
    if (g_vibStep == 2) { Vibrate(b, false); g_vibStep = -1; KillTimer(g_ctl, 2); g_ctlMsg = L"Vibration test done."; return; }
    g_vibStep++;
}
static void CloseControllers() {
    if (!g_ctl) return;
    for (int i = 0; i < XUSER_MAX_COUNT; i++) if (g_conn[i]) Vibrate(i, false);
    g_vibStep = g_assignFor = -1;
    EnableWindow(g_main, TRUE);
    DestroyWindow(g_ctl);
    g_ctl = nullptr;
    SetForegroundWindow(g_main);
    InvalidateRect(g_main, nullptr, FALSE);
}
static void ControllerAction(int i) {
    if (i == 0 || i == 1) {
        g_assignFor = i;
        g_assignStart = GetTickCount();
        for (int k = 0; k < XUSER_MAX_COUNT; k++) g_prevA[k] = g_conn[k] && (g_ps[k].Gamepad.wButtons & XINPUT_GAMEPAD_A);
        g_ctlMsg = L"Press A on the controller for Player " + std::to_wstring(i + 1) + L" (Esc cancels).";
    } else if (i == 2) {
        SwapPlayers();
    } else if (i == 3) {
        if (g_vibStep < 0) { g_vibStep = 0; VibrationStep(); SetTimer(g_ctl, 2, 500, nullptr); }
    } else if (i == 4) {
        g_assignFor = -1;
        ScanPads(true);
        std::wstring released;
        for (int p = 0; p < 2; p++)
            if (g_cfg.device[p] >= TWINPORT_PAD0 && !g_conn[g_cfg.device[p] - TWINPORT_PAD0]) {
                g_cfg.device[p] = TWINPORT_AUTO;
                released += L" Player " + std::to_wstring(p + 1) + L" back to auto.";
            }
        int n = 0;
        for (int c : g_conn) n += c;
        if (!released.empty()) Assigned(std::to_wstring(n) + L" controller(s)." + released);
        else g_ctlMsg = std::to_wstring(n) + L" controller(s) detected.";
    } else if (i == 5 || i == 6) {
        CloseControllers();
        return;
    }
    InvalidateRect(g_ctl, nullptr, FALSE);
}
static void ControllersTick() {
    bool all = GetTickCount() - g_lastFullScan > 1000;
    if (all) g_lastFullScan = GetTickCount();
    if (ScanPads(all)) InvalidateRect(g_main, nullptr, FALSE);
    if (g_assignFor >= 0) {
        for (int k = 0; k < XUSER_MAX_COUNT && g_assignFor >= 0; k++) {
            bool a = g_conn[k] && (g_ps[k].Gamepad.wButtons & XINPUT_GAMEPAD_A);
            if (a && !g_prevA[k]) {
                int p = g_assignFor, other = 1 - p;
                g_assignFor = -1;
                if (g_cfg.device[other] == k + TWINPORT_PAD0)
                    g_ctlMsg = DeviceName(k + TWINPORT_PAD0) + L" is already Player " + std::to_wstring(other + 1) + L": use Swap Players.";
                else {
                    g_cfg.device[p] = k + TWINPORT_PAD0;
                    Assigned(L"Player " + std::to_wstring(p + 1) + L" = " + DeviceName(k + TWINPORT_PAD0) + L".");
                }
            }
            g_prevA[k] = a;
        }
        if (g_assignFor >= 0 && GetTickCount() - g_assignStart > 10000) { g_assignFor = -1; g_ctlMsg = L"No A press: assignment cancelled."; }
    }
    InvalidateRect(g_ctl, nullptr, FALSE);
}
static int ControllersHit(LPARAM l) {
    POINT p{GET_X_LPARAM(l) / g_scale, GET_Y_LPARAM(l) / g_scale};
    for (int i = 0; i < 6; i++) { RECT r = CtlButton(i); if (PtInRect(&r, p)) return i; }
    if (PtInRect(&CTL_CLOSE, p)) return 6;
    if (p.y < 23) return 7;
    return -1;
}
static LRESULT CALLBACK ControllersProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_PAINT: Present(h, CW, CH, PaintControllers); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_TIMER: if (w == 1) ControllersTick(); if (w == 2) VibrationStep(); return 0;
    case WM_NCHITTEST: {
        POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        ScreenToClient(h, &p);
        return ControllersHit(MAKELPARAM(p.x, p.y)) == 7 ? HTCAPTION : HTCLIENT;
    }
    case WM_LBUTTONDOWN: g_ctlPressed = g_ctlHot = ControllersHit(l); SetCapture(h); return 0;
    case WM_MOUSEMOVE: g_ctlHot = ControllersHit(l); return 0;
    case WM_LBUTTONUP: {
        ReleaseCapture();
        int hit = ControllersHit(l), was = g_ctlPressed;
        g_ctlPressed = -1;
        if (hit == was && hit >= 0 && hit <= 6) ControllerAction(hit);
        return 0;
    }
    case WM_KEYDOWN:
        if (w == VK_ESCAPE) { if (g_assignFor >= 0) { g_assignFor = -1; g_ctlMsg = L"Assignment cancelled."; } else CloseControllers(); }
        if (w == VK_RETURN) CloseControllers();
        return 0;
    case WM_CLOSE: CloseControllers(); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
static void ShowControllers() {
    if (g_ctl || !LoadXInput()) return;
    RECT r; GetWindowRect(g_main, &r);
    int w = CW * g_scale, h = CH * g_scale;
    g_ctlMsg.clear();
    g_ctl = CreateWindowExW(0, L"TwinPortPads", L"Game Controllers", WS_POPUP | WS_SYSMENU,
                            (r.left + r.right - w) / 2, (r.top + r.bottom - h) / 2, w, h, g_main, nullptr, g_inst, nullptr);
    DWM_WINDOW_CORNER_PREFERENCE corner = DWMWCP_DONOTROUND;
    DwmSetWindowAttribute(g_ctl, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof corner);
    PollPads();
    SetTimer(g_ctl, 1, 33, nullptr);
    EnableWindow(g_main, FALSE);
    ShowWindow(g_ctl, SW_SHOW);
}

// ---------------------------------------------------------------- commands
static void OpenPath(const std::wstring &path) {
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) { Log(L"[!!] Not found: " + path.substr(path.find_last_of(L'\\') + 1), C_TERM_WARN); return; }
    if ((INT_PTR)ShellExecuteW(g_main, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL) > 32) return;
    // No app is set for .md files on a fresh Windows: Notepad reads them fine.
    ShellExecuteW(g_main, L"open", L"notepad.exe", (L"\"" + path + L"\"").c_str(), nullptr, SW_SHOWNORMAL);
}
static void Command(int cmd) {
    switch (cmd) {
    case CMD_OPEN_FOLDER: OpenPath(g_dir); break;
    case CMD_EXIT: DestroyWindow(g_main); break;
    case CMD_CONTROLLERS: ShowControllers(); break;
    case CMD_REFRESH: PollPads(); Log(L"[OK] Refreshed"); break;
    case CMD_GUIDE: OpenPath(g_exeDir + L"\\INTEGRATION.md"); break;
    case CMD_README: OpenPath(g_exeDir + L"\\README.md"); break;
    case CMD_ABOUT: ShowAbout(); break;
    }
    InvalidateRect(g_main, nullptr, FALSE);
}
static void Activate(int id) {
    switch (id) {
    case ID_MIN: ShowWindow(g_main, SW_MINIMIZE); break;
    case ID_CLOSE: case ID_EXIT: Command(CMD_EXIT); break;
    case ID_SWAP: SwapPlayers(); break;
    case ID_CONTROLLERS: Command(CMD_CONTROLLERS); break;
    case ID_FOLDER: Command(CMD_OPEN_FOLDER); break;
    case ID_GUIDE: Command(CMD_GUIDE); break;
    }
    InvalidateRect(g_main, nullptr, FALSE);
}
static void MoveFocus(int dir) {
    int n = sizeof FOCUS_ORDER / sizeof *FOCUS_ORDER, at = 0;
    for (int i = 0; i < n; i++) if (FOCUS_ORDER[i] == g_focus) at = i;
    g_focus = FOCUS_ORDER[(at + dir + n) % n];
    InvalidateRect(g_main, nullptr, FALSE);
}

// ---------------------------------------------------------------- main window procedure
static LRESULT CALLBACK MainProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CREATE:
        g_main = h;
        g_focus = ID_CONTROLLERS;
        SetTimer(h, 1, 90, nullptr);   // banner rain
        SetTimer(h, 2, 530, nullptr);  // console cursor
        SetTimer(h, 3, 500, nullptr);  // controllers and shared files
        Log(L"TwinPort " VERSION_TEXT, C_TERM_DIM);
        if (g_badArg) Log(L"[!!] Folder not found: using the app folder", C_TERM_WARN);
        if (!LoadXInput()) Log(L"[!!] XInput is not available", C_TERM_ERR);
        PollPads();
        if (!g_liveValid) Log(L"[--] No game linked yet", C_TERM_DIM);
        return 0;
    case WM_TIMER:
        if (IsIconic(h)) return 0;
        if (w == 1) { StepRain(); RECT r{BANNER.left * g_scale, BANNER.top * g_scale, BANNER.right * g_scale, BANNER.bottom * g_scale}; InvalidateRect(h, &r, FALSE); }
        if (w == 2) { g_cursorOn = !g_cursorOn; RECT c = CtlRect(ID_CONSOLE); RECT r{c.left * g_scale, c.top * g_scale, c.right * g_scale, c.bottom * g_scale}; InvalidateRect(h, &r, FALSE); }
        if (w == 3 && !g_ctl) PollPads();
        return 0;
    case WM_PAINT: Present(h, W, H, PaintMain); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_NCHITTEST: {
        POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        ScreenToClient(h, &p);
        p.x /= g_scale; p.y /= g_scale;
        if (p.y >= 3 && p.y < 29 && p.x < 580) return HTCAPTION;
        return HTCLIENT;
    }
    case WM_MOUSEMOVE: {
        POINT p{GET_X_LPARAM(l) / g_scale, GET_Y_LPARAM(l) / g_scale};
        int hot = HitTest(p);
        if (hot != g_hot) { g_hot = hot; InvalidateRect(h, nullptr, FALSE); }
        TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, h, 0};
        TrackMouseEvent(&t);
        return 0;
    }
    case WM_MOUSELEAVE: g_hot = 0; InvalidateRect(h, nullptr, FALSE); return 0;
    case WM_LBUTTONDOWN: {
        POINT p{GET_X_LPARAM(l) / g_scale, GET_Y_LPARAM(l) / g_scale};
        int id = HitTest(p);
        if (id >= ID_MENU0 && id < ID_MENU0 + MENUS) { OpenMenu(id - ID_MENU0); return 0; }
        if (id == ID_CONSOLE || id == ID_NONE || !Enabled(id)) return 0;
        g_pressed = g_hot = id;
        for (int f : FOCUS_ORDER) if (f == id) g_focus = id;
        SetCapture(h);
        InvalidateRect(h, nullptr, FALSE);
        return 0;
    }
    case WM_LBUTTONUP: {
        if (GetCapture() == h) ReleaseCapture();
        POINT p{GET_X_LPARAM(l) / g_scale, GET_Y_LPARAM(l) / g_scale};
        int id = HitTest(p), was = g_pressed;
        g_pressed = 0;
        if (id == was && was) Activate(id);
        InvalidateRect(h, nullptr, FALSE);
        return 0;
    }
    case WM_MOUSEWHEEL: {
        int rows = GET_WHEEL_DELTA_WPARAM(w) / WHEEL_DELTA;
        g_scroll = std::max(0, std::min((int)g_console.size() - 1, g_scroll + rows));
        InvalidateRect(h, nullptr, FALSE);
        return 0;
    }
    case WM_SYSKEYDOWN:
        if (w == 'F' || w == 'T' || w == 'H') {
            OpenMenu(w == 'F' ? 0 : w == 'T' ? 1 : 2);
            MovePopupSel(1);
            return 0;
        }
        break;
    case WM_KEYDOWN:
        if (g_popup) {
            if (w == VK_ESCAPE) ClosePopup();
            else if (w == VK_DOWN) MovePopupSel(1);
            else if (w == VK_UP) MovePopupSel(-1);
            else if (w == VK_RETURN || w == VK_SPACE) Execute(g_sel);
            else if (g_menuOpen >= 0 && (w == VK_LEFT || w == VK_RIGHT)) { OpenMenu((g_menuOpen + (w == VK_RIGHT ? 1 : MENUS - 1)) % MENUS); MovePopupSel(1); }
            return 0;
        }
        if (w == VK_TAB) MoveFocus(GetKeyState(VK_SHIFT) < 0 ? -1 : 1);
        else if (w == VK_ESCAPE) Command(CMD_EXIT);
        else if (w == VK_SPACE || w == VK_RETURN) Activate(g_focus);
        InvalidateRect(h, nullptr, FALSE);
        return 0;
    case WM_COMMAND: Command(LOWORD(w)); return 0;
    case WM_APP_POPUP_CLOSED: ClosePopup(); return 0;
    case WM_ACTIVATE: if (LOWORD(w) == WA_INACTIVE) ClosePopup(); return 0;
    case WM_DESTROY: ClosePopup(); PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show) {
    g_inst = inst;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_SYSTEM_AWARE);
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    g_exeDir = exe;
    g_exeDir.resize(g_exeDir.find_last_of(L'\\'));
    g_dir = g_exeDir;
    // Optional argument: the folder shared with the game, e.g. TwinPort.exe "D:\Games\MyGame"
    int argc = 0;
    wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv && argc > 1) {
        wchar_t full[MAX_PATH];
        DWORD a = GetFullPathNameW(argv[1], MAX_PATH, full, nullptr) ? GetFileAttributesW(full) : INVALID_FILE_ATTRIBUTES;
        if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY)) g_dir = full;
        else g_badArg = true;
        while (g_dir.size() > 3 && g_dir.back() == L'\\') g_dir.pop_back();
    }
    LocalFree(argv);
    HDC screen = GetDC(nullptr);
    int dpi = GetDeviceCaps(screen, LOGPIXELSY);
    ReleaseDC(nullptr, screen);
    g_scale = std::max(1, (dpi + 24) / 96);

    fUi = MakeFont(L"MS Sans Serif", 13, FW_NORMAL);
    fUiBold = MakeFont(L"MS Sans Serif", 13, FW_BOLD);
    fTitle = MakeFont(L"MS Sans Serif", 16, FW_BOLD);
    fButton = MakeFont(L"MS Sans Serif", 20, FW_BOLD);
    fSmall = MakeFont(L"MS Sans Serif", 11, FW_NORMAL);
    fTerm = MakeFont(L"Fixedsys", 15, FW_NORMAL);
    InitRain();

    HICON icon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    WNDCLASSEXW wc{sizeof wc};
    wc.lpfnWndProc = MainProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hIcon = icon;
    wc.hIconSm = icon;
    wc.lpszClassName = L"TwinPortMain";
    RegisterClassExW(&wc);
    wc.lpfnWndProc = PopupProc; wc.lpszClassName = L"TwinPortPopup";
    RegisterClassExW(&wc);
    wc.lpfnWndProc = AboutProc; wc.lpszClassName = L"TwinPortAbout";
    RegisterClassExW(&wc);
    wc.lpfnWndProc = ControllersProc; wc.lpszClassName = L"TwinPortPads";
    RegisterClassExW(&wc);

    RECT work; SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int w = W * g_scale, h = H * g_scale;
    HWND hwnd = CreateWindowExW(0, L"TwinPortMain", L"TwinPort", WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX,
                                (work.left + work.right - w) / 2, (work.top + work.bottom - h) / 2, w, h, nullptr, nullptr, inst, nullptr);
    DWM_WINDOW_CORNER_PREFERENCE corner = DWMWCP_DONOTROUND;
    DwmSetWindowAttribute(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof corner);
    ShowWindow(hwnd, show);
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
