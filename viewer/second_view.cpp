// TwinPort second view (experimental): shows the frames the game renders from
// the second player's camera, read from the runner's shared frame
// (Local\TwinPortSecondView, written by larp-gpu's coopview module).
// S saves the current picture as a BMP next to this program.
// --snapshot <file.bmp>: waits up to 10 s for one frame, saves it and exits
// (0 saved, 2 no frame): a check of the shared frame without a window.
#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "frame_convert.h"

namespace {

constexpr wchar_t kSharedName[] = L"Local\\TwinPortSecondView";
constexpr std::size_t kHeaderBytes = 4096;
constexpr std::size_t kPixelBytes = std::size_t{64} << 20;
constexpr std::uint32_t kMagic = 0x31565054;  // "TPV1"

struct Header {
    std::uint32_t magic;
    std::uint32_t version;
    std::atomic<std::uint64_t> sequence;
    std::uint64_t frame;
    std::uint64_t published;
    std::uint32_t width;
    std::uint32_t height;
    std::uint32_t rowPitch;
    std::uint32_t format;
    std::uint64_t writtenUs;
};
static_assert(sizeof(Header) == 56, "must match larp-gpu coopview::Header");

struct Picture {
    std::uint32_t width = 0, height = 0, format = 0;
    std::uint64_t frame = 0, published = 0;
    std::vector<std::uint8_t> bgra;  // top-down rows, 4 bytes a pixel
};

const std::uint8_t* g_shared = nullptr;
std::uint64_t g_lastSequence = 0;
std::vector<std::uint8_t> g_raw;
Picture g_picture;
bool g_unknownFormat = false;
DWORD g_fpsTick = 0;
unsigned g_fpsFrames = 0;
double g_fps = 0.0;

bool open_shared() {
    if (g_shared) return true;
    HANDLE mapping = OpenFileMappingW(FILE_MAP_READ, FALSE, kSharedName);
    if (!mapping) return false;
    g_shared = static_cast<const std::uint8_t*>(MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0));
    CloseHandle(mapping);  // the view keeps the mapping
    return g_shared != nullptr;
}

// True when a new picture was taken.
bool take_frame() {
    if (!open_shared()) return false;
    auto* header = reinterpret_cast<const Header*>(g_shared);
    if (header->magic != kMagic) return false;
    for (int attempt = 0; attempt < 3; ++attempt) {
        const std::uint64_t before = header->sequence.load(std::memory_order_acquire);
        if (before & 1 || before == g_lastSequence) return false;
        const std::uint32_t width = header->width, height = header->height;
        const std::uint32_t pitch = header->rowPitch, format = header->format;
        const std::uint64_t frame = header->frame, published = header->published;
        const std::size_t length = std::size_t{pitch} * height;
        if (!width || !height || length > kPixelBytes || pitch < width * 4) return false;
        g_raw.resize(length);
        std::memcpy(g_raw.data(), g_shared + kHeaderBytes, length);
        std::atomic_thread_fence(std::memory_order_acquire);
        if (header->sequence.load(std::memory_order_relaxed) != before) continue;
        g_lastSequence = before;
        g_picture.width = width;
        g_picture.height = height;
        g_picture.format = format;
        g_picture.frame = frame;
        g_picture.published = published;
        g_picture.bgra.resize(std::size_t{width} * height * 4);
        g_unknownFormat = false;
        for (std::uint32_t y = 0; y < height; ++y) {
            if (!twinport_view::to_bgra(format, g_raw.data() + std::size_t{pitch} * y,
                                        g_picture.bgra.data() + std::size_t{width} * 4 * y, width)) {
                g_unknownFormat = true;
                break;
            }
        }
        return true;
    }
    return false;
}

bool write_bmp(const wchar_t* path) {
    if (g_picture.bgra.empty()) return false;
    BITMAPINFOHEADER info{sizeof(info), static_cast<LONG>(g_picture.width), -static_cast<LONG>(g_picture.height), 1, 32,
                          BI_RGB};
    const DWORD bytes = static_cast<DWORD>(g_picture.bgra.size());
    BITMAPFILEHEADER file{0x4D42, static_cast<DWORD>(sizeof(file) + sizeof(info) + bytes), 0, 0,
                          static_cast<DWORD>(sizeof(file) + sizeof(info))};
    HANDLE out = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (out == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    const bool ok = WriteFile(out, &file, sizeof(file), &written, nullptr) &&
                    WriteFile(out, &info, sizeof(info), &written, nullptr) &&
                    WriteFile(out, g_picture.bgra.data(), bytes, &written, nullptr);
    CloseHandle(out);
    return ok;
}

void save_bmp() {
    wchar_t path[MAX_PATH];
    const DWORD length = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (!length || length >= MAX_PATH) return;
    wchar_t* slash = wcsrchr(path, L'\\');
    if (!slash) return;
    swprintf(slash + 1, MAX_PATH - (slash + 1 - path), L"second-view-%llu.bmp",
             static_cast<unsigned long long>(g_picture.frame));
    write_bmp(path);
}

void update_title(HWND window) {
    wchar_t title[200];
    if (!g_shared) {
        swprintf(title, 200, L"TwinPort - second view - waiting for the game");
    } else if (g_picture.bgra.empty()) {
        swprintf(title, 200, L"TwinPort - second view - no frame yet");
    } else {
        swprintf(title, 200, L"TwinPort - second view - %ux%u fmt %u - %.1f fps - frame %llu (%llu sent)%s",
                 g_picture.width, g_picture.height, g_picture.format, g_fps,
                 static_cast<unsigned long long>(g_picture.frame),
                 static_cast<unsigned long long>(g_picture.published), g_unknownFormat ? L" - UNKNOWN FORMAT" : L"");
    }
    SetWindowTextW(window, title);
}

LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
    case WM_PAINT: {
        PAINTSTRUCT paint;
        HDC dc = BeginPaint(window, &paint);
        RECT client;
        GetClientRect(window, &client);
        if (g_picture.bgra.empty()) {
            FillRect(dc, &client, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
        } else {
            // Letterboxed to the picture's aspect.
            const int cw = client.right, ch = client.bottom;
            int w = cw, h = static_cast<int>(static_cast<long long>(cw) * g_picture.height / g_picture.width);
            if (h > ch) {
                h = ch;
                w = static_cast<int>(static_cast<long long>(ch) * g_picture.width / g_picture.height);
            }
            const int x = (cw - w) / 2, y = (ch - h) / 2;
            PatBlt(dc, 0, 0, cw, y, BLACKNESS);
            PatBlt(dc, 0, y + h, cw, ch - y - h, BLACKNESS);
            PatBlt(dc, 0, y, x, h, BLACKNESS);
            PatBlt(dc, x + w, y, cw - x - w, h, BLACKNESS);
            BITMAPINFO info{};
            info.bmiHeader = {sizeof(BITMAPINFOHEADER), static_cast<LONG>(g_picture.width),
                              -static_cast<LONG>(g_picture.height), 1, 32, BI_RGB};
            SetStretchBltMode(dc, HALFTONE);
            StretchDIBits(dc, x, y, w, h, 0, 0, g_picture.width, g_picture.height, g_picture.bgra.data(), &info,
                          DIB_RGB_COLORS, SRCCOPY);
        }
        EndPaint(window, &paint);
        return 0;
    }
    case WM_KEYDOWN:
        if (wparam == 'S') save_bmp();
        if (wparam == VK_ESCAPE) DestroyWindow(window);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv && argc == 3 && wcscmp(argv[1], L"--snapshot") == 0) {
        for (DWORD start = GetTickCount(); GetTickCount() - start < 10000; Sleep(5)) {
            if (take_frame()) return write_bmp(argv[2]) && !g_unknownFormat ? 0 : 3;
        }
        return 2;
    }
    WNDCLASSW type{};
    type.lpfnWndProc = window_proc;
    type.hInstance = instance;
    type.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512))  /* IDC_ARROW */;
    type.lpszClassName = L"TwinPortSecondView";
    RegisterClassW(&type);
    RECT size{0, 0, 1280, 720};
    AdjustWindowRect(&size, WS_OVERLAPPEDWINDOW, FALSE);
    HWND window = CreateWindowW(type.lpszClassName, L"TwinPort - second view", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT,
                                CW_USEDEFAULT, size.right - size.left, size.bottom - size.top, nullptr, nullptr,
                                instance, nullptr);
    if (!window) return 1;
    ShowWindow(window, show);
    timeBeginPeriod(1);
    g_fpsTick = GetTickCount();
    MSG message;
    for (;;) {
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            if (message.message == WM_QUIT) {
                timeEndPeriod(1);
                return 0;
            }
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        if (take_frame()) {
            ++g_fpsFrames;
            InvalidateRect(window, nullptr, FALSE);
        }
        const DWORD now = GetTickCount();
        if (now - g_fpsTick >= 1000) {
            g_fps = g_fpsFrames * 1000.0 / (now - g_fpsTick);
            g_fpsFrames = 0;
            g_fpsTick = now;
            update_title(window);
        }
        Sleep(2);
    }
}
