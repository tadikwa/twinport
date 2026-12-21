// Off-game check of the TV screen (TwinPort.exe --tv): draws it into BMP files without opening a window, and
// checks its controller logic. Build and run: tools/tv-snapshot.ps1. The launcher source is included as is.
#define wWinMain TwinPortMain
#include "../launcher/main.cpp"

static int g_failed = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); g_failed++; } } while (0)

static void Shot(const std::wstring &path) {
    HDC screen = GetDC(nullptr), mem = CreateCompatibleDC(screen);
    HBITMAP bmp = CreateCompatibleBitmap(screen, TW, TH);
    HGDIOBJ old = SelectObject(mem, bmp);
    PaintTv(mem);
    SelectObject(mem, old);
    BITMAPINFOHEADER bi{sizeof bi, TW, TH, 1, 24, BI_RGB};
    std::vector<char> px(((TW * 3 + 3) & ~3) * TH);
    GetDIBits(mem, bmp, 0, TH, px.data(), (BITMAPINFO *)&bi, DIB_RGB_COLORS);
    BITMAPFILEHEADER fh{0x4D42, (DWORD)(sizeof fh + sizeof bi + px.size()), 0, 0, (DWORD)(sizeof fh + sizeof bi)};
    FILE *f = nullptr;
    if (!_wfopen_s(&f, path.c_str(), L"wb") && f) { fwrite(&fh, sizeof fh, 1, f); fwrite(&bi, sizeof bi, 1, f); fwrite(px.data(), 1, px.size(), f); fclose(f); }
    DeleteObject(bmp); DeleteDC(mem); ReleaseDC(nullptr, screen);
}

// tv-snapshot.exe <package folder with lang\ and language.txt> <output folder>
int wmain(int argc, wchar_t **argv) {
    if (argc < 3) return 2;
    g_pkg = argv[1];
    const std::wstring out = argv[2];
    g_main = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
    LoadLanguage();
    g_tv = true;
    g_rainRows = 41;
    InitRain();
    for (int i = 0; i < 300; i++) StepRain();
    g_statusLoaded = true;
    g_status[L"vodkaDir"] = L"X";
    g_status[L"version"] = L"0.8.1";
    g_status[L"coopReady"] = L"yes";
    g_console.push_back({L"[OK] Controllers detected: 2", C_TERM});
    ReadMode();

    // co-op: every row can be used, the list goes round
    SetMode(1);
    CHECK(g_coop && Mode() == 1);
    g_tvRow = TV_PLAY;
    TvKey(TK_DOWN); CHECK(g_tvRow == TV_MODE);
    TvKey(TK_RIGHT); CHECK(Mode() == 2);
    TvKey(TK_LEFT); TvKey(TK_LEFT); CHECK(Mode() == 0 && !g_coop);
    // Solo: the external mods row is skipped
    TvKey(TK_DOWN); CHECK(g_tvRow == TV_LAUNCH);
    bool direct = g_direct;
    TvKey(TK_OK); CHECK(g_direct != direct);
    CHECK(ReadSmall(PlayFile()).compare(0, 6, direct ? "vodka" : "direct") == 0);
    TvKey(TK_UP); CHECK(g_tvRow == TV_MODE);
    TvKey(TK_UP); CHECK(g_tvRow == TV_PLAY);
    TvKey(TK_UP); CHECK(g_tvRow == TV_QUIT);
    // B goes to Exit and never quits; the message box takes A and B only
    g_tvRow = TV_MODE;
    TvKey(TK_BACK); CHECK(g_tvRow == TV_QUIT && IsWindow(g_main));
    g_tvMessage = L"x"; TvKey(TK_DOWN); CHECK(g_tvRow == TV_QUIT); TvKey(TK_BACK); CHECK(g_tvMessage.empty());
    // nothing works while a script runs but the move between rows and Exit
    g_busy = true; g_tvRow = TV_QUIT; TvKey(TK_DOWN); CHECK(g_tvRow == TV_QUIT); g_busy = false;
    // the mouse: the left half of a value goes back
    RECT m = TvRowRect(TV_MODE);
    int before = Mode();
    TvClick(POINT{m.right - 10, m.top + 5}); CHECK(Mode() == (before + 1) % 4);
    TvClick(POINT{m.left + TV_VALUE + 4, m.top + 5}); CHECK(Mode() == before);
    // the update row: only when GitHub has a newer TwinPort; Exit takes its place otherwise
    RECT q = TvRowRect(TV_QUIT);
    CHECK(TvRowAt(POINT{q.left + 5, q.top + 5}) == TV_QUIT && !TvEnabled(TV_UPDATE));
    g_update = L"1.0.1";
    g_tvRow = TV_LAUNCH; TvKey(TK_DOWN); CHECK(g_tvRow == TV_UPDATE);
    TvKey(TK_RIGHT); CHECK(g_tvRow == TV_UPDATE && g_task == 0);  // left and right change nothing on a button
    TvKey(TK_DOWN); CHECK(g_tvRow == TV_QUIT);
    q = TvRowRect(TV_QUIT); CHECK(q.top > TvRowRect(TV_UPDATE).top && TvRowAt(POINT{q.left + 5, q.top + 5}) == TV_QUIT);
    g_gameRunning = true; CHECK(!TvEnabled(TV_UPDATE)); g_gameRunning = false;
    g_tvRow = TV_UPDATE;
    Shot(out + L"\\tv-update.bmp");
    g_update.clear();

    SetMode(1);
    g_mods = true;
    g_tvRow = TV_PLAY;
    Shot(out + L"\\tv-menu.bmp");
    g_tvRow = TV_MODS;
    Shot(out + L"\\tv-mods.bmp");
    g_tvTitle = TF("launcher.log.failed", "Failed (code {0})", {L"1"});
    g_tvMessage = L"Checking the co-op files...\n[!!] nvngx_dlss.dll not found next to vodka.exe\nReinstall VODKA's components with its launcher, then click Play again.";
    Shot(out + L"\\tv-error.bmp");
    printf(g_failed ? "%d check(s) failed\n" : "OK: TV screen logic, 4 pictures\n", g_failed);
    return g_failed ? 1 : 0;
}
