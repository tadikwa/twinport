// TwinPort launcher: local co-op for GTA VI under VODKA. A small Win32 front end over the package scripts.
// Every pixel is drawn at 1x into a 676x470 bitmap, then scaled by an integer factor,
// so the Windows 95 look stays exact on any display. The scripts keep all the logic.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>  // before windows.h, for iphlpapi.h
#include <windows.h>
#include <iphlpapi.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <hidsdi.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <tlhelp32.h>
#include <uiautomation.h>
#include <xinput.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>
#include <map>
#include "art.h"
#include "../plugin/twinport_i18n.h"

#define VERSION_TEXT L"1.0.0-rc3"
static const int W = 676, H = 470;
static const int TW = 640, TH = 360;
static const RECT STATUS_BAR{12, 442, 490, 465};  // the build, or the update link  // TV mode (--tv): its own layout, scaled to the whole screen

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

// ---------------------------------------------------------------- translations
// Texts live in lang/<code>.ini next to the exe; English is the built-in fallback.
static twinport_i18n::Catalog g_text;
static std::string g_langChoice = "auto";  // content of language.txt: "auto" or a code
static std::wstring Widen(const std::string &s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}
static std::string Utf8(const std::wstring &w) {
    if (w.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}
static std::wstring T(const char *key, const char *english) { return Widen(g_text.get(key, english)); }
static std::wstring TF(const char *key, const char *english, std::initializer_list<std::wstring> args) {
    std::vector<std::string> a;
    for (const auto &x : args) a.push_back(Utf8(x));
    return Widen(twinport_i18n::format(g_text.get(key, english), a));
}
static std::wstring PadCount(int n) { return TF("launcher.log.pads", "Controllers detected: {0}", {std::to_wstring(n)}); }

// ---------------------------------------------------------------- application state
struct Line { std::wstring text; COLORREF color; };

static HINSTANCE g_inst;
static HWND g_main, g_popup, g_about, g_textWnd;
static int g_scale = 1, g_baseScale = 1;
static const int PLAYERS = 4;  // P1-P4: XInput's 4 slots; the runner shares 4 host pads with the plugin
static std::wstring g_pkg;              // folder of this exe = package root with the scripts
static std::wstring g_vodkaOverride;    // folder picked with Setup
static std::map<std::wstring, std::wstring> g_status;
static bool g_coop = true, g_mods = false, g_busy = false, g_statusLoaded = false, g_error = false;
static bool g_gameRunning = false, g_launcherRunning = false, g_playRequested = false;
// Direct Play: Play starts the game with vodka-launcher.exe --play (VODKA's saved settings, no VODKA window).
// g_direct is the player's choice (launcher-play.txt, off by default); --play on the command line always plays directly.
static bool g_direct = false, g_directRun = false, g_argPlay = false, g_tv = false, g_exitAfterGame = false, g_autoPlayed = false;
// Co-op view, kept in twinport-second-view.cfg (read by the plugin at start): 0 shared camera,
// 1 split top and bottom, 2 split side by side, 3 Remote (player 2's view on another PC).
static int g_view = 0;
static std::wstring ViewName(int view);
static HANDLE g_remoteHost = nullptr, g_remoteJob = nullptr;
static ULONGLONG g_remoteSince = 0;  // when the host started, until it listens (then 0)
static int g_pads = -1, g_scroll = 0, g_hot = 0, g_pressed = 0, g_focus = 0, g_menuOpen = -1;
static bool g_cursorOn = true;
static std::vector<Line> g_console;
static unsigned g_seed = 0x5EED1234;

enum {
    ID_NONE, ID_MIN, ID_MAX, ID_CLOSE, ID_MENU0, ID_MENU1, ID_MENU2, ID_MENU3,
    ID_SOLO, ID_COOP, ID_SPLIT, ID_SPLIT_SIDE, ID_MODS_CHECK, ID_RUNTIME, ID_PROFILE, ID_PLAY, ID_MODS, ID_SETUP, ID_EXIT, ID_CONSOLE, ID_PADS,
};
// The four modes, the radio buttons ID_SOLO to ID_SPLIT_SIDE: 0 Solo, 1 co-op with the shared camera,
// 2 co-op split top and bottom, 3 co-op split left and right (experimental: each view shows half the width). Solo or co-op is kept in launcher-mode.txt, the co-op view in twinport-second-view.cfg.
// 4 co-op Remote (experimental, player 2 on another PC): in the Options menu only, the main window has no room for a fifth line.
static int Mode() { return !g_coop ? 0 : g_view >= 1 && g_view <= 3 ? g_view + 1 : 1; }
static std::wstring ModeName(int mode);
static bool HasRemote();
enum {
    CMD_PLAY = 100, CMD_OPEN_MODS, CMD_SETUP, CMD_EXIT, CMD_OPEN_VODKA, CMD_OPEN_COOP, CMD_OPEN_LOGS,
    CMD_SOLO, CMD_COOP, CMD_TOGGLE_MODS, CMD_VERIFY, CMD_REFRESH, CMD_UNINSTALL, CMD_README, CMD_ABOUT, CMD_CONTROLLERS,
    CMD_NOP, CMD_LANG_AUTO, CMD_LANG_FIRST, CMD_LANG_LAST = CMD_LANG_FIRST + 7,
    CMD_VIEW_FIRST, CMD_VIEW_LAST = CMD_VIEW_FIRST + 3, CMD_INVITE,
    CMD_OPEN_LOG, CMD_MESSAGES, CMD_PAD_REPORT, CMD_COPY_TEXT,
    CMD_PLAY_DIRECT, CMD_PLAY_VODKA, CMD_PLAY_NOW,  // appended: tools/showcase posts the numbers above
    CMD_UPDATE, CMD_ROLLBACK,
};
enum { WM_APP_LINE = WM_APP + 1, WM_APP_DONE, WM_APP_POPUP_CLOSED, WM_APP_UPDATE, WM_APP_PLAYING, WM_APP_RETRIED };
enum { TASK_STATUS = 1, TASK_PLAY, TASK_VERIFY, TASK_UNINSTALL, TASK_UPDATE, TASK_ROLLBACK, TASK_RECOVER };
static std::wstring g_update, g_previous;  // from app\update.ps1 -Check: a newer GitHub release, the version a rollback gives
static bool g_restart;                     // after a recovery: this TwinPort.exe may be the version just taken back
static bool g_relaunch;                    // after an update or a rollback is prepared: app\update.ps1 -Apply on exit
static bool g_recoverFailed;               // an interrupted update could not be finished or undone: no Play until it is

struct Ctl { int id; RECT rc; };
static const Ctl CTLS[] = {
    {ID_MIN, {586, 6, 610, 26}}, {ID_MAX, {612, 6, 636, 26}}, {ID_CLOSE, {642, 6, 666, 26}},
    {ID_MENU0, {8, 34, 50, 54}}, {ID_MENU1, {54, 34, 122, 54}}, {ID_MENU2, {126, 34, 178, 54}}, {ID_MENU3, {182, 34, 228, 54}},
    {ID_SOLO, {36, 88, 282, 104}}, {ID_COOP, {36, 104, 282, 120}}, {ID_SPLIT, {36, 120, 282, 136}}, {ID_SPLIT_SIDE, {36, 136, 282, 152}},
    {ID_MODS_CHECK, {24, 162, 220, 180}},
    {ID_RUNTIME, {130, 190, 285, 212}}, {ID_PROFILE, {130, 216, 285, 238}}, {ID_PADS, {102, 316, 285, 338}},
    {ID_PLAY, {21, 362, 176, 415}}, {ID_MODS, {192, 362, 337, 415}}, {ID_SETUP, {352, 362, 499, 415}}, {ID_EXIT, {514, 362, 657, 415}},
    {ID_CONSOLE, {302, 199, 659, 335}},
};
static const int FOCUS_ORDER[] = {ID_SOLO, ID_COOP, ID_SPLIT, ID_SPLIT_SIDE, ID_MODS_CHECK, ID_RUNTIME, ID_PROFILE, ID_PADS, ID_PLAY, ID_MODS, ID_SETUP, ID_EXIT};
static std::wstring MenuName(int i);
static RECT g_menuRects[4];  // sized to the translated names by LoadLanguage
static const RECT BANNER = {300, 71, 660, 190};

static RECT CtlRect(int id) {
    if (id >= ID_MENU0 && id <= ID_MENU3) return g_menuRects[id - ID_MENU0];
    for (auto &c : CTLS) if (c.id == id) return c.rc;
    return RECT{};
}
static int HitTest(POINT p) {
    for (auto &c : CTLS) { RECT r = CtlRect(c.id); if (PtInRect(&r, p)) return c.id; }
    return ID_NONE;
}
static std::wstring St(const wchar_t *key) {
    auto it = g_status.find(key);
    return it == g_status.end() ? L"" : it->second;
}
// The largest whole scale at which the main window fits the screen it is on.
static int BigScale() {
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(MonitorFromWindow(g_main, MONITOR_DEFAULTTOPRIMARY), &mi);
    return std::max(g_baseScale, (int)std::min((mi.rcWork.right - mi.rcWork.left) / W, (mi.rcWork.bottom - mi.rcWork.top) / H));
}
static void ToggleSize() {
    int before = g_scale;
    g_scale = g_scale > g_baseScale ? g_baseScale : BigScale();
    RECT r; GetWindowRect(g_main, &r);
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(MonitorFromWindow(g_main, MONITOR_DEFAULTTOPRIMARY), &mi);
    int w = W * g_scale, h = H * g_scale;
    int x = r.left + (W * before - w) / 2, y = r.top + (H * before - h) / 2;
    x = std::max((int)mi.rcWork.left, std::min(x, (int)mi.rcWork.right - w));
    y = std::max((int)mi.rcWork.top, std::min(y, (int)mi.rcWork.bottom - h));
    SetWindowPos(g_main, nullptr, x, y, w, h, SWP_NOZORDER);
    InvalidateRect(g_main, nullptr, FALSE);
}
static bool Enabled(int id) {
    if (id == ID_MAX) return BigScale() > g_baseScale;
    if (g_busy && (id == ID_PLAY || id == ID_SETUP || id == ID_MODS_CHECK)) return false;
    // The plugin reads the view when the game starts: the mode changes only while the game is closed.
    if (id >= ID_SOLO && id <= ID_SPLIT_SIDE) return !g_busy && !g_gameRunning;
    if (id == ID_MODS_CHECK) return g_coop;
    if (id == ID_PLAY) return g_statusLoaded && !g_gameRunning && !g_recoverFailed && St(L"vodkaDir").size() &&
                              (!g_coop || St(L"coopReady") == L"yes");
    if (id == ID_MODS) return St(L"modsDir").size() > 0;
    return true;
}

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

static const char *const RADIO[12] = {
    "    DDDD    ", "  DDKKKKDD  ", " DKKwwwwKKW ", " DKwwwwwwHW ", "DKwwwwwwwwHW", "DKwwwwwwwwHW",
    "DKwwwwwwwwHW", "DKwwwwwwwwHW", " DKwwwwwwHW ", " DHHwwwwHHW ", "  WWHHHHWW  ", "    WWWW    ",
};
static const char *const RADIO_DOT[4] = {" KK ", "KKKK", "KKKK", " KK "};
static const char *const CHECK[7] = {"      K", "     KK", "K   KKK", "KK KKK ", "KKKKK  ", " KKK   ", "  K    "};
static const char *const ARROW_DOWN[4] = {"KKKKKKK", " KKKKK ", "  KKK  ", "   K   "};

// 5x7 block font for the banner
static const char *Glyph(wchar_t ch) {
    switch (ch) {
    case 'V': return "10001100011000110001100010101000100";
    case 'O': return "01110100011000110001100011000101110";
    case 'D': return "11110100011000110001100011000111110";
    case 'K': return "10001100101010011000101001001010001";
    case 'A': return "01110100011000111111100011000110001";
    case 'L': return "10000100001000010000100001000011111";
    case 'C': return "01110100011000010000100001000101110";
    case 'P': return "11110100011000111110100001000010000";
    case 'T': return "11111001000010000100001000010000100";
    case 'W': return "10001100011000110101101011010101010";
    case 'I': return "01110001000010000100001000010001110";
    case 'N': return "10001110011010110011100011000110001";
    case 'R': return "11110100011000111110101001001010001";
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

// Red bolts beside the title: the only red of the banner, so it stays an accent.
static const char *const BOLT[12] = {"   XXXXX", "  XXXXX ", "  XXXX  ", " XXXX   ", " XXXXXXX", "   XXXX ",
                                     "  XXXX  ", "  XXX   ", " XXX    ", " XX     ", "XX      ", "X       "};
static void Bolt(HDC dc, int x, int y, bool mirror, bool flash) {
    const COLORREF hi = flash ? RGB(255, 72, 48) : RGB(208, 24, 24), lo = flash ? RGB(160, 16, 0) : RGB(88, 0, 0);
    for (int pass = 0; pass < 2; pass++)
        for (int r = 0; r < 12; r++)
            for (int c = 0; c < 8; c++) {
                if (BOLT[r][mirror ? 7 - c : c] != 'X') continue;
                int px = x + c * 2 + (pass ? 0 : 1), py = y + r * 2 + (pass ? 0 : 1);
                Fill(dc, px, py, px + 2, py + 2, pass ? hi : lo);
            }
}

// ---------------------------------------------------------------- banner (Matrix rain, title, perspective grid)
struct Drop { int x, head, len, speed; };  // head in 1/4 rows, speed in 1/4 rows per tick
static std::vector<Drop> g_drops;
static unsigned g_tick = 0;
static unsigned Rand() { g_seed = g_seed * 1664525u + 1013904223u; return g_seed >> 8; }

static void InitRain() {
    // Heads start anywhere in the sky, so the rain is already falling on the first frame. x is from the scene's left
    // edge, as wide as the TV screen: the classic banner clips what it has no room for.
    for (int x = 4; x < TW - 4; x += 7)
        g_drops.push_back({x, (int)(Rand() % 80) - 20, 5 + (int)(Rand() % 8), 1 + (int)(Rand() % 3)});
}
static int g_rainRows = 14;  // rows of rain above the horizon: 14 in the banner, more on the TV screen
static void StepRain() {
    g_tick++;
    for (auto &d : g_drops) {
        d.head += d.speed;
        if (d.head / 4 - d.len > g_rainRows) { d.head = -(int)(Rand() % 40); d.len = 5 + Rand() % 8; d.speed = 1 + Rand() % 3; }
    }
}
// A 3x5 glyph that stays in its cell and only changes now and then, like the film's code.
static unsigned CellGlyph(int x, int row, unsigned epoch) {
    unsigned h = (unsigned)x * 73856093u ^ (unsigned)row * 19349663u ^ epoch * 83492791u;
    h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
    return (h & 0x7FFF) | 0x12;
}
// Rain above the horizon, perspective grid below, inside b.
static void DrawScene(HDC dc, RECT b, int horizon) {
    const int L = b.left, T = b.top, R = b.right, B = b.bottom;
    Fill(dc, L, T, R, B, C_BLACK);
    HRGN clip = CreateRectRgn(L, T, R, horizon);
    SelectClipRgn(dc, clip);
    for (auto &d : g_drops)
        for (int i = 0; i < d.len; i++) {
            int row = d.head / 4 - i, x = L + d.x, y = T + row * 6;
            if (row < 0 || y >= horizon) continue;
            int level = 200 - i * 170 / d.len;
            COLORREF c = i == 0 ? RGB(180, 255, 180) : RGB(0, std::max(40, level), 0);
            unsigned bits = CellGlyph(d.x, row, i == 0 ? g_tick : (g_tick + d.x) / 40);
            for (int k = 0; k < 15; k++)
                if (bits & (1u << k)) Fill(dc, x + k % 3, y + k / 3, x + k % 3 + 1, y + k / 3 + 1, c);
        }
    DeleteObject(clip);
    clip = CreateRectRgn(L, horizon, R, B);  // perspective grid, kept inside the scene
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
}
// TWINPORT between its bolts, LOCAL CO-OP under it; y is the top of the big letters.
static void DrawTitle(HDC dc, int cx, int y) {
    const int block = 4, adv = 5 * block + 5, word = 8 * adv - 5;
    BlockText(dc, L"TWINPORT", cx - word / 2, y, block, adv, RGB(96, 255, 96), RGB(0, 90, 0));
    const bool flash = g_tick % 100 < 3;  // a short flash about every 9 s
    Bolt(dc, cx - word / 2 - 32, y - 1, false, flash);
    Bolt(dc, cx + word / 2 + 14, y - 1, true, flash);
    const int adv2 = 18, word2 = 11 * adv2 - 8;
    int x2 = cx - word2 / 2, y2 = y + 37;
    Fill(dc, x2 - 40, y2 + 6, x2 - 10, y2 + 8, RGB(160, 255, 160));
    Fill(dc, x2 + word2 + 10, y2 + 6, x2 + word2 + 40, y2 + 8, RGB(160, 255, 160));
    BlockText(dc, L"LOCAL CO-OP", x2, y2, 2, adv2, RGB(200, 255, 200), CLR_INVALID);
}
static void DrawBanner(HDC dc) {
    DrawScene(dc, BANNER, BANNER.top + 84);
    DrawTitle(dc, (BANNER.left + BANNER.right) / 2, BANNER.top + 27);
}

// ---------------------------------------------------------------- main window painting
static std::wstring StatusText(COLORREF &c) {
    c = C_GREEN;
    if (g_busy) { c = C_BLACK; return T("launcher.status.working", "Working..."); }
    if (!g_statusLoaded) { c = C_BLACK; return T("launcher.status.detecting", "Detecting..."); }
    if (g_gameRunning) return T("launcher.status.running", "Game running");
    if (g_error) { c = RGB(160, 0, 0); return T("launcher.status.error", "Error - see console"); }
    if (St(L"vodkaDir").empty()) { c = RGB(160, 0, 0); return T("launcher.status.no_vodka", "VODKA not found - Setup"); }
    if (g_coop && St(L"coopReady") != L"yes") { c = RGB(160, 0, 0); return T("launcher.status.no_coop", "Co-op unavailable"); }
    if (g_playRequested && g_launcherRunning)
        return g_directRun ? T("launcher.status.starting", "Starting the game...") : T("launcher.status.click_play", "Click Play in VODKA");
    return T("launcher.status.ready", "Ready");
}
static std::wstring RuntimeText() {
    std::wstring v = St(L"version");
    if (St(L"vodkaDir").empty()) return T("launcher.runtime.not_found", "Not found");
    return v.empty() || v == L"unknown" ? T("launcher.runtime.unsupported", "VODKA (unsupported)") : L"VODKA " + v;
}
static std::wstring ProfileText() { return St(L"config") == L"portable" ? T("launcher.profile.portable", "Portable save") : T("launcher.profile.main", "Main save"); }
static std::wstring PlayerText(int p);
static void SmallButton(HDC dc, RECT r, const std::wstring &label, bool down, bool focus) {
    Fill(dc, r.left, r.top, r.right, r.bottom, C_FACE);
    if (down) Pushed(dc, r); else Raised(dc, r);
    RECT t = r; if (down) OffsetRect(&t, 1, 1);
    t.left += 3; t.right -= 3;
    Text(dc, label, t, fUi, C_BLACK, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    if (focus) FocusRect(dc, Inset(r, 3));
}

static void DrawCombo(HDC dc, int id, const std::wstring &text) {
    RECT r = CtlRect(id);
    Sunken(dc, r);
    Fill(dc, r.left + 2, r.top + 2, r.right - 2, r.bottom - 2, C_WHITE);
    RECT b{r.right - 20, r.top + 2, r.right - 2, r.bottom - 2};
    Fill(dc, b.left, b.top, b.right, b.bottom, C_FACE);
    if (g_pressed == id) Pushed(dc, b); else Raised(dc, b);
    Art(dc, ARROW_DOWN, 4, b.left + 5 + (g_pressed == id), b.top + 8 + (g_pressed == id), 1);
    RECT t{r.left + 5, r.top + 2, b.left - 2, r.bottom - 2};
    if (g_focus == id) {
        Fill(dc, r.left + 3, r.top + 3, b.left - 1, r.bottom - 3, C_NAVY);
        Text(dc, text, t, fUi, C_WHITE, DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    } else {
        Text(dc, text, t, fUi, C_BLACK, DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
}

static void DrawBigButton(HDC dc, int id, const std::wstring &label, const char *const *art) {
    RECT r = CtlRect(id);
    bool def = id == ID_PLAY, down = g_pressed == id && g_hot == id, en = Enabled(id);
    Fill(dc, r.left, r.top, r.right, r.bottom, C_FACE);
    RECT b = r;
    if (def) { Frame(dc, r, C_BLACK, C_BLACK); b = Inset(r, 1); }
    if (down) Pushed(dc, b); else Raised(dc, b);
    int off = down ? 1 : 0;
    HFONT font = fButton;  // a long translation falls back to the smaller bold font to stay inside the button
    SelectObject(dc, font);
    SIZE sz; GetTextExtentPoint32W(dc, label.c_str(), (int)label.size(), &sz);
    if (42 + sz.cx > r.right - r.left - 12) { font = fUiBold; SelectObject(dc, font); GetTextExtentPoint32W(dc, label.c_str(), (int)label.size(), &sz); }
    int total = 32 + 10 + sz.cx, x = (r.left + r.right - total) / 2 + off, y = (r.top + r.bottom) / 2 + off;
    Art(dc, art, 16, x, y - 16, 2, !en);
    RECT t{x + 42, y - sz.cy / 2, x + 42 + sz.cx + 2, y + sz.cy / 2 + 2};
    if (en) Text(dc, label, t, font, C_BLACK, DT_LEFT | DT_SINGLELINE);
    else GrayText(dc, label, t, font, DT_LEFT | DT_SINGLELINE);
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
    // Long messages wrap. The newest are whole; the oldest shown may be cut with "...". A click opens them all in a text window.
    const UINT wrap = DT_WORDBREAK | DT_EDITCONTROL | DT_NOPREFIX | DT_END_ELLIPSIS;
    auto height = [&](int i) {
        RECT t{0, 0, r.right - 6 - x, 0};
        SelectObject(dc, fTerm);
        DrawTextW(dc, g_console[i].text.c_str(), (int)g_console[i].text.size(), &t, wrap | DT_CALCRECT);
        return std::max(lh, (int)t.bottom + 2);
    };
    int last = (int)g_console.size() - g_scroll, first = last, room = rows * lh;
    while (first > 0 && room >= lh) room -= height(--first);
    int cut = std::max(0, -room);  // what the oldest one lacks
    HRGN clip = CreateRectRgn(r.left + 2, r.top + 2, r.right - 2, top + rows * lh);
    SelectClipRgn(dc, clip);
    for (int i = first, y = top; i < last; i++) {
        RECT t{x, y, r.right - 6, y + height(i) - (i == first ? cut : 0)};
        int saved = SaveDC(dc);  // Text does not clip
        IntersectClipRect(dc, t.left, t.top, t.right, t.bottom);
        Text(dc, g_console[i].text, t, fTerm, g_console[i].color, wrap);
        RestoreDC(dc, saved);
        y = t.bottom;
    }
    SelectClipRgn(dc, nullptr);
    RECT p{x, top + rows * lh, r.right - 6, top + rows * lh + lh};
    Text(dc, g_busy ? L">" : L">", p, fTerm, C_TERM, DT_SINGLELINE);
    if (g_cursorOn || g_busy) Fill(dc, x + 10, p.top + 13, x + 20, p.top + 15, C_TERM);
    DeleteObject(clip);
}

static void PaintMain(HDC dc) {
    Fill(dc, 0, 0, W, H, C_FACE);
    Raised(dc, RECT{0, 0, W, H});
    // caption
    Fill(dc, 3, 3, W - 3, 29, C_NAVY);
    Art(dc, ART_COMPUTER, 16, 10, 8, 1);
    Text(dc, L"TWINPORT Local Co-op Launcher", RECT{34, 3, 560, 29}, fTitle, C_WHITE, DT_VCENTER | DT_SINGLELINE);
    for (int id : {ID_MIN, ID_MAX, ID_CLOSE}) DrawCaptionButton(dc, id);
    // menu bar
    for (int i = 0; i < 4; i++) {
        RECT r = CtlRect(ID_MENU0 + i);
        bool open = g_menuOpen == i;
        if (open) Pushed(dc, r);
        else if (g_hot == ID_MENU0 + i && g_menuOpen < 0) Frame(dc, r, C_WHITE, C_SHADOW);
        RECT t = r; if (open) OffsetRect(&t, 1, 1);
        Text(dc, MenuName(i), t, fUi, C_BLACK, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    Etched(dc, RECT{5, 60, 671, 438});
    // Mode group
    Etched(dc, RECT{17, 82, 286, 157});
    const std::wstring modeTitle = Mode() == 4 ? ModeName(4) : T("launcher.mode", "Mode");
    SIZE ms; SelectObject(dc, fUiBold); GetTextExtentPoint32W(dc, modeTitle.c_str(), (int)modeTitle.size(), &ms);
    Fill(dc, 24, 72, std::min(270, std::max(70, 30 + (int)ms.cx)), 92, C_FACE);
    Text(dc, modeTitle, RECT{27, 72, 270, 92}, fUiBold, C_BLACK, DT_VCENTER | DT_SINGLELINE);
    for (int id : {ID_SOLO, ID_COOP, ID_SPLIT, ID_SPLIT_SIDE}) {
        RECT r = CtlRect(id);
        bool on = id - ID_SOLO == Mode(), en = Enabled(id);
        int y = (r.top + r.bottom) / 2 - 6;
        Art(dc, RADIO, 12, r.left + 2, y, 1);
        if (on) Art(dc, RADIO_DOT, 4, r.left + 6, y + 4, 1);
        RECT t{r.left + 24, r.top, r.right, r.bottom};
        const std::wstring label = ModeName(id - ID_SOLO);
        if (en) Text(dc, label, t, fUi, C_BLACK, DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS); else GrayText(dc, label, t, fUi, DT_VCENTER | DT_SINGLELINE);
        if (g_focus == id) { SIZE s; SelectObject(dc, fUi); GetTextExtentPoint32W(dc, label.c_str(), (int)label.size(), &s); FocusRect(dc, RECT{t.left - 2, t.top, t.left + s.cx + 3, t.bottom}); }
    }
    // external mods check box
    {
        RECT r = CtlRect(ID_MODS_CHECK);
        bool en = Enabled(ID_MODS_CHECK);
        RECT box{r.left + 2, r.top + 2, r.left + 15, r.top + 15};
        Sunken(dc, box);
        Fill(dc, box.left + 2, box.top + 2, box.right - 2, box.bottom - 2, en ? C_WHITE : C_FACE);
        if (g_mods) Art(dc, CHECK, 7, box.left + 3, box.top + 3, 1, !en);
        RECT t{r.left + 26, r.top, r.right, r.bottom + 1};
        if (en) Text(dc, T("launcher.external_mods", "Load external mods"), t, fUi, C_BLACK, DT_VCENTER | DT_SINGLELINE);
        else GrayText(dc, T("launcher.external_mods", "Load external mods"), t, fUi, DT_VCENTER | DT_SINGLELINE);
        if (g_focus == ID_MODS_CHECK) FocusRect(dc, RECT{t.left - 2, t.top, t.left + 130, t.bottom});
    }
    // fields
    Text(dc, T("launcher.runtime", "Target runtime:"), RECT{17, 190, 130, 212}, fUi, C_BLACK, DT_VCENTER | DT_SINGLELINE);
    DrawCombo(dc, ID_RUNTIME, RuntimeText());
    Text(dc, T("launcher.profile", "Profile:"), RECT{17, 216, 130, 238}, fUi, C_BLACK, DT_VCENTER | DT_SINGLELINE);
    DrawCombo(dc, ID_PROFILE, ProfileText());
    for (int p = 0; p < PLAYERS; p++) {
        int x = 17 + (p % 2) * 136, y = 242 + (p / 2) * 24;  // P1 P2 / P3 P4, the in-game badge tags
        Text(dc, L"P" + std::to_wstring(p + 1), RECT{x, y, x + 22, y + 22}, fUiBold, C_BLACK, DT_VCENTER | DT_SINGLELINE);
        Sunken(dc, RECT{x + 22, y, x + 132, y + 22});
        Text(dc, PlayerText(p), RECT{x + 27, y, x + 129, y + 22}, fUi, C_BLACK, DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
    Text(dc, T("launcher.status", "Status:"), RECT{17, 290, 100, 312}, fUi, C_BLACK, DT_VCENTER | DT_SINGLELINE);
    Sunken(dc, RECT{102, 290, 285, 312});
    COLORREF sc; std::wstring st = StatusText(sc);
    Text(dc, st, RECT{108, 290, 282, 312}, fUiBold, sc, DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    SmallButton(dc, CtlRect(ID_PADS), T("launcher.pads_button", "Test && Configure..."), g_pressed == ID_PADS && g_hot == ID_PADS, g_focus == ID_PADS);
    // right side
    DrawBanner(dc);
    Sunken(dc, RECT{BANNER.left - 2, BANNER.top - 2, BANNER.right + 2, BANNER.bottom + 2});
    DrawConsole(dc);
    EtchedLine(dc, 17, 660, 345);
    DrawBigButton(dc, ID_PLAY, T("launcher.play", "Play"), ART_PLAY);
    DrawBigButton(dc, ID_MODS, T("launcher.mods", "Mods"), ART_FOLDER);
    DrawBigButton(dc, ID_SETUP, T("launcher.setup", "Setup"), ART_TOOLS);
    DrawBigButton(dc, ID_EXIT, T("launcher.exit", "Exit"), ART_EXIT);
    // status bar
    Frame(dc, RECT{5, 442, 492, 465}, C_SHADOW, C_WHITE);
    Frame(dc, RECT{496, 442, 671, 465}, C_SHADOW, C_WHITE);
    if (g_update.empty()) Text(dc, TF("launcher.statusbar", "Build {0}     Portable mode supported", {VERSION_TEXT}), STATUS_BAR, fSmall, C_BLACK, DT_VCENTER | DT_SINGLELINE);
    else Text(dc, TF("launcher.update.bar", "Build {0}     TwinPort {1} available: click to update", {VERSION_TEXT, g_update}), STATUS_BAR, fUiBold, C_NAVY, DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    std::wstring core = St(L"mode");
    core = core == L"Coop" ? T("launcher.core.coop", "Active mode: Co-op") : core == L"Solo" ? T("launcher.core.solo", "Active mode: Solo") : core.empty() ? L"" : T("launcher.core.other", "Active mode: other");
    Text(dc, core, RECT{503, 442, 650, 465}, fSmall, C_BLACK, DT_VCENTER | DT_SINGLELINE);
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

// ---------------------------------------------------------------- TV mode (--tv): a screen of its own for the couch
// Big rows read from across the room, one controller drives everything (A, B, D-pad or stick, START), the same
// rain and Windows 95 look as the classic window. Logical 640x360, scaled by a whole number to fill the screen.
enum { TV_PLAY, TV_MODE, TV_MODS, TV_LAUNCH, TV_UPDATE, TV_QUIT, TV_ROWS };  // TV_UPDATE only when GitHub has a newer TwinPort
static int g_tvRow = TV_PLAY;
static std::wstring g_tvTitle, g_tvMessage;  // a failure, shown over the menu until A or B

static const int TV_VALUE = 186;  // where a setting's value starts in its row
static bool TvButton(int r) { return r == TV_PLAY || r == TV_UPDATE || r == TV_QUIT; }
static RECT TvRowRect(int r) {
    if (r == TV_PLAY) return RECT{130, 104, 510, 136};
    if (r == TV_QUIT && g_update.empty()) r = TV_UPDATE;  // Exit moves up when there is no update
    int y = 142 + (r - 1) * 24;
    return RECT{130, y, 510, y + 22};
}
static bool TvEnabled(int r) {
    switch (r) {
    case TV_PLAY: return Enabled(ID_PLAY);
    case TV_MODE: return Enabled(ID_SOLO);
    case TV_MODS: return Enabled(ID_MODS_CHECK) && !g_busy;
    case TV_LAUNCH: return !g_busy;
    case TV_UPDATE: return !g_update.empty() && !g_busy && !g_gameRunning;
    }
    return true;
}
static std::wstring TvLabel(int r) {
    switch (r) {
    case TV_MODE: return T("launcher.mode", "Mode");
    case TV_MODS: return T("launcher.external_mods", "Load external mods");
    case TV_LAUNCH: return T("launcher.tv.launch", "Launch");
    }
    return L"";
}
static std::wstring TvValue(int r) {
    switch (r) {
    case TV_MODE: return ModeName(Mode());
    case TV_MODS: return g_mods && g_coop ? T("launcher.tv.on", "On") : T("launcher.tv.off", "Off");
    case TV_LAUNCH: return g_direct ? T("launcher.tv.direct", "Game directly") : T("launcher.tv.vodka", "VODKA launcher");
    }
    return L"";
}
static void Arrow(HDC dc, int x, int cy, int h, bool left, COLORREF c) {  // a solid triangle h pixels wide
    for (int i = 0; i < h; i++) {
        int px = left ? x + i : x + h - 1 - i;
        Fill(dc, px, cy - i, px + 1, cy + i + 1, c);
    }
}
static void Disc(HDC dc, int x, int y, int d, COLORREF c, const wchar_t *letter) {  // a controller face button
    HBRUSH b = CreateSolidBrush(c);
    HGDIOBJ ob = SelectObject(dc, b), op = SelectObject(dc, GetStockObject(BLACK_PEN));
    Ellipse(dc, x, y, x + d, y + d);
    SelectObject(dc, ob); SelectObject(dc, op);
    DeleteObject(b);
    Text(dc, letter, RECT{x, y, x + d, y + d}, fUiBold, C_WHITE, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}
// One hint of the bottom bar: its button, then its word. Returns where the next one starts.
static int TvHint(HDC dc, int x, int kind, const std::wstring &word) {
    const int y = 343;
    if (kind == 0) { Disc(dc, x, y, 15, RGB(16, 150, 16), L"A"); x += 19; }
    else if (kind == 1) { Disc(dc, x, y, 15, RGB(200, 24, 24), L"B"); x += 19; }
    else if (kind == 2) { Arrow(dc, x, y + 7, 7, true, C_BLACK); Arrow(dc, x + 10, y + 7, 7, false, C_BLACK); x += 21; }
    else { RECT r{x, y + 1, x + 40, y + 14}; Fill(dc, r.left, r.top, r.right, r.bottom, C_SHADOW); Text(dc, L"START", r, fSmall, C_WHITE, DT_CENTER | DT_VCENTER | DT_SINGLELINE); x += 44; }
    SIZE s; SelectObject(dc, fUi); GetTextExtentPoint32W(dc, word.c_str(), (int)word.size(), &s);
    Text(dc, word, RECT{x, 340, x + s.cx + 2, 360}, fUi, C_BLACK, DT_VCENTER | DT_SINGLELINE);
    return x + s.cx + 16;
}
// The last lines of a text, as many as fit, for the message box.
static std::vector<std::wstring> LastLines(const std::wstring &text, size_t n) {
    std::vector<std::wstring> all;
    size_t a = 0;
    while (a <= text.size()) {
        size_t b = text.find(L'\n', a);
        if (b == std::wstring::npos) b = text.size();
        std::wstring line = text.substr(a, b - a);
        while (!line.empty() && (line.back() == L'\r' || line.back() == L' ')) line.pop_back();
        if (!line.empty() && line != L"----") all.push_back(line);
        a = b + 1;
    }
    if (all.size() > n) all.erase(all.begin(), all.end() - n);
    return all;
}
static void PaintTv(HDC dc) {
    DrawScene(dc, RECT{0, 0, TW, TH}, 250);
    DrawTitle(dc, TW / 2, 12);
    // the menu, a Windows 95 window over the rain
    RECT panel{110, 76, 530, 290};
    Fill(dc, panel.left, panel.top, panel.right, panel.bottom, C_FACE);
    Raised(dc, panel);
    Fill(dc, panel.left + 3, panel.top + 3, panel.right - 3, panel.top + 21, C_NAVY);
    Art(dc, ART_COMPUTER, 16, panel.left + 6, panel.top + 4, 1);
    Text(dc, L"TWINPORT TV", RECT{panel.left + 26, panel.top + 3, panel.right - 6, panel.top + 21}, fTitle, C_WHITE, DT_VCENTER | DT_SINGLELINE);
    for (int r = 0; r < TV_ROWS; r++) {
        if (r == TV_UPDATE && g_update.empty()) continue;
        RECT rc = TvRowRect(r);
        const bool focus = g_tvRow == r && g_tvMessage.empty(), en = TvEnabled(r);
        if (TvButton(r)) {  // buttons
            if (focus) { Frame(dc, Inset(rc, -2), C_BLACK, C_BLACK); }
            Fill(dc, rc.left, rc.top, rc.right, rc.bottom, focus ? C_NAVY : C_FACE);
            Raised(dc, rc);
            const std::wstring label = r == TV_PLAY ? T("launcher.play", "Play") : r == TV_UPDATE ? TF("launcher.update.install", "Install TwinPort {0}", {g_update}) : T("launcher.exit", "Exit");
            HFONT f = r == TV_PLAY ? fButton : fUiBold;
            SIZE s; SelectObject(dc, f); GetTextExtentPoint32W(dc, label.c_str(), (int)label.size(), &s);
            int art = r == TV_PLAY ? 22 : 0, x = (rc.left + rc.right - s.cx - art) / 2;
            if (art) Art(dc, ART_PLAY, 16, x, (rc.top + rc.bottom) / 2 - 8, 1, !en);
            RECT t{x + art, rc.top, rc.right, rc.bottom};
            if (en) Text(dc, label, t, f, focus ? C_WHITE : C_BLACK, DT_VCENTER | DT_SINGLELINE);
            else GrayText(dc, label, t, f, DT_VCENTER | DT_SINGLELINE);
            continue;
        }
        // a setting: its name, then its value between the arrows that change it
        if (focus) Fill(dc, rc.left, rc.top, rc.right, rc.bottom, C_NAVY);
        const COLORREF ink = !en ? C_SHADOW : focus ? C_WHITE : C_BLACK;
        Text(dc, TvLabel(r), RECT{rc.left + 6, rc.top, rc.left + TV_VALUE - 6, rc.bottom}, fUiBold, ink, DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        RECT v{rc.left + TV_VALUE, rc.top + 2, rc.right - 4, rc.bottom - 2};
        Sunken(dc, v);
        Fill(dc, v.left + 2, v.top + 2, v.right - 2, v.bottom - 2, en ? C_WHITE : C_FACE);
        const int cy = (v.top + v.bottom) / 2;
        Arrow(dc, v.left + 5, cy, 5, true, en ? C_BLACK : C_SHADOW);
        Arrow(dc, v.right - 10, cy, 5, false, en ? C_BLACK : C_SHADOW);
        RECT t{v.left + 14, v.top, v.right - 14, v.bottom};
        if (en) Text(dc, TvValue(r), t, fUi, C_BLACK, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        else GrayText(dc, TvValue(r), t, fUi, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    EtchedLine(dc, panel.left + 10, panel.right - 10, 262);
    COLORREF sc; std::wstring st = StatusText(sc);
    Text(dc, st, RECT{panel.left + 12, 266, panel.left + 200, 286}, fUiBold, sc, DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    Text(dc, RuntimeText(), RECT{panel.left + 200, 266, panel.right - 12, 286}, fUi, C_BLACK, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    // the last console line, as in the classic window's terminal
    Sunken(dc, RECT{18, 294, TW - 18, 314});
    Fill(dc, 20, 296, TW - 20, 312, C_BLACK);
    if (!g_console.empty())
        Text(dc, g_console.back().text, RECT{26, 296, TW - 26, 312}, fTerm, g_console.back().color, DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    for (int p = 0; p < PLAYERS; p++) {  // P1 to P4 and their controllers
        RECT r{18 + p * 152, 318, 18 + p * 152 + 148, 336};
        Fill(dc, r.left, r.top, r.right, r.bottom, C_FACE);
        Raised(dc, r);
        Text(dc, L"P" + std::to_wstring(p + 1), RECT{r.left + 5, r.top, r.left + 25, r.bottom}, fUiBold, C_BLACK, DT_VCENTER | DT_SINGLELINE);
        Text(dc, PlayerText(p), RECT{r.left + 26, r.top, r.right - 4, r.bottom}, fUi, C_BLACK, DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
    // the taskbar: what each button does, and the build
    Fill(dc, 0, 340, TW, TH, C_FACE);
    Fill(dc, 0, 340, TW, 341, C_LIGHT);
    Fill(dc, 0, 341, TW, 342, C_WHITE);
    int x = 8;
    if (g_tvMessage.empty()) {
        x = TvHint(dc, x, 0, T("launcher.tv.select", "Select"));
        x = TvHint(dc, x, 1, T("launcher.tv.back", "Back"));
        x = TvHint(dc, x, 2, T("launcher.tv.change", "Change"));
        TvHint(dc, x, 3, T("launcher.play", "Play"));
    } else TvHint(dc, x, 0, T("launcher.tv.close", "Close"));
    Sunken(dc, RECT{TW - 128, 343, TW - 6, 358});
    Text(dc, VERSION_TEXT, RECT{TW - 124, 343, TW - 8, 358}, fSmall, C_BLACK, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    if (g_tvMessage.empty()) return;
    // a failure: the end of what the script said, in a message box over the menu
    RECT box{70, 60, 570, 306};
    Fill(dc, box.left, box.top, box.right, box.bottom, C_FACE);
    Raised(dc, box);
    Fill(dc, box.left + 3, box.top + 3, box.right - 3, box.top + 21, C_NAVY);
    Text(dc, g_tvTitle, RECT{box.left + 8, box.top + 3, box.right - 8, box.top + 21}, fUiBold, C_WHITE, DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    Sunken(dc, RECT{box.left + 10, box.top + 28, box.right - 10, box.bottom - 40});
    Fill(dc, box.left + 12, box.top + 30, box.right - 12, box.bottom - 42, C_BLACK);
    int y = box.top + 34;
    SelectObject(dc, fTerm);
    for (const auto &line : LastLines(g_tvMessage, 8)) {  // wrapped, read from across the room; what does not fit is cut
        RECT r{box.left + 18, y, box.right - 18, y};
        DrawTextW(dc, line.c_str(), (int)line.size(), &r, DT_WORDBREAK | DT_CALCRECT);
        r.bottom = std::min(r.bottom, (LONG)box.bottom - 44);
        r.right = box.right - 18;
        Text(dc, line, r, fTerm, line.compare(0, 4, L"[!!]") ? C_TERM : C_TERM_ERR, DT_WORDBREAK);
        y = r.bottom;
        if (y >= box.bottom - 44) break;
    }
    RECT ok{TW / 2 - 50, box.bottom - 32, TW / 2 + 50, box.bottom - 10};
    Frame(dc, Inset(ok, -1), C_BLACK, C_BLACK);
    Raised(dc, ok);
    Disc(dc, ok.left + 8, ok.top + 4, 14, RGB(16, 150, 16), L"A");
    Text(dc, L"OK", RECT{ok.left + 24, ok.top, ok.right, ok.bottom}, fUiBold, C_BLACK, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}
// The TV screen fills the window: whole-number scale, centred, black around it.
static void TvLayout(HWND h, int &s, int &x, int &y) {
    RECT c; GetClientRect(h, &c);
    s = std::max(1, (int)std::min(c.right / TW, c.bottom / TH));
    x = (c.right - TW * s) / 2;
    y = (c.bottom - TH * s) / 2;
}
static void PresentTv(HWND hwnd) {
    PAINTSTRUCT ps;
    HDC wdc = BeginPaint(hwnd, &ps);
    int s, x, y;
    TvLayout(hwnd, s, x, y);
    RECT c; GetClientRect(hwnd, &c);
    HDC mem = CreateCompatibleDC(wdc);
    HBITMAP bmp = CreateCompatibleBitmap(wdc, TW, TH);
    HGDIOBJ old = SelectObject(mem, bmp);
    PaintTv(mem);
    ExcludeClipRect(wdc, x, y, x + TW * s, y + TH * s);
    FillRect(wdc, &c, (HBRUSH)GetStockObject(BLACK_BRUSH));
    SelectClipRgn(wdc, nullptr);
    StretchBlt(wdc, x, y, TW * s, TH * s, mem, 0, 0, TW, TH, SRCCOPY);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
    EndPaint(hwnd, &ps);
}

// ---------------------------------------------------------------- popup menus and drop-down lists
struct Item { std::wstring text; int cmd; bool checked, disabled, sep; };
static std::vector<Item> g_items;
static int g_sel = -1, g_popupW = 0, g_popupH = 0, g_popupOwner = 0;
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
static void OpenPopup(std::vector<Item> items, int x, int y, int minWidth, int owner) {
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
    g_popupOwner = owner;
    POINT p{x * g_scale, y * g_scale};
    ClientToScreen(g_main, &p);
    g_popup = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"VodkaCoopPopup", L"", WS_POPUP, p.x, p.y,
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
    bool hasVodka = !St(L"vodkaDir").empty();
    switch (i) {
    case 0:
        items = {{T("launcher.menu.open_vodka", "Open VODKA folder"), CMD_OPEN_VODKA, false, !hasVodka, false},
                 {T("launcher.menu.open_coop", "Open co-op folder"), CMD_OPEN_COOP, false, false, false},
                 {T("launcher.menu.open_logs", "Open VODKA logs"), CMD_OPEN_LOGS, false, St(L"logsDir").empty(), false},
                 {T("launcher.menu.open_log", "Open TwinPort log"), CMD_OPEN_LOG, false, St(L"coopReady") != L"yes", false},
                 {T("launcher.menu.messages", "Messages and errors..."), CMD_MESSAGES, false, false, false},
                 {L"", 0, false, false, true},
                 {T("launcher.exit", "Exit"), CMD_EXIT, false, false, false}};
        break;
    case 1:
        {
            // The four modes of the main window, then Remote (only here) and its invitation.
            bool fixed = !Enabled(ID_SOLO);
            items = {{ModeName(0), CMD_SOLO, Mode() == 0, fixed, false},
                     {ModeName(1), CMD_VIEW_FIRST, Mode() == 1, fixed, false},
                     {ModeName(2), CMD_VIEW_FIRST + 1, Mode() == 2, fixed, false},
                     {ModeName(3), CMD_VIEW_FIRST + 2, Mode() == 3, fixed, false},
                     {ModeName(4), CMD_VIEW_FIRST + 3, Mode() == 4, fixed || !HasRemote(), false},
                     {T("launcher.view.invite", "Copy the Remote invitation"), CMD_INVITE, false, !g_remoteHost || g_remoteSince, false},
                     {L"", 0, false, false, true},
                     {T("launcher.external_mods", "Load external mods"), CMD_TOGGLE_MODS, g_mods, g_busy || !g_coop, false},
                     {L"", 0, false, false, true},
                     {T("launcher.menu.play_direct", "Play starts the game directly"), CMD_PLAY_DIRECT, g_direct, false, false},
                     {T("launcher.menu.play_vodka", "Play opens the VODKA launcher"), CMD_PLAY_VODKA, !g_direct, false, false},
                     {L"", 0, false, false, true}};
            items.push_back({T("launcher.menu.language_auto", "Language: automatic"), CMD_LANG_AUTO, g_langChoice == "auto", false, false});
        }
        for (int k = 0; k < 8; k++)  // each language in its own name, so anyone can find theirs
            items.push_back({Widen(twinport_i18n::kLanguages[k].name), CMD_LANG_FIRST + k,
                             g_langChoice == twinport_i18n::kLanguages[k].code, false, false});
        break;
    case 2:
        items = {{T("launcher.menu.refresh", "Refresh detection"), CMD_REFRESH, false, g_busy, false},
                 {T("launcher.menu.verify", "Verify co-op files"), CMD_VERIFY, false, g_busy || St(L"coopReady") != L"yes", false},
                 {T("launcher.menu.controllers", "Game Controllers..."), CMD_CONTROLLERS, false, false, false},
                 {T("launcher.menu.pad_report", "Controller diagnostic..."), CMD_PAD_REPORT, false, false, false},
                 {L"", 0, false, false, true},
                 {T("launcher.menu.uninstall", "Restore Solo and uninstall..."), CMD_UNINSTALL, false, g_busy || g_gameRunning, false}};
        if (!g_update.empty() || !g_previous.empty()) items.push_back({L"", 0, false, false, true});
        if (!g_update.empty()) items.push_back({TF("launcher.update.menu", "Install TwinPort {0}...", {g_update}), CMD_UPDATE, false, g_busy || g_gameRunning, false});
        if (!g_previous.empty()) items.push_back({TF("launcher.rollback.menu", "Go back to TwinPort {0}...", {g_previous}), CMD_ROLLBACK, false, g_busy || g_gameRunning, false});
        break;
    case 3:
        items = {{T("launcher.menu.readme", "Read me"), CMD_README, false, false, false},
                 {L"", 0, false, false, true},
                 {T("launcher.menu.about", "About TwinPort..."), CMD_ABOUT, false, false, false}};
        break;
    }
    RECT r = CtlRect(ID_MENU0 + i);
    OpenPopup(items, r.left, r.bottom, i == 1 ? 230 : 150, ID_MENU0 + i);
    g_menuOpen = i;  // after OpenPopup: closing the previous menu resets it (slides past the first one were lost)
    InvalidateRect(g_main, nullptr, FALSE);
}
static void OpenCombo(int id) {
    std::vector<Item> items;
    if (id == ID_RUNTIME) {
        std::wstring v = St(L"version"), supported = St(L"supported") + L",";
        for (size_t a = 0, b; (b = supported.find(L',', a)) != std::wstring::npos; a = b + 1) {
            std::wstring s = supported.substr(a, b - a);
            if (s.empty()) continue;
            bool here = s == v;
            items.push_back({L"VODKA " + s + (here ? std::wstring{} : T("launcher.runtime.not_installed", " (not installed)")), CMD_NOP, here, !here, false});
        }
        if (items.empty()) items.push_back({T("launcher.runtime.none", "No co-op runner in this package"), CMD_NOP, false, true, false});
    } else {
        items.push_back({ProfileText() + T("launcher.profile.source", " (VODKA launcher data)"), CMD_NOP, true, false, false});
    }
    RECT r = CtlRect(id);
    g_pressed = id;
    OpenPopup(items, r.left, r.bottom, r.right - r.left, id);
}

static LRESULT CALLBACK PopupProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_PAINT: Present(h, g_popupW, g_popupH, PaintPopup); return 0;
    case WM_MOUSEMOVE: {
        // Windows also sends WM_MOUSEMOVE when a popup appears under a still cursor: only a real
        // move may change the menu or the item, or the arrow keys get undone (as in Windows menus).
        static DWORD lastPos = 0xFFFFFFFF;
        DWORD pos = GetMessagePos();
        if (pos == lastPos) return 0;
        lastPos = pos;
        POINT p{GET_X_LPARAM(l) / g_scale, GET_Y_LPARAM(l) / g_scale};
        int s = ItemAt(p);
        if (s != g_sel && (s < 0 || !g_items[s].disabled)) { g_sel = s; InvalidateRect(h, nullptr, FALSE); }
        if (g_menuOpen >= 0) {  // slide across the menu bar
            POINT q{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
            MapWindowPoints(h, g_main, &q, 1);
            q.x /= g_scale; q.y /= g_scale;
            int hit = HitTest(q);
            if (hit >= ID_MENU0 && hit <= ID_MENU3 && hit - ID_MENU0 != g_menuOpen) OpenMenu(hit - ID_MENU0);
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
        if (p.x < 0 || p.y < 0 || p.x >= g_popupW || p.y >= g_popupH) {
            // As in Windows menus: a click on another menu title opens it, anywhere else closes.
            POINT q{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
            MapWindowPoints(h, g_main, &q, 1);
            q.x /= g_scale; q.y /= g_scale;
            int hit = HitTest(q);
            if (m == WM_LBUTTONDOWN && g_menuOpen >= 0 && hit >= ID_MENU0 && hit <= ID_MENU3 && hit - ID_MENU0 != g_menuOpen) OpenMenu(hit - ID_MENU0);
            else ClosePopup();
        }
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
    Text(dc, T("launcher.about.title", "About TwinPort"), RECT{8, 3, AW - 30, 23}, fUiBold, C_WHITE, DT_VCENTER | DT_SINGLELINE);
    RECT c = ABOUT_CLOSE;
    bool down = g_aboutPressed == 2 && g_aboutHot == 2;
    Fill(dc, c.left, c.top, c.right, c.bottom, C_FACE);
    if (down) Pushed(dc, c); else Raised(dc, c);
    for (int i = 0; i < 6; i++) { int x = c.left + 4 + down, y = c.top + 3 + down; Fill(dc, x + i, y + i, x + i + 2, y + i + 1, C_BLACK); Fill(dc, x + 5 - i, y + i, x + 7 - i, y + i + 1, C_BLACK); }
    Art(dc, ART_COMPUTER, 16, 18, 38, 2);
    Text(dc, L"TwinPort Local Co-op Launcher", RECT{62, 36, AW - 10, 54}, fUiBold, C_BLACK, DT_SINGLELINE);
    Text(dc, TF("launcher.about.version", "Version {0}", {VERSION_TEXT}), RECT{62, 54, AW - 10, 70}, fUi, C_BLACK, DT_SINGLELINE);
    Text(dc, TF("launcher.about.target", "Local co-op for VODKA {0}.", {L"0.9.0"}), RECT{62, 72, AW - 10, 88}, fUi, C_BLACK, DT_SINGLELINE);
    EtchedLine(dc, 62, AW - 14, 94);
    Text(dc, T("launcher.about.credits", "Built on VODKA, 4PlayersCoop by vyksav, the ToxiCreep port and ScriptHook VI. Credits and licences: THIRD_PARTY_NOTICES.md."),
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
    g_about = CreateWindowExW(WS_EX_DLGMODALFRAME & 0, L"VodkaCoopAbout", T("launcher.about.title", "About TwinPort").c_str(), WS_POPUP | WS_SYSMENU,
                              (r.left + r.right - w) / 2, (r.top + r.bottom - h) / 2, w, h, g_main, nullptr, g_inst, nullptr);
    DWM_WINDOW_CORNER_PREFERENCE corner = DWMWCP_DONOTROUND;
    DwmSetWindowAttribute(g_about, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof corner);
    EnableWindow(g_main, FALSE);
    ShowWindow(g_about, SW_SHOW);
}

// ---------------------------------------------------------------- text window: errors, messages and diagnostics, whole
// A plain Windows window: resizable, with scroll bars, text that can be selected and copied.
static const int TEXT_EDIT = 1;
static LRESULT CALLBACK TextProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    static HFONT font;
    static const int BUTTONS[] = {CMD_COPY_TEXT, CMD_OPEN_LOGS, CMD_OPEN_LOG};
    HWND edit = GetDlgItem(h, TEXT_EDIT);
    switch (m) {
    case WM_CREATE: {
        NONCLIENTMETRICSW nc{sizeof nc};
        SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof nc, &nc, 0);
        font = CreateFontIndirectW(&nc.lfMessageFont);
        edit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_TABSTOP | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                               0, 0, 0, 0, h, (HMENU)(INT_PTR)TEXT_EDIT, g_inst, nullptr);
        SendMessageW(edit, EM_SETLIMITTEXT, 0, 0);
        SendMessageW(edit, WM_SETFONT, (WPARAM)font, 0);
        const std::wstring names[] = {T("launcher.text.copy", "Copy all"), T("launcher.menu.open_logs", "Open VODKA logs"), T("launcher.menu.open_log", "Open TwinPort log")};
        for (int i = 0; i < 3; i++)
            SendMessageW(CreateWindowExW(0, L"BUTTON", names[i].c_str(), WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0, 0, 0, 0, h, (HMENU)(INT_PTR)BUTTONS[i], g_inst, nullptr),
                         WM_SETFONT, (WPARAM)font, 0);
        return 0;
    }
    case WM_SIZE: {
        int dpi = GetDpiForWindow(h), gap = MulDiv(8, dpi, 96), bw = MulDiv(190, dpi, 96), bh = MulDiv(28, dpi, 96), W2 = LOWORD(l), H2 = HIWORD(l);
        bw = std::min(bw, (W2 - 4 * gap) / 3);
        MoveWindow(edit, gap, gap, W2 - 2 * gap, H2 - bh - 3 * gap, TRUE);
        for (int i = 0; i < 3; i++) MoveWindow(GetDlgItem(h, BUTTONS[i]), gap + i * (bw + gap), H2 - bh - gap, bw, bh, TRUE);
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(w) == CMD_COPY_TEXT) { SendMessageW(edit, EM_SETSEL, 0, -1); SendMessageW(edit, WM_COPY, 0, 0); SetFocus(edit); }
        if (LOWORD(w) == CMD_OPEN_LOGS || LOWORD(w) == CMD_OPEN_LOG) PostMessageW(g_main, WM_COMMAND, LOWORD(w), 0);
        return 0;
    case WM_DESTROY: g_textWnd = nullptr; DeleteObject(font); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
static std::wstring ShareableText(const std::wstring &body) {
    std::wstring text = L"TwinPort " VERSION_TEXT L", VODKA " + (St(L"version").empty() ? std::wstring(L"?") : St(L"version")) + L", " + ModeName(Mode()) + L"\n\n" + body;
    wchar_t home[MAX_PATH];  // the text is made to be shared: without the name of the Windows account
    if (DWORD n = GetEnvironmentVariableW(L"USERPROFILE", home, MAX_PATH); n && n < MAX_PATH)
        for (size_t at; (at = text.find(home)) != std::wstring::npos;) text.replace(at, n, L"%USERPROFILE%");
    return text;
}
static void ShowText(const std::wstring &title, const std::wstring &body) {
    std::wstring text = ShareableText(body);
    std::wstring lines;
    for (wchar_t c : text) { if (c == L'\n') lines += L'\r'; lines += c; }
    if (!g_textWnd) {
        RECT r; GetWindowRect(g_main, &r);
        int dpi = GetDpiForWindow(g_main), w = MulDiv(760, dpi, 96), h = MulDiv(480, dpi, 96);
        g_textWnd = CreateWindowExW(0, L"TwinPortText", L"", WS_OVERLAPPEDWINDOW, (r.left + r.right - w) / 2, (r.top + r.bottom - h) / 2, w, h, g_main, nullptr, g_inst, nullptr);
    }
    SetWindowTextW(g_textWnd, (L"TwinPort - " + title).c_str());
    SetDlgItemTextW(g_textWnd, TEXT_EDIT, lines.c_str());
    ShowWindow(g_textWnd, SW_SHOWNORMAL);
    SetForegroundWindow(g_textWnd);
    SetFocus(GetDlgItem(g_textWnd, TEXT_EDIT));
}
static std::wstring Messages() {
    std::wstring all;
    for (const auto &line : g_console) all += line.text + L"\n";
    return all;
}

// Brought back from the taskbar: after --play (started minimized), a failure must be seen.
static void ShowMain() {
    if (IsIconic(g_main)) ShowWindow(g_main, SW_RESTORE);
    SetForegroundWindow(g_main);
}

// ---------------------------------------------------------------- scripts
static std::wstring g_output;  // what the running script said, shown whole if it fails
static std::wstring PowerShell() {
    wchar_t path[MAX_PATH];
    if (SearchPathW(nullptr, L"pwsh.exe", nullptr, MAX_PATH, path, nullptr)) return path;
    return L"powershell.exe";
}
static std::wstring Quote(const std::wstring &s) {  // PowerShell single-quoted literal
    std::wstring out = L"'";
    for (wchar_t c : s) { out += c; if (c == L'\'') out += c; }
    return out + L"'";
}
static void PostLine(const std::string &bytes) {
    std::string line = bytes;
    while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
    int n = MultiByteToWideChar(CP_UTF8, 0, line.c_str(), (int)line.size(), nullptr, 0);
    auto *w = new std::wstring(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, line.c_str(), (int)line.size(), w->data(), n);
    PostMessageW(g_main, WM_APP_LINE, 0, (LPARAM)w);
}
// The command line of one package script, its output in UTF-8.
static std::wstring ScriptCommand(const std::wstring &script, const std::wstring &args) {
    std::wstring command = L"$ErrorActionPreference='Stop'; [Console]::OutputEncoding=[Text.UTF8Encoding]::new($false); "
                           L"try { & " + Quote(g_pkg + (script.find(L'\\') == std::wstring::npos ? L"\\app\\" : L"\\") + script) + L" " + args +
                           L" 2>&1 | ForEach-Object { \"$_\" } } catch { 'ERROR: ' + $_.Exception.Message; exit 1 }";
    std::wstring cmdline = L"\"" + PowerShell() + L"\" -NoLogo -NoProfile -NonInteractive -ExecutionPolicy Bypass -Command \"" +
                           [&] { std::wstring e; for (wchar_t c : command) { if (c == L'"') e += L"\\\""; else e += c; } return e; }() + L"\"";
    return cmdline;
}
// Runs a command line with no window, on the calling thread; each output line goes to onLine. Returns the exit code.
template <class F> static DWORD RunHidden(std::wstring cmdline, F onLine) {
    SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE};
    HANDLE rd, wr;
    CreatePipe(&rd, &wr, &sa, 0);
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW si{sizeof si};
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = si.hStdError = wr;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    PROCESS_INFORMATION pi{};
    DWORD code = 1;
    if (CreateProcessW(nullptr, cmdline.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, g_pkg.c_str(), &si, &pi)) {
        CloseHandle(wr);
        std::string pending;
        char buf[4096];
        DWORD n;
        while (ReadFile(rd, buf, sizeof buf, &n, nullptr) && n) {
            pending.append(buf, n);
            for (size_t p; (p = pending.find('\n')) != std::string::npos; pending.erase(0, p + 1)) onLine(pending.substr(0, p));
        }
        if (!pending.empty()) onLine(pending);
        WaitForSingleObject(pi.hProcess, INFINITE);
        GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
    } else {
        CloseHandle(wr);
        onLine("ERROR: PowerShell could not be started.");
    }
    CloseHandle(rd);
    return code;
}
// Run one package script without a console window. Output lines come back as WM_APP_LINE.
static void RunScript(int task, const std::wstring &script, const std::wstring &args) {
    g_busy = true;
    if (task != TASK_STATUS) g_error = false;  // the status check that follows a failure must not hide it
    g_output.clear();
    InvalidateRect(g_main, nullptr, FALSE);
    std::thread([task, cmdline = ScriptCommand(script, args)] {
        PostMessageW(g_main, WM_APP_DONE, task, RunHidden(cmdline, PostLine));
    }).detach();
}
// Asks GitHub, on a thread of its own so Play never waits: update.ps1 -Check answers at most once a day.
static void CheckUpdate() {
    std::thread([cmdline = ScriptCommand(L"update.ps1", L"-Check -Current " + Quote(VERSION_TEXT))] {
        auto *out = new std::string;
        RunHidden(cmdline, [out](const std::string &line) { *out += line + "\n"; });
        PostMessageW(g_main, WM_APP_UPDATE, 0, (LPARAM)out);
    }).detach();
}
static void OnUpdateChecked(const std::string &out) {
    auto value = [&](const char *key) {
        size_t a = out.find(key);
        if (a == std::string::npos) return std::wstring();
        a += strlen(key);
        std::string v = out.substr(a, out.find_first_of("\r\n", a) - a);
        return v == "none" || v == "unknown" || v == "off" ? std::wstring() : Widen(v);
    };
    g_previous = value("previous=");
    std::wstring update = value("update=");
    if (!update.empty() && update != g_update) Log(L"[..] " + TF("launcher.update.log", "TwinPort {0} is available on GitHub: click the status bar, or Tools", {update}));
    g_update = update;
    InvalidateRect(g_main, nullptr, FALSE);
}
static int g_task = 0;
// Actions get the folder status.ps1 detected, so the scripts never prompt (they run with no console).
static std::wstring VodkaArg() {
    std::wstring dir = g_vodkaOverride.empty() ? St(L"vodkaDir") : g_vodkaOverride;
    return dir.empty() ? L"" : L" -Vodka " + Quote(dir);
}
static void Refresh() {
    g_task = TASK_STATUS; g_status.clear(); g_statusLoaded = false;
    RunScript(TASK_STATUS, L"status.ps1", g_vodkaOverride.empty() ? L"" : L" -Vodka " + Quote(g_vodkaOverride));
}

static void OnScriptLine(std::wstring line) {
    if (g_task == TASK_STATUS) {
        size_t eq = line.find(L'=');
        if (line.rfind(L"ERROR: ", 0) == 0) { Log(L"[!!] " + line.substr(7), C_TERM_ERR); return; }
        if (eq != std::wstring::npos) g_status[line.substr(0, eq)] = line.substr(eq + 1);
        return;
    }
    if (line.empty()) return;
    g_output += line + L"\n";
    if (line.rfind(L"ERROR: ", 0) == 0) Log(L"[!!] " + line.substr(7), C_TERM_ERR);
    else Log(L"  " + line, C_TERM_DIM);
}
static std::wstring PadList();
static void LogPads(int n) {
    if (n) {
        Log(L"[OK] " + PadCount(n));
        std::wstring list = PadList();
        for (size_t a = 0, b; (b = list.find(L'\n', a)) != std::wstring::npos; a = b + 1) Log(L"     " + list.substr(a, b - a), C_TERM_DIM);
    } else Log(L"[!!] " + T("launcher.pads.none", "No controller detected: see Tools, Controller diagnostic."), C_TERM_WARN);
}
static void ReportStatus() {
    if (St(L"vodkaDir").empty()) {
        Log(L"[!!] " + T("launcher.log.no_vodka", "VODKA not found: click Setup"), C_TERM_WARN);
        return;
    }
    std::wstring v = St(L"version");
    if (v == L"unknown" || v.empty()) Log(L"[!!] " + T("launcher.log.unsupported", "VODKA version not supported"), C_TERM_WARN);
    else Log(L"[OK] " + TF("launcher.log.runtime", "VODKA {0} runtime detected", {v}));
    Log(St(L"kerosene") == L"yes" ? L"[OK] " + T("launcher.log.kerosene", "Kerosene found in mods") : L"[--] " + T("launcher.log.no_kerosene", "No Kerosene in mods"),
        St(L"kerosene") == L"yes" ? C_TERM : C_TERM_DIM);
    if (g_pads >= 0) LogPads(g_pads);
    if (St(L"coopReady") == L"yes") Log(L"[OK] " + T("launcher.log.coop_ready", "Co-op patch ready"));
    else Log(L"[!!] " + T("launcher.log.no_runner", "No co-op runner for this VODKA"), C_TERM_WARN);
    if (St(L"nativeModsDisabled") == L"yes") Log(L"[!!] " + T("launcher.log.mods_disabled", "Mods are disabled in the VODKA launcher"), C_TERM_WARN);
}
static ULONGLONG g_holdPadsUntil;  // after Play, SDL waits this long for the game before taking the pads again
static void HoldPads(bool hold);
static void RetryRefusedPlay();
static void OnScriptDone(int task, DWORD code) {
    g_busy = false;
    g_task = 0;
    if (task == TASK_STATUS) {
        g_statusLoaded = true;
        // TwinPort always opens on Co-op: "open TwinPort, click Play" must start co-op whatever VODKA last ran.
        g_mods = St(L"externalMods") == L"On";
        if (!g_playRequested && !g_error) ReportStatus();  // keep the "click Play in VODKA" hint, or the error, in view
        if (g_argPlay && !g_autoPlayed) {  // TwinPort.exe --play: once, as soon as the folders are known
            g_autoPlayed = true;
            if (Enabled(ID_PLAY)) PostMessageW(g_main, WM_COMMAND, CMD_PLAY_NOW, 0);
            else { g_exitAfterGame = false; ShowMain(); }
        }
    } else {
        g_error = code != 0;
        if (code == 0 && task == TASK_PLAY) { g_playRequested = true; g_holdPadsUntil = GetTickCount64() + 10000; HoldPads(true); Log(L"[OK] " + (g_directRun ? T("launcher.log.direct", "Direct Play: the game is starting, no click in VODKA") : T("launcher.log.opened", "VODKA launcher opened: click Play"))); Log(L"[..] " + T("launcher.log.join", "In game, players 2 to 4 press START on their controller to join")); Log(L"[..] " + T("launcher.log.menu", "In game, F8 or RB + D-Pad Right opens the TwinPort menu")); }
        if (code == 0 && task == TASK_PLAY && !g_directRun) std::thread(RetryRefusedPlay).detach();
        if (code == 0 && task == TASK_VERIFY) Log(L"[OK] " + T("launcher.log.verified", "Co-op files verified"));
        if (code == 0 && task == TASK_UNINSTALL) Log(L"[OK] " + T("launcher.log.restored", "Solo restored: this folder can be removed"));
        bool pending = GetFileAttributesW((g_pkg + L"\\updates\\transaction.json").c_str()) != INVALID_FILE_ATTRIBUTES;
        if (code == 0 && task == TASK_RECOVER && !pending) { g_restart = true; DestroyWindow(g_main); return; }
        if (code == 0 && pending && (task == TASK_UPDATE || task == TASK_ROLLBACK)) { g_relaunch = true; DestroyWindow(g_main); return; }
        if (task == TASK_RECOVER) g_recoverFailed = code != 0;
        if (code != 0 && task == TASK_RECOVER) g_autoPlayed = true;  // a half-installed TwinPort does not start the game by itself
        if (code != 0) Log(L"[!!] " + TF("launcher.log.failed", "Failed (code {0})", {std::to_wstring(code)}), C_TERM_ERR);
        if (code != 0 && task == TASK_PLAY) { g_directRun = g_exitAfterGame = false; ShowMain(); }
        if (code != 0 && g_tv) { g_tvTitle = TF("launcher.log.failed", "Failed (code {0})", {std::to_wstring(code)}); g_tvMessage = g_output.empty() ? Messages() : g_output; }
        else if (code != 0) ShowText(TF("launcher.log.failed", "Failed (code {0})", {std::to_wstring(code)}), g_output + L"\n----\n" + Messages());
        Refresh();
    }
    InvalidateRect(g_main, nullptr, FALSE);
}

// ---------------------------------------------------------------- live checks: controllers and processes
// ---------------------------------------------------------------- controllers: XInput, assignment file, Game Controllers window
// The plugin reads coop-input.cfg (package root) every second and writes what the game really uses to
// coop-input-live.txt. Values: -1 auto, 0 none, 1 keyboard, 2-5 = XInput slot 0-3. Player n+2 is clone slot n.
// Up to 4 players: XInput has 4 slots and the runner shares 4 host pads; the game itself sees one pad (player 1).
typedef DWORD(WINAPI *XInputGetStateFn)(DWORD, XINPUT_STATE *);
typedef DWORD(WINAPI *XInputSetStateFn)(DWORD, XINPUT_VIBRATION *);
typedef DWORD(WINAPI *XInputBatteryFn)(DWORD, BYTE, XINPUT_BATTERY_INFORMATION *);
struct XInputCapsEx { XINPUT_CAPABILITIES caps; WORD vid, pid, version, unk1; DWORD unk2; };  // xinput1_4 ordinal 108, as SDL reads it
typedef DWORD(WINAPI *XInputCapsExFn)(DWORD, DWORD, DWORD, XInputCapsEx *);
static XInputGetStateFn g_xinput;
static XInputSetStateFn g_xinputSet;
static XInputBatteryFn g_xinputBattery;
static XInputCapsExFn g_xinputCapsEx;
static XINPUT_STATE g_ps[4];
static bool g_conn[4], g_resp[4], g_prevA[4];
static BYTE g_kind[4];
static int g_pref[4] = {-1, -1, -1, -1};
static int g_live[PLAYERS] = {-1, -1, -1, -1};
static bool g_liveValid;
static HWND g_ctl;
static int g_assignFor = -1, g_vibStep = -1, g_ctlHot = -1, g_ctlPressed = -1;
static DWORD g_assignStart, g_lastFullScan;
static std::wstring g_ctlMsg;

static bool LoadXInput() {
    if (g_xinput) return true;
    HMODULE m = LoadLibraryExW(L"xinput1_4.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!m) return false;
    g_xinput = (XInputGetStateFn)GetProcAddress(m, "XInputGetState");
    g_xinputSet = (XInputSetStateFn)GetProcAddress(m, "XInputSetState");
    g_xinputBattery = (XInputBatteryFn)GetProcAddress(m, "XInputGetBatteryInformation");
    g_xinputCapsEx = (XInputCapsExFn)GetProcAddress(m, (LPCSTR)108);
    return g_xinput != nullptr;
}
// Returns true when a pad appeared, vanished or answered for the first time. Empty slots are slow to query.
static bool XInputScan(bool emptySlotsToo) {
    bool changed = false;
    for (DWORD i = 0; i < XUSER_MAX_COUNT; i++) {
        if (!emptySlotsToo && !g_conn[i]) continue;
        XINPUT_STATE s{};
        bool c = g_xinput(i, &s) == ERROR_SUCCESS;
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
// Every controller Windows knows, Xbox or not: XInput alone hides the others, so a pad the game cannot use looked unplugged.
struct HidPad { std::wstring name; DWORD vid, pid; bool xinput; };
// Steam Input's virtual Xbox 360 pad: SDL, so the game, leaves it out and reads the real controller behind it.
static bool IsSteamVirtual(DWORD vid, DWORD pid) { return vid == 0x28DE && pid == 0x11FF; }
static bool XInputIsSteamVirtual(DWORD user) {
    XInputCapsEx c{};
    return g_xinputCapsEx && g_xinputCapsEx(1, user, 0, &c) == ERROR_SUCCESS && IsSteamVirtual(c.vid, c.pid);
}
static bool IsPlayStation(const HidPad &p) {  // the models VODKA reads by itself (DualShock 4, DualSense)
    return !p.xinput && p.vid == 0x054C && (p.pid == 0x05C4 || p.pid == 0x09CC || p.pid == 0x0BA0 || p.pid == 0x0CE6 || p.pid == 0x0DF2);
}
static std::vector<HidPad> HidPads(bool names) {
    std::vector<HidPad> pads;
    UINT n = 0;
    if (GetRawInputDeviceList(nullptr, &n, sizeof(RAWINPUTDEVICELIST)) == (UINT)-1 || !n) return pads;
    std::vector<RAWINPUTDEVICELIST> list(n += 8);  // some room for one plugged in meanwhile
    n = GetRawInputDeviceList(list.data(), &n, sizeof(RAWINPUTDEVICELIST));
    if (n == (UINT)-1) return pads;
    for (UINT i = 0; i < n; i++) {
        RID_DEVICE_INFO info{sizeof info};
        UINT size = sizeof info;
        if (list[i].dwType != RIM_TYPEHID || GetRawInputDeviceInfoW(list[i].hDevice, RIDI_DEVICEINFO, &info, &size) == (UINT)-1) continue;
        if (info.hid.usUsagePage != 1 || (info.hid.usUsage != 4 && info.hid.usUsage != 5)) continue;  // joystick, gamepad
        wchar_t path[512]{};
        size = 511;
        if (GetRawInputDeviceInfoW(list[i].hDevice, RIDI_DEVICENAME, path, &size) == (UINT)-1) continue;
        HidPad pad{L"", info.hid.dwVendorId, info.hid.dwProductId, wcsstr(path, L"IG_") || wcsstr(path, L"ig_")};
        if (names) {
            HANDLE f = CreateFileW(path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
            wchar_t name[128]{};
            if (f != INVALID_HANDLE_VALUE) { if (HidD_GetProductString(f, name, sizeof name - sizeof *name)) pad.name = name; CloseHandle(f); }
        }
        pads.push_back(pad);
    }
    return pads;
}
static const wchar_t *PlayStationName(DWORD pid) {
    return pid == 0x0CE6 ? L"DualSense" : pid == 0x0DF2 ? L"DualSense Edge" : pid == 0x0BA0 ? L"DualShock 4 (USB adapter)" : L"DualShock 4";
}

// ---------------------------------------------------------------- controllers through SDL3, as the co-op runner reads them
// The runner reads the host pads through VODKA's SDL3.dll with these hints, each new pad in the first free slot in the
// order SDL lists them (from 0 at its start), PlayStation pads left to its own HID reader. Reading them the same way
// here gives the game's slots and the real names, Switch Pro and 8BitDo included. Without SDL3.dll, XInput as in 0.9.2.
// SDL is let go from Play until the game has closed: two processes must not drive one HIDAPI pad (Switch Pro).
struct SdlGuid { BYTE data[16]; };
static struct {
    HMODULE dll;
    bool on, broken;
    bool(__cdecl *SetHint)(const char *, const char *);
    void(__cdecl *SetMainReady)();
    bool(__cdecl *Init)(unsigned);
    void(__cdecl *Quit)();
    void(__cdecl *SetJoystickEventsEnabled)(bool);
    void(__cdecl *SetGamepadEventsEnabled)(bool);
    void(__cdecl *UpdateGamepads)();
    unsigned *(__cdecl *GetGamepads)(int *);
    void(__cdecl *Free)(void *);
    const char *(__cdecl *NameForID)(unsigned);
    const char *(__cdecl *PathForID)(unsigned);
    WORD(__cdecl *VendorForID)(unsigned);
    WORD(__cdecl *ProductForID)(unsigned);
    int(__cdecl *TypeForID)(unsigned);
    SdlGuid(__cdecl *GuidForID)(unsigned);
    void *(__cdecl *Open)(unsigned);
    void(__cdecl *Close)(void *);
    bool(__cdecl *Button)(void *, int);
    short(__cdecl *Axis)(void *, int);
    bool(__cdecl *Rumble)(void *, WORD, WORD, unsigned);
    int(__cdecl *Label)(int, int);
    int(__cdecl *Version)();
} g_sdl;
// A slot's pad as SDL lists it. Kept as it was at Play while the game has SDL (g_sdlHeld).
struct PadInfo { unsigned id; void *gp; std::wstring name; WORD vid, pid; int type; char driver; bool xinput; };
static PadInfo g_info[4];
static bool g_sdlHeld;            // the game has the pads: g_info is the list of before Play
static int g_xslot[4] = {-1, -1, -1, -1};  // while held: the XInput user index of each Xbox slot
static int g_beyond;              // pads past the 4 slots, which the game leaves out

static bool SdlLoad() {
    if (g_sdl.dll) return true;
    std::wstring dir = St(L"vodkaDir");
    if (g_sdl.broken || dir.empty()) return false;  // no folder yet: the status comes a moment after the start
    g_sdl.broken = true;  // until every function is found
    HMODULE m = LoadLibraryExW((dir + L"\\SDL3.dll").c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!m) return false;
    struct { void *fn; const char *name; } fns[] = {
        {&g_sdl.SetHint, "SDL_SetHint"}, {&g_sdl.SetMainReady, "SDL_SetMainReady"}, {&g_sdl.Init, "SDL_Init"}, {&g_sdl.Quit, "SDL_Quit"},
        {&g_sdl.SetJoystickEventsEnabled, "SDL_SetJoystickEventsEnabled"}, {&g_sdl.SetGamepadEventsEnabled, "SDL_SetGamepadEventsEnabled"},
        {&g_sdl.UpdateGamepads, "SDL_UpdateGamepads"}, {&g_sdl.GetGamepads, "SDL_GetGamepads"}, {&g_sdl.Free, "SDL_free"},
        {&g_sdl.NameForID, "SDL_GetGamepadNameForID"}, {&g_sdl.PathForID, "SDL_GetGamepadPathForID"}, {&g_sdl.VendorForID, "SDL_GetGamepadVendorForID"},
        {&g_sdl.ProductForID, "SDL_GetGamepadProductForID"}, {&g_sdl.TypeForID, "SDL_GetGamepadTypeForID"}, {&g_sdl.GuidForID, "SDL_GetGamepadGUIDForID"},
        {&g_sdl.Open, "SDL_OpenGamepad"}, {&g_sdl.Close, "SDL_CloseGamepad"}, {&g_sdl.Button, "SDL_GetGamepadButton"}, {&g_sdl.Axis, "SDL_GetGamepadAxis"},
        {&g_sdl.Rumble, "SDL_RumbleGamepad"}, {&g_sdl.Label, "SDL_GetGamepadButtonLabelForType"}, {&g_sdl.Version, "SDL_GetVersion"}};
    for (auto &f : fns)
        if (!(*(FARPROC *)f.fn = GetProcAddress(m, f.name))) { FreeLibrary(m); return false; }
    g_sdl.dll = m;
    g_sdl.broken = false;
    return true;
}
static bool SdlStart() {
    if (g_sdl.on) return true;
    if (!SdlLoad()) return false;
    g_sdl.SetMainReady();  // SDL_Init refuses a process whose entry point is not SDL's without it
    g_sdl.SetHint("SDL_TIMER_RESOLUTION", "0");
    g_sdl.SetHint("SDL_NO_SIGNAL_HANDLERS", "1");
    g_sdl.SetHint("SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS", "1");
    // VODKA's "PlayStation input": auto and native leave Sony pads to the runner's HID reader, sdl gives them to SDL.
    const bool psToHid = St(L"dsInput") != L"sdl";
    g_sdl.SetHint("SDL_JOYSTICK_HIDAPI_PS4", psToHid ? "0" : nullptr);
    g_sdl.SetHint("SDL_JOYSTICK_HIDAPI_PS5", psToHid ? "0" : nullptr);
    g_sdl.SetHint("SDL_GAMECONTROLLER_IGNORE_DEVICES", psToHid ? "0x054C/0x05C4,0x054C/0x09CC,0x054C/0x0BA0,0x054C/0x0CE6,0x054C/0x0DF2" : nullptr);
    // The mappings switch-mode.ps1 gives the game (SDL_GameControllerDB), unless the player set a file of their own.
    std::wstring db = g_pkg + L"\\payload\\" + St(L"version") + L"\\gamecontrollerdb.txt";
    if (!GetEnvironmentVariableW(L"SDL_GAMECONTROLLERCONFIG_FILE", nullptr, 0) && GetFileAttributesW(db.c_str()) != INVALID_FILE_ATTRIBUTES)
        g_sdl.SetHint("SDL_GAMECONTROLLERCONFIG_FILE", Utf8(db).c_str());
    if (!g_sdl.Init(0x2000)) { g_sdl.Quit(); g_sdl.broken = true; return false; }  // SDL_INIT_GAMEPAD; XInput from now on
    g_sdl.SetJoystickEventsEnabled(false);  // nothing reads SDL's events: the state is read from the pads, as the runner does
    g_sdl.SetGamepadEventsEnabled(false);
    for (auto &p : g_info) p = PadInfo{};
    g_sdl.on = true;
    g_sdlHeld = false;
    return true;
}
static void SdlStop() {
    if (!g_sdl.on) return;
    for (auto &p : g_info) if (p.gp) { g_sdl.Close(p.gp); p.gp = nullptr; }
    g_sdl.Quit();
    g_sdl.on = false;
}
// SDL's pad as XInput's, with the runner's button table (sdl.rs): by position, south = A, touchpad click = Back.
static XINPUT_GAMEPAD SdlState(void *gp) {
    static const struct { int button; WORD bit; } MAP[] = {
        {0, XINPUT_GAMEPAD_A}, {1, XINPUT_GAMEPAD_B}, {2, XINPUT_GAMEPAD_X}, {3, XINPUT_GAMEPAD_Y}, {4, XINPUT_GAMEPAD_BACK},
        {6, XINPUT_GAMEPAD_START}, {7, XINPUT_GAMEPAD_LEFT_THUMB}, {8, XINPUT_GAMEPAD_RIGHT_THUMB}, {9, XINPUT_GAMEPAD_LEFT_SHOULDER},
        {10, XINPUT_GAMEPAD_RIGHT_SHOULDER}, {11, XINPUT_GAMEPAD_DPAD_UP}, {12, XINPUT_GAMEPAD_DPAD_DOWN}, {13, XINPUT_GAMEPAD_DPAD_LEFT},
        {14, XINPUT_GAMEPAD_DPAD_RIGHT}, {20, XINPUT_GAMEPAD_BACK}};
    XINPUT_GAMEPAD g{};
    for (const auto &m : MAP) if (g_sdl.Button(gp, m.button)) g.wButtons |= m.bit;
    auto up = [](short v) { return (SHORT)(v == -32768 ? 32767 : -v); };  // SDL's y grows downwards
    auto trigger = [](short v) { return (BYTE)(std::max<int>(v, 0) * 255 / 32767); };
    g.sThumbLX = g_sdl.Axis(gp, 0);
    g.sThumbLY = up(g_sdl.Axis(gp, 1));
    g.sThumbRX = g_sdl.Axis(gp, 2);
    g.sThumbRY = up(g_sdl.Axis(gp, 3));
    g.bLeftTrigger = trigger(g_sdl.Axis(gp, 4));
    g.bRightTrigger = trigger(g_sdl.Axis(gp, 5));
    return g;
}
// The slots the runner gives at its start: SDL's list in order, from 0. The pads are opened (read, rumble) only
// while the Game Controllers window is open. Returns true when a pad came, went or answered for the first time.
static bool SdlScan(bool open) {
    g_sdl.UpdateGamepads();
    int n = 0;
    unsigned *ids = g_sdl.GetGamepads(&n);
    if (!ids) n = 0;
    PadInfo next[4]{};
    for (int i = 0; i < n && i < 4; i++) {
        PadInfo &p = next[i];
        p.id = ids[i];
        for (auto &q : g_info) if (q.id == p.id && q.gp) { p.gp = q.gp; q.gp = nullptr; }
        const char *name = g_sdl.NameForID(p.id), *path = g_sdl.PathForID(p.id);
        p.name = Widen(name ? name : "");
        p.vid = g_sdl.VendorForID(p.id);
        p.pid = g_sdl.ProductForID(p.id);
        p.type = g_sdl.TypeForID(p.id);
        p.driver = (char)g_sdl.GuidForID(p.id).data[14];  // 'h' HIDAPI, 'x' XInput, 'r' Raw Input, 'w' WGI, 0 DirectInput
        // An Xbox pad (or Steam's virtual one) also answers through XInput: its Raw Input path carries IG_.
        p.xinput = p.driver == 'x' || (path && (strstr(path, "IG_") || strstr(path, "ig_") || !_strnicmp(path, "XInput", 6)));
    }
    g_beyond = std::max(n - 4, 0);
    if (ids) g_sdl.Free(ids);
    for (auto &q : g_info) if (q.gp) g_sdl.Close(q.gp);  // the pads that went
    bool changed = false;
    for (int i = 0; i < 4; i++) {
        PadInfo &p = next[i];
        if (open && p.id && !p.gp) p.gp = g_sdl.Open(p.id);
        if (!open && p.gp) { g_sdl.Close(p.gp); p.gp = nullptr; }
        bool c = p.id != 0;
        if (c != g_conn[i] || p.id != g_info[i].id) { changed = true; g_resp[i] = false; g_ps[i] = XINPUT_STATE{}; }
        g_kind[i] = BATTERY_TYPE_UNKNOWN;
        if (p.gp) {
            XINPUT_GAMEPAD g = SdlState(p.gp);
            if (memcmp(&g, &g_ps[i].Gamepad, sizeof g)) {
                g_ps[i].dwPacketNumber++;
                if (!g_resp[i] && g_ps[i].dwPacketNumber > 1) { changed = true; g_resp[i] = true; }  // the first read is not an answer
                g_ps[i].Gamepad = g;
            }
        } else g_ps[i] = XINPUT_STATE{};
        g_conn[i] = c;
        g_info[i] = std::move(p);
    }
    return changed;
}
// While the game has SDL: the pads seen before Play stay listed; the Xbox ones still answer through XInput, which
// SDL lists in XInput's order (checked with virtual pads), so the n-th XInput pad is the n-th Xbox slot. Steam's
// virtual pad has an XInput user but no SDL slot: skipped, or every Xbox slot after it would read its neighbour.
// shortcut: a pad plugged or unplugged during the game shows here only after it; the live file says what the game uses.
static bool HeldScan() {
    bool changed = false;
    int k = 0;
    for (DWORD x = 0; x < XUSER_MAX_COUNT; x++) {
        XINPUT_STATE s{};
        if (g_xinput(x, &s) != ERROR_SUCCESS || XInputIsSteamVirtual(x)) continue;
        while (k < 4 && !(g_info[k].id && g_info[k].xinput)) k++;
        if (k == 4) break;
        if (g_xslot[k] == (int)x && s.dwPacketNumber != g_ps[k].dwPacketNumber && !g_resp[k]) { changed = true; g_resp[k] = true; }
        g_xslot[k] = (int)x;
        g_ps[k] = s;
        k++;
    }
    return changed;
}
static void HoldPads(bool hold) {
    if (hold == g_sdlHeld || (hold && !g_sdl.on)) return;
    if (hold) {
        SdlStop();
        g_sdlHeld = true;
        for (int i = 0; i < 4; i++) { g_xslot[i] = -1; g_resp[i] = false; g_ps[i] = XINPUT_STATE{}; }
    } else {
        g_sdlHeld = false;
        SdlStart();
    }
}
static bool UsingSdl() { return g_sdl.on || g_sdlHeld; }
// The slots as the game will give them: SDL's, or XInput's when VODKA has no SDL3.dll (0.9.2's way).
static bool ScanPads(bool emptySlotsToo) {
    if (g_sdl.on) return SdlScan(g_ctl != nullptr || g_tv);  // open: read in the Game Controllers window and on the TV screen
    if (g_sdlHeld) return HeldScan();
    return XInputScan(emptySlotsToo);
}
static int g_psPads = 0;
static std::vector<std::wstring> g_psNames;
// The real name of the pad in a slot, when known: SDL's, or the model of a PlayStation pad the runner reads by HID.
static bool Here(int slot);
static std::wstring PadName(int slot) {
    if (slot < 0 || slot >= 4) return L"";
    if (g_conn[slot]) return UsingSdl() ? g_info[slot].name : L"";
    if (!Here(slot)) return L"";
    size_t k = 0;  // PlayStation pads fill the free slots in order
    for (int i = 0; i < slot; i++) k += !g_conn[i];
    return k < g_psNames.size() ? g_psNames[k] : L"";
}
// Connected for the game: PlayStation pads, which XInput does not see, take the free slots in order, as in the runner.
static bool Here(int slot) {
    int left = g_psPads;
    for (int i = 0; i <= slot; i++) {
        if (g_conn[i]) { if (i == slot) return true; }
        else if (i == slot) return left > 0;
        else left--;
    }
    return false;
}
static std::string ReadSmall(const std::wstring &path) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return "";
    char buf[512];
    DWORD n = 0;
    if (!ReadFile(f, buf, sizeof buf - 1, &n, nullptr)) n = 0;
    CloseHandle(f);
    return std::string(buf, n);
}
static std::string ReadText(const std::wstring &path) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return "";
    std::string s(256 * 1024, '\0');  // a language file is a few KB
    DWORD n = 0;
    if (!ReadFile(f, s.data(), (DWORD)s.size(), &n, nullptr)) n = 0;
    CloseHandle(f);
    s.resize(n);
    return s;
}
static std::string WindowsLanguage() {
    ULONG count = 0, len = 0;
    if (!GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, nullptr, &len) || !len) return "";
    std::wstring buf(len, L'\0');
    if (!GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &count, buf.data(), &len)) return "";
    for (const wchar_t *p = buf.c_str(); *p; p += wcslen(p) + 1)
        if (std::string code = twinport_i18n::match_locale(Utf8(p)); !code.empty()) return code;
    return "";
}
static std::wstring MenuName(int i) {
    switch (i) {
    case 0: return T("launcher.menu.file", "&File");
    case 1: return T("launcher.menu.options", "&Options");
    case 2: return T("launcher.menu.tools", "&Tools");
    default: return T("launcher.menu.help", "&Help");
    }
}
static int MenuForKey(wchar_t key) {
    for (int i = 0; i < 4; i++) {
        std::wstring n = MenuName(i);
        size_t a = n.find(L'&');
        if (a + 1 < n.size() && towupper(n[a + 1]) == towupper(key)) return i;
    }
    const wchar_t *fallback = L"FOTH";  // English letters keep working in every language
    for (int i = 0; i < 4; i++) if (towupper(key) == fallback[i]) return i;
    return -1;
}
static void LoadLanguage() {
    std::string choice = ReadText(g_pkg + L"\\language.txt");
    while (!choice.empty() && isspace((unsigned char)choice.back())) choice.pop_back();
    if (choice.size() >= 3 && !choice.compare(0, 3, "\xEF\xBB\xBF")) choice.erase(0, 3);
    g_langChoice = twinport_i18n::match_locale(choice).empty() ? "auto" : twinport_i18n::match_locale(choice);
    std::string code = twinport_i18n::resolve(g_langChoice == "auto" ? "" : g_langChoice, "", WindowsLanguage());
    g_text.load(code, code == "en" ? "" : ReadText(g_pkg + L"\\lang\\" + Widen(code) + L".ini"));
    // MS Sans Serif and Fixedsys are cp1252 bitmap fonts: Cyrillic and Chinese need fonts that have the glyphs
    const bool ru = code == "ru", zh = code == "zh-CN";
    const wchar_t *ui = ru ? L"Microsoft Sans Serif" : zh ? L"SimSun" : L"MS Sans Serif";
    for (HFONT f : {fUi, fUiBold, fTitle, fButton, fSmall, fTerm}) if (f) DeleteObject(f);
    fUi = MakeFont(ui, zh ? 12 : 13, FW_NORMAL);
    fUiBold = MakeFont(ui, zh ? 12 : 13, FW_BOLD);
    fTitle = MakeFont(L"MS Sans Serif", 16, FW_BOLD);  // only draws the Latin brand caption
    fButton = MakeFont(ui, 20, FW_BOLD);
    fSmall = MakeFont(ui, zh ? 12 : 11, FW_NORMAL);
    fTerm = ru ? MakeFont(L"Lucida Console", 13, FW_NORMAL) : zh ? MakeFont(L"NSimSun", 14, FW_NORMAL) : MakeFont(L"Fixedsys", 15, FW_NORMAL);
    // menu bar entries grow with their translated names, never below the original widths
    static const int MIN_W[4] = {42, 68, 52, 46};
    HDC dc = GetDC(nullptr);
    HGDIOBJ old = SelectObject(dc, fUi);
    int x = 8;
    for (int i = 0; i < 4; i++) {
        RECT m{0, 0, 0, 0};
        std::wstring name = MenuName(i);
        DrawTextW(dc, name.c_str(), (int)name.size(), &m, DT_CALCRECT | DT_SINGLELINE);
        int w = std::max(MIN_W[i], (int)(m.right - m.left) + 18);
        g_menuRects[i] = RECT{x, 34, x + w, 54};
        x += w + 4;
    }
    SelectObject(dc, old);
    ReleaseDC(nullptr, dc);
}
static void SaveLanguage(const std::string &choice) {
    std::wstring path = g_pkg + L"\\language.txt", tmp = path + L".tmp";
    HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    DWORD n = 0;
    bool ok = f != INVALID_HANDLE_VALUE && WriteFile(f, choice.data(), (DWORD)choice.size(), &n, nullptr) && n == choice.size();
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    for (int i = 0; ok && i < 5; i++) {  // the plugin may be reading the file at that instant
        if (MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) break;
        if (i == 4) ok = false; else Sleep(50);
    }
    if (!ok) { DeleteFileW(tmp.c_str()); Log(L"[!!] " + T("launcher.log.lang_failed", "Could not save the language"), C_TERM_ERR); return; }
    LoadLanguage();
    Log(L"[OK] " + TF("launcher.log.language", "Language: {0}", {choice == "auto" ? T("launcher.lang.auto", "automatic") : Widen(g_text.code())}));
    InvalidateRect(g_main, nullptr, FALSE);
    if (g_ctl) InvalidateRect(g_ctl, nullptr, FALSE);
}
static std::vector<int> Numbers(const std::string &text, const char *header) {
    std::vector<int> v;
    size_t h = strlen(header);
    if (text.compare(0, h, header)) return v;
    for (const char *p = text.c_str() + h; *p;) {
        char *e;
        long x = strtol(p, &e, 10);
        if (e == p) break;
        v.push_back((int)x);
        p = e;
    }
    return v;
}
static void ReadPrefs() {
    std::vector<int> v = Numbers(ReadSmall(g_pkg + L"\\coop-input.cfg"), "coop-input-v1");
    if (v.size() < 4) return;
    for (int i = 0; i < 4; i++) if (v[i] < -1 || v[i] > 5) return;
    // A device chosen twice (hand-edited file): the later player falls back to auto, as the plugin reads it.
    for (int i = 0; i < 4; i++) {
        g_pref[i] = v[i];
        for (int j = 0; j < i; j++) if (v[i] >= 1 && g_pref[j] == v[i]) g_pref[i] = -1;
    }
}
static void SavePrefs() {
    char buf[96];
    int n = sprintf_s(buf, "coop-input-v1\n%d\n%d\n%d\n%d\n", g_pref[0], g_pref[1], g_pref[2], g_pref[3]);
    std::wstring path = g_pkg + L"\\coop-input.cfg", tmp = path + L".tmp";
    HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    DWORD w = 0;
    bool ok = f != INVALID_HANDLE_VALUE && WriteFile(f, buf, (DWORD)n, &w, nullptr) && w == (DWORD)n;
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    // The game may be reading the file at this instant: retry the replace briefly.
    bool moved = false;
    for (int k = 0; ok && !moved && k < 10; k++) {
        moved = MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
        if (!moved) Sleep(20);
    }
    if (!moved) { DeleteFileW(tmp.c_str()); Log(L"[!!] " + T("launcher.log.save_failed", "Could not save the controller assignment"), C_TERM_ERR); }
}
// The live file counts only while its process is a running vodka-coop.exe.
static void ReadLive() {
    std::vector<int> v = Numbers(ReadSmall(g_pkg + L"\\coop-input-live.txt"), "coop-input-live-v1");
    bool ok = false;
    if (v.size() >= 3 && v[0] > 0) {
        HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, (DWORD)v[0]);
        if (p) {
            wchar_t img[MAX_PATH];
            DWORD n = MAX_PATH, code = 0;
            if (QueryFullProcessImageNameW(p, 0, img, &n) && GetExitCodeProcess(p, &code) && code == STILL_ACTIVE) {
                const wchar_t *name = wcsrchr(img, L'\\');
                ok = !_wcsicmp(name ? name + 1 : img, L"vodka-coop.exe");
            }
            CloseHandle(p);
        }
    }
    g_liveValid = ok;
    for (int p = 0; p < PLAYERS; p++) g_live[p] = ok && v.size() > (size_t)p + 1 ? v[p + 1] : -1;  // 0.3.1 plugins list 2 players
}
// Slot a player gets: the explicit choice, else the first connected pad no other player has chosen and no
// earlier automatic player takes, as the plugin does.
static int Slot(int p) {
    int v = g_pref[p];
    if (v >= 2) return v - 2;
    if (v != -1) return -1;
    bool taken[XUSER_MAX_COUNT]{};
    for (int q = 0; q < PLAYERS; q++) {
        int s = q == p ? -1 : g_pref[q] >= 2 ? g_pref[q] - 2 : q < p ? Slot(q) : -1;
        if (s >= 0) taken[s] = true;
    }
    for (int i = 0; i < XUSER_MAX_COUNT; i++) if (Here(i) && !taken[i]) return i;
    return -1;
}
static int Effective(int p) { int s = Slot(p); return s >= 0 ? s + 2 : g_pref[p]; }
static std::wstring DeviceName(int v) {
    if (v >= 2) return TF("launcher.pad_n", "Pad {0}", {std::to_wstring(v - 1)});
    return v == 1 ? T("device.keyboard", "Keyboard") : v == 0 ? T("launcher.device.none", "None") : T("launcher.device.auto", "Auto");
}
static std::wstring NamedPad(int slot) {  // "Pad 2 - Pro Controller"
    std::wstring name = PadName(slot);
    return DeviceName(slot + 2) + (name.empty() ? L"" : L" - " + name);
}
static std::wstring PlayerText(int p) {
    if (!g_xinput) return T("launcher.xinput_missing", "XInput unavailable");
    int v = g_pref[p], s = Slot(p);
    std::wstring t = v == 0 || v == 1 ? DeviceName(v)
                   : s < 0 ? (p == 0 ? T("launcher.player.auto_disconnected", "Disconnected (auto)") : T("launcher.pads.waiting", "waiting"))
                   : DeviceName(s + 2) + (Here(s) ? L"" : T("launcher.player.disconnected", ": Disconnected"));
    if (!g_liveValid) return t;
    if (g_live[p] == Effective(p)) return t + T("launcher.player.in_game", ", in game");
    // Players 2-4 are not in the game until they press START on their controller.
    if (p > 0 && g_live[p] == 0 && s >= 0 && Here(s)) return t + T("launcher.player.press_start", ", START to join");
    return t + TF("launcher.player.game_uses", ", game: {0}", {DeviceName(g_live[p])});
}
static std::wstring PadList() {  // one line per slot whose pad has a known name
    std::wstring s;
    for (int i = 0; i < XUSER_MAX_COUNT; i++)
        if (Here(i) && !PadName(i).empty()) s += TF("launcher.pad_n", "Pad {0}", {std::to_wstring(i + 1)}) + L": " + PadName(i) + L"\n";
    return s;
}
static void PollPads() {
    if (!LoadXInput()) return;
    // From Play until a few seconds after the game, the game's SDL has the pads.
    if (g_gameRunning) g_holdPadsUntil = GetTickCount64() + 10000;
    bool hold = g_gameRunning || (g_playRequested && g_launcherRunning) || GetTickCount64() < g_holdPadsUntil;
    HoldPads(hold);
    if (!hold && !g_sdl.on) SdlStart();
    int before[8] = {g_pref[0], g_pref[1], g_pref[2], g_pref[3], g_live[0], g_live[1], g_live[2], g_live[3]};
    bool changed = ScanPads(true);
    ReadPrefs();
    ReadLive();
    int after[8] = {g_pref[0], g_pref[1], g_pref[2], g_pref[3], g_live[0], g_live[1], g_live[2], g_live[3]};
    changed = changed || memcmp(before, after, sizeof before);
    int n = 0;
    for (bool c : g_conn) n += c;
    int ps = 0;
    std::vector<std::wstring> psNames;
    // With VODKA's PlayStation input on SDL, SDL lists Sony pads itself: none is added.
    if (!(UsingSdl() && St(L"dsInput") == L"sdl"))
        for (const auto &pad : HidPads(false))
            if (IsPlayStation(pad)) { ps++; psNames.push_back(PlayStationName(pad.pid)); }
    changed = changed || ps != g_psPads;
    g_psPads = ps;
    g_psNames = psNames;
    n = std::min(n + ps, PLAYERS);
    static std::wstring listed;
    std::wstring list = PadList();
    if (n != g_pads || list != listed) {
        bool first = g_pads < 0;
        g_pads = n;
        listed = list;
        changed = true;
        if (!first || g_statusLoaded) LogPads(n);
    }
    if (changed) { InvalidateRect(g_main, nullptr, FALSE); if (g_ctl) InvalidateRect(g_ctl, nullptr, FALSE); }
}

static const int CW = 600, CH = 538;
static const RECT CTL_CLOSE = {CW - 22, 6, CW - 6, 20};
// Buttons: Assign P1-P4 (0-3), vibration (4), refresh (5), close (6). Hit code 7 = the X, 8 = the title bar.
enum { BTN_VIBRATE = PLAYERS, BTN_REFRESH, BTN_CLOSE, BTN_COUNT, HIT_X = BTN_COUNT, HIT_TITLE };
static std::wstring CtlButtonText(int i) {
    if (i < PLAYERS) return TF("launcher.pads.assign", "Assign P{0}", {std::to_wstring(i + 1)});
    if (i == BTN_VIBRATE) return T("launcher.pads.vibrate", "Vibrate");
    if (i == BTN_REFRESH) return T("launcher.pads.refresh", "Refresh");
    return T("launcher.pads.close", "Close");
}
static RECT CtlButton(int i) { return RECT{10 + i * 83, CH - 32, 10 + i * 83 + 79, CH - 8}; }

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
    // The face buttons by position (south, east, west, north), labelled as on the pad: a Switch Pro has B at the bottom.
    static const wchar_t *LABEL[] = {L"?", L"A", L"B", L"X", L"Y", L"x", L"o", L"#", L"^"};  // SDL_GamepadButtonLabel; PlayStation shapes
    const wchar_t *face[4] = {L"A", L"B", L"X", L"Y"};
    if (live && g_sdl.Label && UsingSdl() && g_info[slot].id)
        for (int b = 0; b < 4; b++) { int l = g_sdl.Label(g_info[slot].type, b); if (l > 0 && l < 9) face[b] = LABEL[l]; }
    PadButton(dc, RECT{ax - 7, ay - 22, ax + 8, ay - 7}, face[3], on(XINPUT_GAMEPAD_Y), RGB(176, 144, 0));
    PadButton(dc, RECT{ax - 7, ay + 8, ax + 8, ay + 23}, face[0], on(XINPUT_GAMEPAD_A), RGB(0, 144, 0));
    PadButton(dc, RECT{ax - 22, ay - 7, ax - 7, ay + 8}, face[2], on(XINPUT_GAMEPAD_X), RGB(0, 0, 192));
    PadButton(dc, RECT{ax + 8, ay - 7, ax + 23, ay + 8}, face[1], on(XINPUT_GAMEPAD_B), RGB(192, 0, 0));
    PadButton(dc, RECT{x + 101, y + 58, x + 131, y + 71}, L"Back", on(XINPUT_GAMEPAD_BACK), C_NAVY);
    PadButton(dc, RECT{x + 135, y + 58, x + 165, y + 71}, L"Start", on(XINPUT_GAMEPAD_START), C_NAVY);
    std::wstring label = live ? DeviceName(slot + 2) : T("launcher.pads.not_connected", "Not connected");
    Text(dc, label, RECT{x + 96, y + 78, x + 170, y + 92}, fSmall, live ? C_BLACK : C_SHADOW, DT_CENTER | DT_SINGLELINE);
}
static void PaintControllers(HDC dc) {
    Fill(dc, 0, 0, CW, CH, C_FACE);
    Raised(dc, RECT{0, 0, CW, CH});
    Fill(dc, 3, 3, CW - 3, 23, C_NAVY);
    Text(dc, T("launcher.pads.title", "Game Controllers"), RECT{8, 3, CW - 30, 23}, fUiBold, C_WHITE, DT_VCENTER | DT_SINGLELINE);
    RECT c = CTL_CLOSE;
    bool down = g_ctlPressed == HIT_X && g_ctlHot == HIT_X;
    Fill(dc, c.left, c.top, c.right, c.bottom, C_FACE);
    if (down) Pushed(dc, c); else Raised(dc, c);
    for (int i = 0; i < 6; i++) { int x = c.left + 4 + down, y = c.top + 3 + down; Fill(dc, x + i, y + i, x + i + 2, y + i + 1, C_BLACK); Fill(dc, x + 5 - i, y + i, x + 7 - i, y + i + 1, C_BLACK); }
    for (int p = 0; p < PLAYERS; p++) {
        RECT box{10 + (p % 2) * 294, 34 + (p / 2) * 180, 296 + (p % 2) * 294, 206 + (p / 2) * 180};
        Etched(dc, box);
        int s = Slot(p);
        std::wstring title = L" " + TF("launcher.pads.box", "Player {0}: {1}", {std::to_wstring(p + 1),
                             g_pref[p] == 0 || g_pref[p] == 1 ? DeviceName(g_pref[p]) : s < 0 ? T("launcher.pads.waiting", "waiting") : NamedPad(s)}) +
                             (g_pref[p] == -1 ? T("launcher.pads.auto_suffix", " (auto)") : std::wstring{}) + L" ";
        SIZE sz; SelectObject(dc, fUi); GetTextExtentPoint32W(dc, title.c_str(), (int)title.size(), &sz);
        Fill(dc, box.left + 8, box.top - 7, box.left + 8 + sz.cx, box.top + 7, C_FACE);
        Text(dc, title, RECT{box.left + 8, box.top - 7, box.right, box.top + 7}, fUi, C_BLACK, DT_VCENTER | DT_SINGLELINE);
        DrawPad(dc, box.left + 10, box.top + 14, s);
    }
    RECT list{10, 392, 590, 470};
    Sunken(dc, list);
    Fill(dc, list.left + 2, list.top + 2, list.right - 2, list.bottom - 2, C_WHITE);
    static const int COL[] = {16, 86, 166, 272, 392, 492};
    const std::wstring HEAD[] = {T("launcher.pads.col_slot", "Slot"), T("launcher.pads.col_windows", "Windows"), T("launcher.pads.col_input", "Input"),
                                 T("launcher.pads.col_type", "Reported type"), T("launcher.pads.col_launcher", "Launcher"), T("launcher.pads.col_game", "In game")};
    for (int k = 0; k < 6; k++) Text(dc, HEAD[k], RECT{COL[k], list.top + 3, k < 5 ? COL[k + 1] - 4 : 588, list.top + 17}, fUiBold, C_BLACK, DT_SINGLELINE | DT_END_ELLIPSIS);
    for (int i = 0; i < XUSER_MAX_COUNT; i++) {
        int y = list.top + 19 + i * 14;
        std::wstring kind = g_kind[i] == BATTERY_TYPE_WIRED ? T("launcher.pads.wired", "wired") : g_kind[i] == BATTERY_TYPE_ALKALINE || g_kind[i] == BATTERY_TYPE_NIMH ? T("launcher.pads.battery", "battery") : T("launcher.pads.unknown", "unknown");
        std::wstring who, game;
        for (int p = 0; p < PLAYERS; p++) {
            const std::wstring n = std::to_wstring(p + 1);
            if (Slot(p) == i) who += who.empty() ? TF("launcher.pads.player", "Player {0}", {n}) : L", " + n;
            if (g_liveValid && g_live[p] == i + 2) game += game.empty() ? TF("launcher.pads.player", "Player {0}", {n}) : L", " + n;
        }
        std::wstring cells[6] = {TF("launcher.pad_n", "Pad {0}", {std::to_wstring(i + 1)}), Here(i) ? T("launcher.pads.detected", "Detected") : L"-",
                                 !Here(i) ? L"" : !g_conn[i] || (g_sdlHeld && g_xslot[i] < 0) ? T("launcher.pads.by_game", "Read by the game") : g_resp[i] ? T("launcher.pads.responding", "Responding") : T("launcher.pads.press", "Press a button"),
                                 !PadName(i).empty() ? PadName(i) : g_conn[i] ? kind : Here(i) ? L"PlayStation" : L"", who, g_liveValid ? game : L""};
        for (int k = 0; k < 6; k++) Text(dc, cells[k], RECT{COL[k], y, k < 5 ? COL[k + 1] - 4 : 588, y + 14}, fUi, Here(i) || k == 0 ? C_BLACK : C_SHADOW, DT_SINGLELINE | DT_END_ELLIPSIS);
    }
    std::wstring msg = g_ctlMsg;
    if (msg.empty())
        msg = g_pads <= 0 ? T("launcher.pads.none", "No controller detected: see Tools, Controller diagnostic.") : g_liveValid ? T("launcher.pads.live", "Game running: changes apply within a second.") : T("launcher.pads.offline", "Game not running: the assignment is used at the next start.");
    Text(dc, msg, RECT{12, 476, 588, 500}, fUi, g_assignFor >= 0 ? C_NAVY : C_BLACK, DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    for (int i = 0; i < BTN_COUNT; i++) SmallButton(dc, CtlButton(i), CtlButtonText(i), g_ctlPressed == i && g_ctlHot == i, i == BTN_CLOSE);
}
static void Vibrate(int slot, bool on) {
    if (slot < 0 || slot >= 4) return;
    WORD speed = on ? 40000 : 0;
    if (g_sdl.on) {  // SDL's rumble, as the runner sends it: Switch Pro, 8BitDo and the others too
        if (g_info[slot].gp) g_sdl.Rumble(g_info[slot].gp, speed, speed, on ? 1000 : 0);
        return;
    }
    int x = g_sdlHeld ? g_xslot[slot] : slot;  // while the game has SDL, only the Xbox pads, through XInput
    if (x < 0 || !g_xinputSet) return;
    XINPUT_VIBRATION v{speed, speed};
    g_xinputSet((DWORD)x, &v);
}
// One player at a time, half a second each, so every player can tell which controller is theirs.
static void VibrationStep() {
    if (g_vibStep > 0) Vibrate(Slot(g_vibStep - 1), false);
    if (g_vibStep == PLAYERS) { g_vibStep = -1; KillTimer(g_ctl, 2); g_ctlMsg = T("launcher.vib.done", "Vibration test done."); return; }
    int s = Slot(g_vibStep);
    const std::wstring n = std::to_wstring(g_vibStep + 1);
    if (s >= 0 && g_conn[s]) { Vibrate(s, true); g_ctlMsg = TF("launcher.vib.on", "Vibrating Player {0} ({1})...", {n, NamedPad(s)}); }
    else g_ctlMsg = TF("launcher.vib.none", "Player {0} has no controller.", {n});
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
static void Assigned(const std::wstring &what) {
    SavePrefs();
    g_ctlMsg = what + (g_liveValid ? T("launcher.pads.saved_live", " Saved: the game switches within a second.") : T("launcher.pads.saved", " Saved."));
    Log(L"[OK] " + what);
    InvalidateRect(g_main, nullptr, FALSE);
}
static void ControllerAction(int i) {
    if (i < PLAYERS) {
        g_assignFor = i;
        g_assignStart = GetTickCount();
        for (int k = 0; k < XUSER_MAX_COUNT; k++) g_prevA[k] = g_conn[k] && (g_ps[k].Gamepad.wButtons & XINPUT_GAMEPAD_A);
        g_ctlMsg = TF("launcher.pads.press_south", "Press the bottom face button (A on Xbox, Cross on PlayStation, B on Nintendo) on the controller for Player {0} (Esc cancels).", {std::to_wstring(i + 1)});
    } else if (i == BTN_VIBRATE) {
        if (g_vibStep < 0) { g_vibStep = 0; VibrationStep(); SetTimer(g_ctl, 2, 500, nullptr); }
    } else if (i == BTN_REFRESH) {
        g_assignFor = -1;
        ScanPads(true);
        std::wstring released;
        for (int p = 0; p < PLAYERS; p++)
            if (g_pref[p] >= 2 && !Here(g_pref[p] - 2)) { g_pref[p] = -1; released += L" " + TF("launcher.pads.back_to_auto", "Player {0} back to auto.", {std::to_wstring(p + 1)}); }
        int n = 0;
        for (int k = 0; k < XUSER_MAX_COUNT; k++) n += Here(k);
        if (!released.empty()) Assigned(PadCount(n) + L"." + released);
        else g_ctlMsg = PadCount(n);
    } else if (i == BTN_CLOSE || i == HIT_X) {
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
                int p = g_assignFor, other = -1;
                g_assignFor = -1;
                for (int q = 0; q < PLAYERS; q++) if (q != p && g_pref[q] == k + 2) other = q;
                if (other < 0) {
                    g_pref[p] = k + 2;
                    Assigned(TF("launcher.pads.assigned", "Player {0} = {1}.", {std::to_wstring(p + 1), NamedPad(k)}));
                } else {
                    // Never two players on one controller: the player who had it takes the other's old one.
                    int old = Effective(p);
                    g_pref[p] = k + 2;
                    g_pref[other] = old == k + 2 ? -1 : old;
                    Assigned(TF("launcher.pads.swapped", "Swapped: Player {0} = {1}, Player {2} = {3}.",
                                {std::to_wstring(p + 1), NamedPad(k), std::to_wstring(other + 1), g_pref[other] >= 2 ? NamedPad(g_pref[other] - 2) : DeviceName(g_pref[other])}));
                }
            }
            g_prevA[k] = a;
        }
        if (g_assignFor >= 0 && GetTickCount() - g_assignStart > 10000) { g_assignFor = -1; g_ctlMsg = T("launcher.pads.timeout", "No A press: assignment cancelled."); }
    }
    InvalidateRect(g_ctl, nullptr, FALSE);
}
static int ControllersHit(LPARAM l) {
    POINT p{GET_X_LPARAM(l) / g_scale, GET_Y_LPARAM(l) / g_scale};
    for (int i = 0; i < BTN_COUNT; i++) { RECT r = CtlButton(i); if (PtInRect(&r, p)) return i; }
    if (PtInRect(&CTL_CLOSE, p)) return HIT_X;
    if (p.y < 23) return HIT_TITLE;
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
        return ControllersHit(MAKELPARAM(p.x, p.y)) == HIT_TITLE ? HTCAPTION : HTCLIENT;
    }
    case WM_LBUTTONDOWN: g_ctlPressed = g_ctlHot = ControllersHit(l); SetCapture(h); return 0;
    case WM_MOUSEMOVE: g_ctlHot = ControllersHit(l); return 0;
    case WM_LBUTTONUP: {
        ReleaseCapture();
        int hit = ControllersHit(l), was = g_ctlPressed;
        g_ctlPressed = -1;
        if (hit == was && hit >= 0 && hit <= HIT_X) ControllerAction(hit);
        return 0;
    }
    case WM_KEYDOWN:
        if (w == VK_ESCAPE) { if (g_assignFor >= 0) { g_assignFor = -1; g_ctlMsg = T("launcher.pads.cancelled", "Assignment cancelled."); } else CloseControllers(); }
        if (w == VK_RETURN) CloseControllers();
        return 0;
    case WM_CLOSE: CloseControllers(); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
static bool WriteSmall(const std::wstring &path, const char *text);
// What Windows, this launcher and the game each see, and what to do about a controller that is missing.
static void ShowPadReport() {
    PollPads();
    bool xinput = false, ps = false, other = false;
    std::wstring s = T("launcher.diag.windows", "Controllers seen by Windows:") + L"\n";
    const auto pads = HidPads(true);
    for (const auto &p : pads) {
        wchar_t id[16];
        swprintf_s(id, L"%04X:%04X", p.vid, p.pid);
        bool sony = IsPlayStation(p), steam = IsSteamVirtual(p.vid, p.pid);
        if (!steam) (p.xinput ? xinput : sony ? ps : other) = true;
        s += L"  " + (p.name.empty() ? L"?" : p.name) + L" (" + id + L"): " +
             (steam && UsingSdl() ? T("launcher.diag.steam", "Steam Input virtual controller: left out by the game, which reads the real controller directly")
              : p.xinput ? T("launcher.diag.xinput", "Xbox (XInput), works in co-op")
              : sony   ? T("launcher.diag.ps", "PlayStation, read by the game, works in co-op")
                       : T("launcher.diag.other", "other controller: read in co-op through SDL (Switch Pro, 8BitDo...)")) + L"\n";
    }
    if (pads.empty()) s += L"  " + T("launcher.device.none", "None") + L"\n";
    // The slots as the game will give them, with what reads each pad: no path, no serial number.
    static const wchar_t *TYPES[] = {L"unknown", L"standard", L"Xbox 360", L"Xbox One", L"PS3", L"PS4", L"PS5", L"Switch Pro", L"Joy-Con L", L"Joy-Con R", L"Joy-Con pair"};
    wchar_t head[160];
    if (UsingSdl()) {
        int v = g_sdl.Version();
        swprintf_s(head, L"\nTwinPort (SDL %d.%d.%d, mappings %s, PlayStation input %s):\n", v / 1000000, v / 1000 % 1000, v % 1000,
                   GetFileAttributesW((g_pkg + L"\\payload\\" + St(L"version") + L"\\gamecontrollerdb.txt").c_str()) != INVALID_FILE_ATTRIBUTES ? L"TwinPort" : L"SDL only",
                   St(L"dsInput").empty() ? L"auto" : St(L"dsInput").c_str());
    } else swprintf_s(head, L"\nTwinPort (XInput: %s):\n", g_sdl.broken ? L"SDL3.dll refused" : L"no SDL3.dll");
    s += head;
    for (int i = 0; i < XUSER_MAX_COUNT; i++) {
        s += L"  " + TF("launcher.pad_n", "Pad {0}", {std::to_wstring(i + 1)}) + L": ";
        if (g_conn[i] && UsingSdl()) {
            const PadInfo &p = g_info[i];
            wchar_t line[160];
            const char d = p.driver;
            swprintf_s(line, L" (%04X:%04X), %s, %s%s, SDL", p.vid, p.pid, p.type >= 0 && p.type < 11 ? TYPES[p.type] : L"type ?",
                       d == 'h' ? L"HIDAPI" : d == 'x' ? L"XInput" : d == 'r' ? L"Raw Input" : d == 'w' ? L"WGI" : d == 'v' ? L"virtual" : d == 0 ? L"DirectInput" : L"?",
                       p.xinput && d != 'x' ? L" + XInput" : L"");
            s += (p.name.empty() ? L"?" : p.name) + line;
        } else if (g_conn[i]) s += L"XInput";
        else if (Here(i)) s += (PadName(i).empty() ? L"PlayStation" : PadName(i)) + L", HID";
        else s += L"-";
        if (Here(i) && g_resp[i]) s += L", " + T("launcher.pads.responding", "Responding");
        s += L"\n";
    }
    if (g_beyond) s += L"  +" + std::to_wstring(g_beyond) + L" (5th and more: not used)\n";
    s += L"\nTwinPort:\n";
    for (int p = 0; p < PLAYERS; p++) s += L"  " + TF("launcher.pads.player", "Player {0}", {std::to_wstring(p + 1)}) + L": " + PlayerText(p) + L"\n";
    s += L"\n";
    if (pads.empty() && g_pads <= 0) s += L"- " + T("launcher.diag.tip_none", "Windows sees no controller: check the cable or Bluetooth, then run joy.cpl (Win+R). A controller missing there cannot work in the game.") + L"\n";
    if (other) s += L"- " + T("launcher.diag.tip_other", "A controller that is neither Xbox nor PlayStation is read in co-op through VODKA's SDL3.dll, as long as TwinPort starts the VODKA launcher. If it does not respond in game: its XInput mode if it has one, or Steam Input.") + L"\n";
    if (ps) s += L"- " + T("launcher.diag.tip_ps", "PlayStation controllers show no button here: Player 1 tests them in the game. DS4Windows or Steam Input can make one controller count twice here, but not in the game.") + L"\n";
    if (ps && xinput) s += L"- " + T("launcher.diag.tip_mixed", "Next to an Xbox controller, a PlayStation controller is taken into account after a first press on any button.") + L"\n";
    s += L"- " + T("launcher.log.join", "In game, players 2 to 4 press START on their controller to join") + L"\n";
    if (!g_liveValid) s += L"- " + T("launcher.diag.tip_live", "Open this diagnostic again while the game runs: it also shows the controller each player really uses.") + L"\n";
    // Saved for Discord or an issue: the same text as the window, under the package folder.
    if (WriteSmall(g_pkg + L"\\controller-diagnostic.txt", Utf8(ShareableText(s)).c_str()))
        Log(L"[OK] " + T("launcher.diag.saved", "Controller diagnostic saved: controller-diagnostic.txt in the TwinPort folder"));
    ShowText(T("launcher.diag.title", "Controller diagnostic"), s);
}
static void ShowControllers() {
    if (g_ctl || !LoadXInput()) return;
    if (g_scale > g_baseScale) ToggleSize();  // this window is taller than the main one
    RECT r; GetWindowRect(g_main, &r);
    int w = CW * g_scale, h = CH * g_scale;
    g_ctlMsg.clear();
    g_ctl = CreateWindowExW(0, L"VodkaCoopPads", T("launcher.pads.title", "Game Controllers").c_str(), WS_POPUP | WS_SYSMENU,
                            (r.left + r.right - w) / 2, (r.top + r.bottom - h) / 2, w, h, g_main, nullptr, g_inst, nullptr);
    DWM_WINDOW_CORNER_PREFERENCE corner = DWMWCP_DONOTROUND;
    DwmSetWindowAttribute(g_ctl, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof corner);
    PollPads();
    SetTimer(g_ctl, 1, 33, nullptr);
    EnableWindow(g_main, FALSE);
    ShowWindow(g_ctl, SW_SHOW);
}
// ---------------------------------------------------------------- co-op view and TwinPort Remote host
// The settings each view writes: two players each with their own camera, one game tick in two,
// each view keeps its graphics state and its DLSS history apart (measured as the steadiest picture).
static const char *VIEW_CFG[] = {nullptr, "2 top-bottom swap-state keep-history\n", "2 side-by-side swap-state keep-history\n",
                                 // Remote: this PC's second controller is left to a client on the same PC (one-PC test).
                                 "2 viewer swap-state keep-history remote-hide-pad 2\n"};
static std::wstring ViewName(int view) {
    switch (view) {
    case 1: return T("launcher.view.top_bottom", "View: split top and bottom");
    case 2: return T("launcher.view.side_by_side", "View: split side by side");
    case 3: return T("launcher.view.remote", "View: Remote (player 2 on another PC)");
    default: return T("launcher.view.shared", "View: shared camera");
    }
}
static std::wstring ModeName(int mode) {
    switch (mode) {
    case 1: return T("launcher.mode.shared", "Co-op - shared camera");
    case 2: return T("launcher.mode.split", "Co-op - split top/bottom (2 players)");
    case 3: return T("launcher.mode.split_side", "Co-op - split left/right (experimental)");
    case 4: return T("launcher.mode.remote", "Co-op - Remote (experimental)");
    default: return T("launcher.solo", "Solo");
    }
}
static std::wstring ViewFile() { return g_pkg + L"\\twinport-second-view.cfg"; }
static std::wstring ModeFile() { return g_pkg + L"\\launcher-mode.txt"; }
static std::wstring PlayFile() { return g_pkg + L"\\launcher-play.txt"; }  // "direct" or "vodka" (default)
// Written whole or not at all: a temporary file renamed over the old one.
static bool WriteSmall(const std::wstring &path, const char *text) {
    std::wstring tmp = path + L".tmp";
    HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    DWORD n = 0, size = (DWORD)strlen(text);
    bool ok = f != INVALID_HANDLE_VALUE && WriteFile(f, text, size, &n, nullptr) && n == size;
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    ok = ok && MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
    if (!ok) DeleteFileW(tmp.c_str());
    return ok;
}
// Left and right on a 32:9 screen (3:1 or wider): each view whole, its own 16:9 picture in its half
// (5120x1440 tested), instead of the centre band of one 16:9 picture.
static const char *ViewCfg(int view) {
    bool wide = GetSystemMetrics(SM_CXSCREEN) >= 3 * GetSystemMetrics(SM_CYSCREEN);
    return view == 2 && wide ? "2 side-by-side whole swap-state keep-history\n" : VIEW_CFG[view];
}
static bool SaveView(int view) {
    bool ok = VIEW_CFG[view] ? WriteSmall(ViewFile(), ViewCfg(view))
                             : DeleteFileW(ViewFile().c_str()) || GetLastError() == ERROR_FILE_NOT_FOUND;
    if (!ok) { Log(L"[!!] " + T("launcher.log.view_failed", "Could not save the view"), C_TERM_ERR); return false; }
    g_view = view;
    Log(L"[OK] " + ViewName(view));
    return true;
}
// The mode chosen last, read when TwinPort opens. Without launcher-mode.txt (TwinPort 0.8.0 Alpha 1 and older): co-op.
static void ReadMode() {
    std::string text = ReadSmall(ViewFile());
    g_view = text.empty() ? 0 : text.find("viewer") != std::string::npos ? 3 : text.find("side-by-side") != std::string::npos ? 2 : 1;
    g_coop = ReadSmall(ModeFile()).compare(0, 4, "solo") != 0;
}
static void SetMode(int mode) {
    if (!Enabled(ID_SOLO) || mode == Mode()) return;
    if (mode > 0 && !SaveView(mode - 1)) return;
    if (!WriteSmall(ModeFile(), mode ? "coop\n" : "solo\n")) { Log(L"[!!] " + T("launcher.log.mode_failed", "Could not save the mode"), C_TERM_ERR); return; }
    g_coop = mode > 0;
    if (!mode) Log(L"[OK] " + ModeName(0));
}
static std::wstring RemoteState() { return g_pkg + L"\\remote-host"; }
static std::wstring RemoteExe() { return g_pkg + L"\\payload\\" + St(L"version") + L"\\remote\\TwinPortClient.exe"; }
static bool HasRemote() { return GetFileAttributesW(RemoteExe().c_str()) != INVALID_FILE_ATTRIBUTES; }
// The host's ports, HTTPS 8776 and pairing 8777: one already listened to by another program is named, and the host not started.
static bool RemotePortsFree() {
    ULONG size = 0;
    GetExtendedTcpTable(nullptr, &size, FALSE, AF_INET, TCP_TABLE_OWNER_PID_LISTENER, 0);
    std::vector<char> buf(size + 4096);
    size = (ULONG)buf.size();
    if (GetExtendedTcpTable(buf.data(), &size, FALSE, AF_INET, TCP_TABLE_OWNER_PID_LISTENER, 0) != NO_ERROR) return true;  // unknown: the host says it
    auto *table = (MIB_TCPTABLE_OWNER_PID *)buf.data();
    for (DWORD i = 0; i < table->dwNumEntries; i++) {
        DWORD port = table->table[i].dwLocalPort, pid = table->table[i].dwOwningPid;
        port = ((port & 0xff) << 8) | ((port >> 8) & 0xff);  // network byte order
        if (port != 8776 && port != 8777) continue;
        std::wstring name = L"?";
        if (HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
            wchar_t path[MAX_PATH]; DWORD n = MAX_PATH;
            if (QueryFullProcessImageNameW(p, 0, path, &n)) { name = path; name = name.substr(name.find_last_of(L'\\') + 1); }
            CloseHandle(p);
        }
        Log(L"[!!] " + TF("launcher.log.remote_port_busy", "{1} already uses port {0}", {std::to_wstring(port), name}), C_TERM_ERR);
        Log(L"[..] " + TF("launcher.log.remote_port_close", "Close it ({0}), then Play", {std::to_wstring(pid)}), C_TERM_WARN);
        return false;
    }
    return true;
}
// The host runs only while the game does, in a job closed with this launcher: no process is left behind.
static void StartRemoteHost() {
    if (g_remoteHost) return;
    std::wstring exe = RemoteExe();
    if (!HasRemote()) { Log(L"[!!] " + TF("launcher.log.not_found", "Not found: {0}", {exe}), C_TERM_ERR); return; }
    if (!RemotePortsFree()) return;
    CreateDirectoryW(RemoteState().c_str(), nullptr);
    DeleteFileW((RemoteState() + L"\\seats.json").c_str());  // written by the host once it listens: the sign it is ready
    std::wstring cmd = L"\"" + exe + L"\" --host --state \"" + RemoteState() + L"\"";
    STARTUPINFOW si{sizeof si};
    PROCESS_INFORMATION pi{};
    if (!g_remoteJob) {
        g_remoteJob = CreateJobObjectW(nullptr, nullptr);
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit{};
        limit.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (g_remoteJob) SetInformationJobObject(g_remoteJob, JobObjectExtendedLimitInformation, &limit, sizeof limit);
    }
    if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_SUSPENDED | CREATE_NO_WINDOW, nullptr,
                        RemoteState().c_str(), &si, &pi)) {
        Log(L"[!!] " + T("launcher.log.remote_failed", "TwinPort Remote did not start"), C_TERM_ERR);
        return;
    }
    if (!g_remoteJob || !AssignProcessToJobObject(g_remoteJob, pi.hProcess))
        Log(L"[..] remote job " + std::to_wstring(GetLastError()) + L": stopped with the game only", C_TERM_WARN);
    if (ResumeThread(pi.hThread) == (DWORD)-1) {  // a host left suspended would hold nothing but never listen
        TerminateProcess(pi.hProcess, 1);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        Log(L"[!!] " + T("launcher.log.remote_failed", "TwinPort Remote did not start"), C_TERM_ERR);
        return;
    }
    CloseHandle(pi.hThread);
    g_remoteHost = pi.hProcess;
    g_remoteSince = GetTickCount64();
    Log(L"[..] " + T("launcher.log.remote_starting", "TwinPort Remote is starting"));
}
// Ready only once the host listens (it then writes seats.json); a host that ends is said, with where to look.
static void CheckRemoteHost() {
    if (!g_remoteHost) return;
    DWORD code = STILL_ACTIVE;
    if (WaitForSingleObject(g_remoteHost, 0) == WAIT_OBJECT_0) {
        GetExitCodeProcess(g_remoteHost, &code);
        CloseHandle(g_remoteHost);
        g_remoteHost = nullptr;
        std::wstring c = std::to_wstring(code);
        Log(L"[!!] " + (g_remoteSince ? TF("launcher.log.remote_failed_code", "TwinPort Remote did not start (code {0})", {c})
                                      : TF("launcher.log.remote_ended", "TwinPort Remote stopped (code {0})", {c})), C_TERM_ERR);
        if (!g_remoteSince) Log(L"[..] " + T("launcher.log.remote_restart", "Restart the game to use Remote again"), C_TERM_WARN);
        Log(L"[..] remote-host\\host.log", C_TERM_WARN);
        g_remoteSince = 0;
        return;
    }
    if (!g_remoteSince) return;
    if (GetFileAttributesW((RemoteState() + L"\\seats.json").c_str()) != INVALID_FILE_ATTRIBUTES) {
        g_remoteSince = 0;
        Log(L"[OK] " + T("launcher.log.remote_started", "TwinPort Remote ready: Options > Copy the Remote invitation"));
    } else if (GetTickCount64() - g_remoteSince > 30000) {
        g_remoteSince = GetTickCount64();  // said again every 30 s while it is still not listening
        Log(L"[!!] " + T("launcher.log.remote_slow", "TwinPort Remote is not listening yet"), C_TERM_WARN);
        Log(L"[..] remote-host\\host.log", C_TERM_WARN);
    }
}
static void StopRemoteHost() {
    if (!g_remoteHost) return;
    // Asked first (the host closes its network service), then ended if it does not answer.
    std::wstring stop = RemoteState() + L"\\stop-host";
    HANDLE f = CreateFileW(stop.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    if (WaitForSingleObject(g_remoteHost, 4000) != WAIT_OBJECT_0) TerminateProcess(g_remoteHost, 1);
    CloseHandle(g_remoteHost);
    g_remoteHost = nullptr;
    g_remoteSince = 0;
    Log(L"[OK] " + T("launcher.log.remote_stopped", "TwinPort Remote stopped"));
}
// Opens pairing for 3 minutes and puts the new invitation on the clipboard, to paste in TwinPort Client.
static void CopyInvitation() {
    if (!g_remoteHost || g_remoteSince) return;
    std::wstring file = RemoteState() + L"\\invitation.txt";
    std::string before = ReadSmall(file);
    std::wstring open = RemoteState() + L"\\open-pairing";
    HANDLE f = CreateFileW(open.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    std::string text;
    for (int i = 0; i < 40 && ((text = ReadSmall(file)).empty() || text == before); i++) Sleep(100);
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) text.pop_back();
    std::wstring w = Widen(text);
    bool ok = !w.empty() && text != before && OpenClipboard(g_main);
    if (ok) {
        EmptyClipboard();
        HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, (w.size() + 1) * sizeof(wchar_t));
        if (mem) { memcpy(GlobalLock(mem), w.c_str(), (w.size() + 1) * sizeof(wchar_t)); GlobalUnlock(mem); }
        ok = mem && SetClipboardData(CF_UNICODETEXT, mem);
        CloseClipboard();
    }
    Log(ok ? L"[OK] " + T("launcher.log.invite_copied", "Invitation copied: paste it in TwinPort Client within 3 minutes")
           : L"[!!] " + T("launcher.log.invite_failed", "No invitation from TwinPort Remote"), ok ? C_TERM : C_TERM_ERR);
}

// A visible window of the VODKA launcher bigger than its 6x6 single-instance helper: it shows only once its page loaded.
static HWND LauncherWindow(DWORD pid) {
    struct Find { DWORD pid; HWND window; } f{pid, nullptr};
    EnumWindows([](HWND w, LPARAM l) -> BOOL {
        auto *f = (Find *)l;
        DWORD p = 0; RECT r{};
        GetWindowThreadProcessId(w, &p);
        if (p == f->pid && IsWindowVisible(w) && GetWindowRect(w, &r) && r.right - r.left > 100) f->window = w;
        return !f->window;
    }, (LPARAM)&f);
    return f.window;
}
// VODKA refuses Play while it runs its NVIDIA check, just after its window opens: nothing starts and the player would have
// to click again. Its message, shown in English in every language, is the only sign outside VODKA. Once it is seen and no core
// runs any more, Play is sent one time to that same launcher, which itself runs one game at a time.
static void RetryRefusedPlay() {
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return;
    IUIAutomation2 *ui = nullptr;
    IUIAutomationCondition *busy = nullptr;
    VARIANT text; text.vt = VT_BSTR; text.bstrVal = SysAllocString(L"This VODKA installation is already in use");
    if (SUCCEEDED(CoCreateInstance(CLSID_CUIAutomation8, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&ui))))
        ui->CreatePropertyConditionEx(UIA_NamePropertyId, text, PropertyConditionFlags_MatchSubstring, &busy);
    bool refused = false;
    int core = 0, idle = 0;  // polls in a row with and without a core
    for (ULONGLONG end = GetTickCount64() + 60000; busy && GetTickCount64() < end; Sleep(300)) {
        DWORD launcher = 0; bool running = false;
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        PROCESSENTRY32W e{sizeof e};
        for (BOOL ok = Process32FirstW(snap, &e); ok; ok = Process32NextW(snap, &e)) {
            if (!_wcsicmp(e.szExeFile, L"vodka-coop.exe") || !_wcsicmp(e.szExeFile, L"vodka.exe")) running = true;
            if (!_wcsicmp(e.szExeFile, L"vodka-launcher.exe")) launcher = e.th32ProcessID;
        }
        CloseHandle(snap);
        core = running ? core + 1 : 0;
        idle = running ? 0 : idle + 1;
        if (!launcher || core > 30) break;  // VODKA closed, or a core up for 10 s: the game
        HWND window = LauncherWindow(launcher);
        if (!refused && window) {
            IUIAutomationElement *root = nullptr, *hit = nullptr;
            if (SUCCEEDED(ui->ElementFromHandle(window, &root)) && root) { root->FindFirst(TreeScope_Descendants, busy, &hit); root->Release(); }
            if (hit) { refused = true; idle = 0; hit->Release(); }
        }
        if (!refused || idle < 3) continue;
        wchar_t exe[MAX_PATH * 4]; DWORD size = ARRAYSIZE(exe);
        HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, launcher);
        if (process && QueryFullProcessImageNameW(process, 0, exe, &size)) {
            std::wstring line = L"\"" + std::wstring(exe) + L"\" --play";
            STARTUPINFOW si{sizeof si}; PROCESS_INFORMATION pi{};
            if (CreateProcessW(exe, line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
                CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
                PostMessageW(g_main, WM_APP_RETRIED, 0, 0);
            }
        }
        if (process) CloseHandle(process);
        break;
    }
    if (busy) busy->Release();
    if (ui) ui->Release();
    VariantClear(&text);
    CoUninitialize();
}
static void PollProcesses() {
    bool game = false, launcher = false;
    DWORD launcherPid = 0;
    std::wstring which;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W e{sizeof e};
    for (BOOL ok = Process32FirstW(snap, &e); ok; ok = Process32NextW(snap, &e)) {
        if (!_wcsicmp(e.szExeFile, L"vodka-coop.exe") || !_wcsicmp(e.szExeFile, L"vodka.exe")) { game = true; which = e.szExeFile; }
        if (!_wcsicmp(e.szExeFile, L"vodka-launcher.exe")) { launcher = true; launcherPid = e.th32ProcessID; }
    }
    CloseHandle(snap);
    // The VODKA launcher starts the core briefly to check it: only a process seen twice in a row is the game.
    // Not while our own Play script runs either: it starts the core once before VODKA's window.
    static bool seenBefore = false;
    if (g_busy && g_task == TASK_PLAY && !g_gameRunning) game = false;
    bool seen = game;
    game = game && (seenBefore || g_gameRunning);
    seenBefore = seen;
    if (game != g_gameRunning) {
        Log(game ? L"[OK] " + TF("launcher.log.game_started", "Game started ({0})", {which}) : L"[OK] " + T("launcher.log.game_closed", "Game closed"));
        if (!game) g_playRequested = g_directRun = false;
        if (!game && g_exitAfterGame) { PostMessageW(g_main, WM_COMMAND, CMD_EXIT, 0); return; }  // --play: Steam sees the end of the game
        if (!game && g_tv) ShowMain();  // back to the TV menu
        if (game && g_coop && g_view == 3) StartRemoteHost();
        if (!game) StopRemoteHost();
        if (!game) {  // the split direction may have been changed in the game's menu
            int before = g_view;
            ReadMode();
            if (g_view != before) Log(L"[OK] " + ViewName(g_view));
            InvalidateRect(g_main, nullptr, FALSE);
        }
    }
    CheckRemoteHost();
    // After Play, a VODKA launcher whose window never appears (seen once after a WebView2 update) is said, not hidden.
    static int hiddenPolls = 0;
    if (g_playRequested && !g_directRun && launcher && !game && !LauncherWindow(launcherPid)) {
        if (++hiddenPolls == 14)  // about 20 s
            Log(L"[!!] " + T("launcher.log.launcher_hidden", "The VODKA launcher window did not appear: end vodka-launcher.exe in the Task Manager, then click Play again"), C_TERM_ERR);
    } else hiddenPolls = 0;
    // Direct Play with neither the game nor the VODKA launcher left: VODKA refused (it then shows why), or its window was closed.
    static int idlePolls = 0;
    if (g_playRequested && g_directRun && !g_busy && !launcher && !game && !g_gameRunning) {
        if (++idlePolls == 3) {  // about 4 s
            g_playRequested = g_directRun = g_exitAfterGame = false;
            Log(L"[!!] " + T("launcher.log.direct_none", "The game did not start: see the VODKA message, or choose Play opens the VODKA launcher in Options"), C_TERM_ERR);
            ShowMain();
        }
    } else idlePolls = 0;
    if (game != g_gameRunning || launcher != g_launcherRunning) InvalidateRect(g_main, nullptr, FALSE);
    g_gameRunning = game;
    g_launcherRunning = launcher;
}

// ---------------------------------------------------------------- commands
static void OpenPath(const std::wstring &path) {
    if (path.empty() || GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) { Log(L"[!!] " + TF("launcher.log.not_found", "Not found: {0}", {path}), C_TERM_WARN); return; }
    ShellExecuteW(g_main, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}
static void PickVodkaFolder() {
    IFileOpenDialog *dlg;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return;
    DWORD opts; dlg->GetOptions(&opts);
    dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
    dlg->SetTitle(T("launcher.pick_folder", "Folder with vodka.exe and vodka-launcher.exe").c_str());
    IShellItem *item;
    if (SUCCEEDED(dlg->Show(g_main)) && SUCCEEDED(dlg->GetResult(&item))) {
        PWSTR path;
        if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
            g_vodkaOverride = path;
            CoTaskMemFree(path);
            Log(L"[OK] " + T("launcher.log.folder", "VODKA folder selected"));
            g_error = false; Refresh();
        }
        item->Release();
    }
    dlg->Release();
}
static void SavePlayChoice(bool direct) {
    if (!WriteSmall(PlayFile(), direct ? "direct\n" : "vodka\n")) { Log(L"[!!] " + T("launcher.log.play_choice_failed", "Could not save the Play choice"), C_TERM_ERR); return; }
    g_direct = direct;
    Log(L"[OK] " + (direct ? T("launcher.menu.play_direct", "Play starts the game directly") : T("launcher.menu.play_vodka", "Play opens the VODKA launcher")));
}
static void Command(int cmd) {
    switch (cmd) {
    case CMD_PLAY:
    case CMD_PLAY_NOW:  // TwinPort.exe --play, here or forwarded by a second TwinPort: always direct
        if (cmd == CMD_PLAY_NOW && g_busy && g_task == TASK_STATUS) { g_argPlay = true; g_autoPlayed = false; return; }  // played when the check ends
        if (!Enabled(ID_PLAY)) return;
        g_directRun = cmd == CMD_PLAY_NOW || g_direct;
        Log(L"> " + ModeName(Mode()));
        if (g_coop && g_mods) Log(L"> " + T("launcher.log.coop_mods", "Co-op with external mods"));
        // The view file is written again right before the game starts, where the plugin reads it.
        if (g_coop && !SaveView(g_view)) return;
        if (Mode() == 4 && !RemotePortsFree()) return;
        if (g_coop && g_pads >= 0 && g_pads < 2)
            Log(L"[!!] " + TF("launcher.log.one_pad", "{0} controller: players 2 to 4 can join later (Parsec too)", {std::to_wstring(g_pads)}), C_TERM_WARN);
        g_task = TASK_PLAY;
        g_holdPadsUntil = GetTickCount64() + 60000;  // SDL lets the pads go before the game can open them
        HoldPads(true);
        AllowSetForegroundWindow(ASFW_ANY);  // the game window comes first, not this one
        RunScript(TASK_PLAY, L"switch-mode.ps1",
                  (g_coop ? std::wstring(L"-Mode Coop -ExternalMods ") + (g_mods ? L"On" : L"Off") : std::wstring(L"-Mode Solo")) + VodkaArg() +
                      (g_directRun ? L" -Direct" : L""));
        break;
    case CMD_PLAY_DIRECT: SavePlayChoice(true); break;
    case CMD_PLAY_VODKA: SavePlayChoice(false); break;
    case CMD_OPEN_MODS: OpenPath(St(L"modsDir")); break;
    case CMD_SETUP: PickVodkaFolder(); break;
    case CMD_EXIT: DestroyWindow(g_main); break;
    case CMD_OPEN_VODKA: OpenPath(St(L"vodkaDir")); break;
    case CMD_OPEN_COOP: OpenPath(g_pkg); break;
    case CMD_OPEN_LOGS: OpenPath(St(L"logsDir")); break;
    case CMD_OPEN_LOG: OpenPath(g_pkg + L"\\payload\\" + St(L"version") + L"\\shvi\\shvi.log"); break;
    case CMD_MESSAGES: ShowText(T("launcher.text.messages", "Messages and errors"), Messages()); break;
    case CMD_PAD_REPORT: ShowPadReport(); break;
    case CMD_SOLO: SetMode(0); break;
    case CMD_COOP: SetMode(g_view >= 1 && g_view <= 3 ? g_view + 1 : 1); break;  // co-op with the view chosen last
    case CMD_TOGGLE_MODS: if (g_coop) g_mods = !g_mods; break;
    case CMD_INVITE: CopyInvitation(); break;
    case CMD_REFRESH: if (!g_busy) { g_error = false; Refresh(); } break;
    case CMD_VERIFY:
        if (g_busy) return;
        Log(L"> " + T("launcher.menu.verify", "Verify co-op files"));
        g_task = TASK_VERIFY;
        RunScript(TASK_VERIFY, L"play.ps1", L"-Mode Check" + VodkaArg());
        break;
    case CMD_UNINSTALL:
        if (g_busy) return;
        if (MessageBoxW(g_main, T("launcher.uninstall.confirm", "Restore the original VODKA core (Solo) so this co-op folder can be removed?\n\nYour saves, settings and mods are not touched.").c_str(),
                        L"TwinPort", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
        Log(L"> " + T("launcher.log.restore", "Restore Solo"));
        g_task = TASK_UNINSTALL;
        RunScript(TASK_UNINSTALL, L"uninstall.ps1", L"-Portable" + VodkaArg());
        break;
    case CMD_UPDATE:
        if (g_busy || g_update.empty()) return;
        if (!g_tv && MessageBoxW(g_main, TF("launcher.update.confirm", "Install TwinPort {0} from its GitHub release?\n\nTwinPort restarts. Your settings are kept, and Tools can bring back this version.", {g_update}).c_str(),
                                 L"TwinPort", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
        Log(L"> " + TF("launcher.update.install", "Install TwinPort {0}", {g_update}));
        g_task = TASK_UPDATE;
        RunScript(TASK_UPDATE, L"update.ps1", L"-Install -Current " + Quote(VERSION_TEXT));
        break;
    case CMD_ROLLBACK:
        if (g_busy || g_previous.empty()) return;
        if (MessageBoxW(g_main, TF("launcher.rollback.confirm", "Go back to TwinPort {0}?\n\nTwinPort restarts. Your settings are kept.", {g_previous}).c_str(),
                        L"TwinPort", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
        Log(L"> " + TF("launcher.rollback.menu", "Go back to TwinPort {0}...", {g_previous}));
        g_task = TASK_ROLLBACK;
        RunScript(TASK_ROLLBACK, L"update.ps1", L"-Rollback -Current " + Quote(VERSION_TEXT));
        break;
    case CMD_README: OpenPath(g_pkg + L"\\README.txt"); break;
    case CMD_ABOUT: ShowAbout(); break;
    case CMD_CONTROLLERS: ShowControllers(); break;
    default:
        if (cmd >= CMD_VIEW_FIRST && cmd <= CMD_VIEW_LAST && (cmd < CMD_VIEW_LAST || HasRemote())) SetMode(cmd - CMD_VIEW_FIRST + 1);
        if (cmd >= CMD_LANG_AUTO && cmd <= CMD_LANG_LAST)
            SaveLanguage(cmd == CMD_LANG_AUTO ? "auto" : twinport_i18n::kLanguages[cmd - CMD_LANG_FIRST].code);
        break;
    }
    InvalidateRect(g_main, nullptr, FALSE);
}
static void Activate(int id) {
    switch (id) {
    case ID_MIN: ShowWindow(g_main, SW_MINIMIZE); break;
    case ID_MAX: ToggleSize(); break;
    case ID_CONSOLE: Command(CMD_MESSAGES); break;
    case ID_CLOSE: case ID_EXIT: Command(CMD_EXIT); break;
    case ID_SOLO: case ID_COOP: case ID_SPLIT: case ID_SPLIT_SIDE: SetMode(id - ID_SOLO); break;
    case ID_MODS_CHECK: if (Enabled(id)) g_mods = !g_mods; break;
    case ID_RUNTIME: case ID_PROFILE: OpenCombo(id); break;
    case ID_PLAY: Command(CMD_PLAY); break;
    case ID_PADS: ShowControllers(); break;
    case ID_MODS: if (Enabled(id)) Command(CMD_OPEN_MODS); break;
    case ID_SETUP: if (Enabled(id)) Command(CMD_SETUP); break;
    }
    InvalidateRect(g_main, nullptr, FALSE);
}
static bool Focusable(int id) { return Enabled(id); }
static void MoveFocus(int dir) {
    int n = sizeof FOCUS_ORDER / sizeof *FOCUS_ORDER, at = 0;
    for (int i = 0; i < n; i++) if (FOCUS_ORDER[i] == g_focus) at = i;
    for (int k = 0; k < n; k++) {
        at = (at + dir + n) % n;
        if (Focusable(FOCUS_ORDER[at])) { g_focus = FOCUS_ORDER[at]; break; }
    }
    InvalidateRect(g_main, nullptr, FALSE);
}

// ---------------------------------------------------------------- TV mode input: keyboard, mouse and controllers
enum { TK_UP, TK_DOWN, TK_LEFT, TK_RIGHT, TK_OK, TK_BACK, TK_START };
static void TvChange(int r, int dir) {
    if (!TvEnabled(r)) return;
    if (r == TV_MODE) { int n = HasRemote() ? 5 : 4; SetMode((Mode() + dir + n) % n); }
    if (r == TV_MODS) g_mods = !g_mods;
    if (r == TV_LAUNCH) SavePlayChoice(!g_direct);
}
static void TvKey(int key) {
    if (!g_tvMessage.empty()) {  // the message box takes A and B only
        if (key == TK_OK || key == TK_BACK) g_tvMessage.clear();
    } else if (key == TK_UP || key == TK_DOWN) {
        for (int k = 0; k < TV_ROWS; k++) {  // the next row that can be used, round the list
            g_tvRow = (g_tvRow + (key == TK_DOWN ? 1 : TV_ROWS - 1)) % TV_ROWS;
            if (TvEnabled(g_tvRow)) break;
        }
    } else if (key == TK_LEFT || key == TK_RIGHT) {
        if (!TvButton(g_tvRow)) TvChange(g_tvRow, key == TK_RIGHT ? 1 : -1);
    } else if (key == TK_OK) {
        if (g_tvRow == TV_PLAY) Command(CMD_PLAY);
        else if (g_tvRow == TV_UPDATE) Command(CMD_UPDATE);  // the row's own words are the confirmation
        else if (g_tvRow == TV_QUIT) Command(CMD_EXIT);
        else TvChange(g_tvRow, 1);
    } else if (key == TK_BACK) g_tvRow = TV_QUIT;  // B never quits by itself: it goes to Exit, A confirms
    else if (key == TK_START) Command(CMD_PLAY);
    if (g_main) InvalidateRect(g_main, nullptr, FALSE);
}
static POINT TvPoint(HWND h, LPARAM l) {
    int s, x, y;
    TvLayout(h, s, x, y);
    return POINT{(GET_X_LPARAM(l) - x) / s, (GET_Y_LPARAM(l) - y) / s};
}
static int TvRowAt(POINT p) {
    for (int r = 0; r < TV_ROWS; r++) {
        if (r == TV_UPDATE && g_update.empty()) continue;
        RECT rc = TvRowRect(r);
        if (PtInRect(&rc, p)) return r;
    }
    return -1;
}
static void TvClick(POINT p) {
    if (!g_tvMessage.empty()) { TvKey(TK_OK); return; }
    int r = TvRowAt(p);
    if (r < 0 || !TvEnabled(r)) return;
    g_tvRow = r;
    if (TvButton(r)) TvKey(TK_OK);
    else TvKey(p.x < (TvRowRect(r).left + TV_VALUE + TvRowRect(r).right) / 2 ? TK_LEFT : TK_RIGHT);  // left half of the value: back
}
// Every 33 ms: all the controllers together drive the menu, through SDL (the pads PollPads opened in TV mode) or
// XInput. Only while TwinPort is in front and the game is closed; a button already held when that starts (the A
// that launched TwinPort from Big Picture) counts only once released.
static void TvPadTick() {
    static WORD prev = 0;
    static bool active = false;
    static int heldDir = -1;
    static ULONGLONG nextRepeat = 0;
    const bool now = GetForegroundWindow() == g_main && !g_gameRunning;
    WORD buttons = 0;
    int lx = 0, ly = 0;
    auto add = [&](const XINPUT_GAMEPAD &g) {
        buttons |= g.wButtons;
        if (std::abs((int)g.sThumbLX) > std::abs(lx)) lx = g.sThumbLX;
        if (std::abs((int)g.sThumbLY) > std::abs(ly)) ly = g.sThumbLY;
    };
    if (now && g_sdl.on) {
        g_sdl.UpdateGamepads();
        for (auto &p : g_info) if (p.gp) add(SdlState(p.gp));
    } else if (now && g_xinput)
        for (DWORD u = 0; u < XUSER_MAX_COUNT; u++) { XINPUT_STATE st{}; if (g_xinput(u, &st) == ERROR_SUCCESS) add(st.Gamepad); }
    const int dead = 16000;
    if (lx < -dead) buttons |= XINPUT_GAMEPAD_DPAD_LEFT;
    if (lx > dead) buttons |= XINPUT_GAMEPAD_DPAD_RIGHT;
    if (ly > dead) buttons |= XINPUT_GAMEPAD_DPAD_UP;
    if (ly < -dead) buttons |= XINPUT_GAMEPAD_DPAD_DOWN;
    if (!now || !active) { active = now; prev = buttons; heldDir = -1; return; }
    const WORD pressed = buttons & ~prev;
    prev = buttons;
    if (pressed & XINPUT_GAMEPAD_A) TvKey(TK_OK);
    if (pressed & XINPUT_GAMEPAD_B) TvKey(TK_BACK);
    if (pressed & XINPUT_GAMEPAD_START) TvKey(TK_START);
    static const struct { WORD bit; int key; } DIRS[] = {{XINPUT_GAMEPAD_DPAD_UP, TK_UP}, {XINPUT_GAMEPAD_DPAD_DOWN, TK_DOWN},
                                                         {XINPUT_GAMEPAD_DPAD_LEFT, TK_LEFT}, {XINPUT_GAMEPAD_DPAD_RIGHT, TK_RIGHT}};
    int dir = -1;
    for (const auto &d : DIRS) if (buttons & d.bit) { dir = d.key; break; }
    const ULONGLONG t = GetTickCount64();
    if (dir != heldDir) { heldDir = dir; if (dir >= 0) { TvKey(dir); nextRepeat = t + 400; } }  // first step at once
    else if (dir >= 0 && t >= nextRepeat) { TvKey(dir); nextRepeat = t + 120; }  // then a step every 120 ms while held
}

// ---------------------------------------------------------------- main window procedure
static LRESULT CALLBACK MainProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CREATE:
        g_main = h;
        g_focus = ID_PLAY;
        SetTimer(h, 1, 90, nullptr);   // banner rain
        SetTimer(h, 2, 530, nullptr);  // console cursor
        SetTimer(h, 3, 500, nullptr);  // controllers
        SetTimer(h, 4, 1500, nullptr); // game and launcher processes
        ReadMode();
        {  // with no choice saved yet, the TV screen plays directly: VODKA's launcher needs a mouse
            std::string play = ReadSmall(PlayFile());
            g_direct = play.empty() ? g_tv : play.compare(0, 6, "direct") == 0;
        }
        if (g_tv) { g_rainRows = 41; SetTimer(h, 5, 33, nullptr); }  // TV: rain down to the horizon, controller menu
        PollPads();
        PollProcesses();
        {  // why the last update, made while TwinPort was closed, did not happen
            std::wstring applyLog = g_pkg + L"\\updates\\apply.log";
            std::string why = ReadSmall(applyLog);
            for (char &c : why) if (c == '\r' || c == '\n') c = ' ';
            if (!why.empty()) { Log(L"[!!] " + Widen(why), C_TERM_ERR); DeleteFileW(applyLog.c_str()); }
        }
        if (GetFileAttributesW((g_pkg + L"\\updates\\transaction.json").c_str()) != INVALID_FILE_ATTRIBUTES) {
            // an update was cut (crash, power cut): put the previous version back before anything else
            Log(L"> " + T("launcher.update.recover", "Finish or undo the interrupted update"));
            g_task = TASK_RECOVER;
            // run by the copy of update.ps1 that started the change: app\ may hold a mix of two versions
            bool engine = GetFileAttributesW((g_pkg + L"\\updates\\engine\\update.ps1").c_str()) != INVALID_FILE_ATTRIBUTES;
            RunScript(TASK_RECOVER, engine ? L"updates\\engine\\update.ps1" : L"update.ps1", L"-Recover");  // OnScriptDone refreshes after it
        } else { Refresh(); CheckUpdate(); }
        return 0;
    case WM_TIMER:
        if (IsIconic(h) && w != 4) return 0;  // the game is still watched while minimized (--play ends with it)
        if (w == 1 && g_tv) { StepRain(); InvalidateRect(h, nullptr, FALSE); }
        else if (w == 1) { StepRain(); RECT r{BANNER.left * g_scale, BANNER.top * g_scale, BANNER.right * g_scale, BANNER.bottom * g_scale}; InvalidateRect(h, &r, FALSE); }
        if (w == 2 && !g_tv) { g_cursorOn = !g_cursorOn; RECT c = CtlRect(ID_CONSOLE); RECT r{c.left * g_scale, c.top * g_scale, c.right * g_scale, c.bottom * g_scale}; InvalidateRect(h, &r, FALSE); }
        if (w == 3) PollPads();
        if (w == 4) PollProcesses();
        if (w == 5) TvPadTick();
        return 0;
    case WM_PAINT: if (g_tv) PresentTv(h); else Present(h, W, H, PaintMain); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_NCHITTEST: {
        POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        ScreenToClient(h, &p);
        if (g_tv) return HTCLIENT;
        p.x /= g_scale; p.y /= g_scale;
        if (p.y >= 3 && p.y < 29 && p.x < 580) return HTCAPTION;
        return HTCLIENT;
    }
    case WM_MOUSEMOVE: {
        if (g_tv) {
            int r = TvRowAt(TvPoint(h, l));
            if (r >= 0 && r != g_tvRow && TvEnabled(r) && g_tvMessage.empty()) { g_tvRow = r; InvalidateRect(h, nullptr, FALSE); }
            return 0;
        }
        POINT p{GET_X_LPARAM(l) / g_scale, GET_Y_LPARAM(l) / g_scale};
        int hot = HitTest(p);
        if (hot != g_hot) { g_hot = hot; InvalidateRect(h, nullptr, FALSE); }
        TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, h, 0};
        TrackMouseEvent(&t);
        return 0;
    }
    case WM_MOUSELEAVE: g_hot = 0; InvalidateRect(h, nullptr, FALSE); return 0;
    case WM_LBUTTONDOWN: {
        if (g_tv) return 0;
        POINT p{GET_X_LPARAM(l) / g_scale, GET_Y_LPARAM(l) / g_scale};
        int id = HitTest(p);
        if (id >= ID_MENU0 && id <= ID_MENU3) { OpenMenu(id - ID_MENU0); return 0; }
        if (id == ID_RUNTIME || id == ID_PROFILE) { g_focus = id; OpenCombo(id); return 0; }
        if (id == ID_NONE || !Enabled(id)) return 0;
        g_pressed = g_hot = id;
        for (int f : FOCUS_ORDER) if (f == id) g_focus = id;
        SetCapture(h);
        InvalidateRect(h, nullptr, FALSE);
        return 0;
    }
    case WM_LBUTTONUP: {
        if (g_tv) { TvClick(TvPoint(h, l)); return 0; }
        if (GetCapture() == h) ReleaseCapture();
        POINT p{GET_X_LPARAM(l) / g_scale, GET_Y_LPARAM(l) / g_scale};
        int id = HitTest(p), was = g_pressed;
        g_pressed = 0;
        if (id == was && was) Activate(id);
        if (!was && !g_update.empty() && PtInRect(&STATUS_BAR, p)) Command(CMD_UPDATE);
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
        if (g_tv) break;
        if (int i = MenuForKey((wchar_t)w); i >= 0) {
            OpenMenu(i);
            MovePopupSel(1);
            return 0;
        }
        break;
    case WM_KEYDOWN:
        if (g_tv) {
            switch (w) {
            case VK_UP: TvKey(TK_UP); break;
            case VK_DOWN: TvKey(TK_DOWN); break;
            case VK_LEFT: TvKey(TK_LEFT); break;
            case VK_RIGHT: TvKey(TK_RIGHT); break;
            case VK_RETURN: case VK_SPACE: TvKey(TK_OK); break;
            case VK_ESCAPE: case VK_BACK: TvKey(TK_BACK); break;
            }
            return 0;
        }
        if (g_popup) {
            if (w == VK_ESCAPE) ClosePopup();
            else if (w == VK_DOWN) MovePopupSel(1);
            else if (w == VK_UP) MovePopupSel(-1);
            else if (w == VK_RETURN || w == VK_SPACE) Execute(g_sel);
            else if (g_menuOpen >= 0 && (w == VK_LEFT || w == VK_RIGHT)) { OpenMenu((g_menuOpen + (w == VK_RIGHT ? 1 : 3)) % 4); MovePopupSel(1); }
            return 0;
        }
        if (w == VK_TAB) MoveFocus(GetKeyState(VK_SHIFT) < 0 ? -1 : 1);
        else if (w == VK_ESCAPE) Command(CMD_EXIT);
        else if ((w == VK_DOWN || w == VK_UP) && g_focus >= ID_SOLO && g_focus <= ID_SPLIT_SIDE && Enabled(ID_SOLO)) {
            g_focus = ID_SOLO + (g_focus - ID_SOLO + (w == VK_DOWN ? 1 : 3)) % 4;
            SetMode(g_focus - ID_SOLO);
        } else if (w == VK_DOWN && (g_focus == ID_RUNTIME || g_focus == ID_PROFILE)) OpenCombo(g_focus);
        else if (w == VK_SPACE) Activate(g_focus);
        else if (w == VK_RETURN) Activate(g_focus == ID_MODS || g_focus == ID_SETUP || g_focus == ID_EXIT ? g_focus : ID_PLAY);
        InvalidateRect(h, nullptr, FALSE);
        return 0;
    case WM_COMMAND: Command(LOWORD(w)); return 0;
    case WM_APP_LINE: { auto *s = (std::wstring *)l; OnScriptLine(*s); delete s; return 0; }
    case WM_APP_DONE: OnScriptDone((int)w, (DWORD)l); return 0;
    case WM_APP_UPDATE: { auto *s = (std::string *)l; OnUpdateChecked(*s); delete s; return 0; }
    case WM_APP_POPUP_CLOSED: ClosePopup(); return 0;
    case WM_APP_RETRIED: Log(L"[OK] " + T("launcher.log.play_retried", "VODKA was still checking the PC: TwinPort sent Play again")); return 0;
    case WM_APP_PLAYING: return (g_busy && g_task == TASK_PLAY) || g_playRequested || g_gameRunning;  // asked by a second TwinPort --play
    case WM_ACTIVATE: if (LOWORD(w) == WA_INACTIVE) ClosePopup(); return 0;
    case WM_DESTROY: ClosePopup(); StopRemoteHost(); SdlStop(); PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

// A TwinPort already open from this same folder: a second start (a Steam shortcut) goes to it instead.
static HWND OtherInstance() {
    struct Find { std::wstring exe; HWND found; } f{g_pkg, nullptr};
    wchar_t self[MAX_PATH];
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    f.exe = self;
    EnumWindows([](HWND w, LPARAM l) -> BOOL {
        auto *f = (Find *)l;
        wchar_t cls[64]; DWORD pid = 0;
        if (!GetClassNameW(w, cls, 64) || wcscmp(cls, L"VodkaCoopLauncher")) return TRUE;
        GetWindowThreadProcessId(w, &pid);
        if (pid == GetCurrentProcessId()) return TRUE;
        if (HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
            wchar_t path[MAX_PATH]; DWORD n = MAX_PATH;
            if (QueryFullProcessImageNameW(p, 0, path, &n) && !_wcsicmp(path, f->exe.c_str())) f->found = w;
            CloseHandle(p);
        }
        return !f->found;
    }, (LPARAM)&f);
    return f.found;
}
// --play sent to an open TwinPort: this process (the one Steam started) lives until that game ends, so Steam follows it.
static bool OtherPlaying(HWND other) {
    DWORD_PTR r = 0;
    if (!SendMessageTimeoutW(other, WM_APP_PLAYING, 0, 0, SMTO_ABORTIFHUNG, 3000, &r)) return IsWindow(other) != FALSE;  // busy, not gone
    return r != 0;
}
static void WaitForForwardedPlay(HWND other) {
    SendMessageTimeoutW(other, WM_COMMAND, CMD_PLAY_NOW, 0, SMTO_ABORTIFHUNG, 5000, nullptr);
    bool playing = false;  // a folder check still running there starts the game when it ends: give it 15 s
    for (int i = 0; i < 30 && !(playing = OtherPlaying(other)) && IsWindow(other); i++) Sleep(500);
    while (playing && IsWindow(other)) { Sleep(1000); playing = OtherPlaying(other); }
}
static void ReadArguments() {
    int n = 0;
    if (wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &n)) {
        for (int i = 1; i < n; i++) {
            if (!_wcsicmp(argv[i], L"--play")) g_argPlay = true;
            if (!_wcsicmp(argv[i], L"--tv")) g_tv = true;
        }
        LocalFree(argv);
    }
    g_exitAfterGame = g_argPlay && !g_tv;  // --tv --play comes back to the TV menu after the game
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int show) {
    g_inst = inst;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_SYSTEM_AWARE);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    g_pkg = exe;
    g_pkg.resize(g_pkg.find_last_of(L'\\'));
    ReadArguments();
    if (g_argPlay || g_tv)
        if (HWND other = OtherInstance()) {
            DWORD pid = 0;
            GetWindowThreadProcessId(other, &pid);
            AllowSetForegroundWindow(pid);
            if (g_argPlay) WaitForForwardedPlay(other);
            else { if (IsIconic(other)) ShowWindow(other, SW_RESTORE); SetForegroundWindow(other); }
            return 0;
        }
    HDC screen = GetDC(nullptr);
    int dpi = GetDeviceCaps(screen, LOGPIXELSY);
    ReleaseDC(nullptr, screen);
    g_scale = g_baseScale = std::max(1, (dpi + 24) / 96);

    LoadLanguage();
    InitRain();

    HICON icon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    WNDCLASSEXW wc{sizeof wc};
    wc.lpfnWndProc = MainProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hIcon = icon;
    wc.hIconSm = icon;
    wc.lpszClassName = L"VodkaCoopLauncher";
    RegisterClassExW(&wc);
    wc.lpfnWndProc = PopupProc; wc.lpszClassName = L"VodkaCoopPopup"; wc.style = CS_DROPSHADOW * 0;
    RegisterClassExW(&wc);
    wc.lpfnWndProc = AboutProc; wc.lpszClassName = L"VodkaCoopAbout";
    RegisterClassExW(&wc);
    wc.lpfnWndProc = ControllersProc; wc.lpszClassName = L"VodkaCoopPads";
    RegisterClassExW(&wc);
    wc.lpfnWndProc = TextProc; wc.lpszClassName = L"TwinPortText"; wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    RegisterClassExW(&wc);

    RECT work; SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int w = W * g_scale, h = H * g_scale, x = (work.left + work.right - w) / 2, y = (work.top + work.bottom - h) / 2;
    if (g_tv) {  // the whole primary screen, taskbar included, as a game menu
        MONITORINFO mi{sizeof mi};
        GetMonitorInfoW(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY), &mi);
        x = mi.rcMonitor.left; y = mi.rcMonitor.top; w = mi.rcMonitor.right - x; h = mi.rcMonitor.bottom - y;
    }
    HWND hwnd = CreateWindowExW(0, L"VodkaCoopLauncher", L"TWINPORT Local Co-op Launcher", WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX,
                                x, y, w, h, nullptr, nullptr, inst, nullptr);
    DWM_WINDOW_CORNER_PREFERENCE corner = DWMWCP_DONOTROUND;
    DwmSetWindowAttribute(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof corner);
    ShowWindow(hwnd, g_exitAfterGame ? SW_SHOWMINNOACTIVE : show);  // --play: in the taskbar, shown only on an error
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (g_textWnd && (msg.hwnd == g_textWnd || IsChild(g_textWnd, msg.hwnd))) {
            if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) { DestroyWindow(g_textWnd); continue; }
            if (IsDialogMessageW(g_textWnd, &msg)) continue;
        }
        if (g_about && msg.hwnd == g_about) { TranslateMessage(&msg); DispatchMessageW(&msg); continue; }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (g_restart) {  // same arguments
        const wchar_t *args = GetCommandLineW();
        for (bool quoted = false; *args && (quoted || *args != L' '); args++) if (*args == L'"') quoted = !quoted;
        std::wstring cmdline = L"\"" + std::wstring(exe) + L"\"" + args;
        STARTUPINFOW si{sizeof si};
        PROCESS_INFORMATION pi{};
        if (CreateProcessW(exe, cmdline.data(), nullptr, nullptr, FALSE, 0, nullptr, g_pkg.c_str(), &si, &pi)) { CloseHandle(pi.hProcess); CloseHandle(pi.hThread); }
    }
    if (g_relaunch) {  // the prepared change is made once this TwinPort.exe has closed, then TwinPort starts again
        std::wstring cmdline = ScriptCommand(L"updates\\engine\\update.ps1", L"-Apply -WaitPid " + std::to_wstring(GetCurrentProcessId()) + (g_tv ? L" -Then '--tv'" : L""));
        STARTUPINFOW si{sizeof si};
        PROCESS_INFORMATION pi{};
        if (CreateProcessW(nullptr, cmdline.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, g_pkg.c_str(), &si, &pi)) { CloseHandle(pi.hProcess); CloseHandle(pi.hThread); }
    }
    return 0;
}
