#include "coop_input_bridge.h"

#include <windows.h>
#include <atomic>
#include <cstddef>
#include <cstdlib>
#include <fstream>

namespace coop_input {
namespace {

struct Page {
    std::atomic<std::uint32_t> magic, version, route, sequence, connected;
    struct Pad {
        std::atomic<std::uint64_t> buttonsAndSticks;
        std::atomic<std::uint32_t> look;
    } pads[4];
};

static_assert(sizeof(Page) == 88 && offsetof(Page, pads) == 24);
static_assert(std::atomic<std::uint32_t>::is_always_lock_free);
static_assert(std::atomic<std::uint64_t>::is_always_lock_free);

Page* FindPage() {
    constexpr std::uintptr_t address = 0x5A52434F0000ull;
    auto* page = reinterpret_cast<Page*>(address);
    MEMORY_BASIC_INFORMATION info{};
    if (!VirtualQuery(page, &info, sizeof(info)) || info.BaseAddress != page ||
        info.State != MEM_COMMIT || info.Protect != PAGE_READWRITE || info.RegionSize < sizeof(Page)) {
        return nullptr;
    }
    return page->magic.load(std::memory_order_acquire) == 0x504F4F43 &&
        page->version.load(std::memory_order_relaxed) == 1 ? page : nullptr;
}

// Sidecar to the 88-byte V1 input page. The old runner leaves its capability word zero.
constexpr std::uint32_t kRumbleCapability = 0x31524256;  // VBR1
struct RumbleSidecar {
    std::atomic<std::uint32_t> capability;
    std::atomic<std::uint32_t> generation[4];
    std::atomic<std::uint64_t> request;
    std::atomic<std::uint64_t> title;
};
static_assert(sizeof(RumbleSidecar) == 40 && offsetof(RumbleSidecar, request) == 24);

RumbleSidecar* FindRumble(Page* page) {
    MEMORY_BASIC_INFORMATION info{};
    if (!VirtualQuery(page, &info, sizeof(info)) || info.RegionSize < sizeof(Page) + sizeof(RumbleSidecar)) {
        return nullptr;
    }
    auto* extension = reinterpret_cast<RumbleSidecar*>(reinterpret_cast<std::byte*>(page) + sizeof(Page));
    return extension->capability.load(std::memory_order_acquire) == kRumbleCapability ? extension : nullptr;
}

} // namespace

bool Bridge::Read(Snapshot& snapshot, ReadStamp* stamp) {
    if (stamp) *stamp = {};
    if (!page_) {
        page_ = FindPage();
        if (page_) rumble_ = FindRumble(static_cast<Page*>(page_));
    }
    const auto* page = static_cast<const Page*>(page_);
    if (!page) return false;
    for (int attempt = 0; attempt < 3; ++attempt) {
        const auto seq = page->sequence.load();
        if (seq & 1) continue;
        Snapshot next;
        next.connected = page->connected.load();
        for (int slot = 0; slot < 4; ++slot) {
            next.pads[slot] = {page->pads[slot].buttonsAndSticks.load(), page->pads[slot].look.load()};
            if (rumble_) next.motorGeneration[slot] = static_cast<RumbleSidecar*>(rumble_)->generation[slot].load();
        }
        if (page->sequence.load() == seq) {
            snapshot = next;
            if (stamp) *stamp = {seq, true};
            break;
        }
    }
    return true;
}

void Bridge::SetRoute(Route route) const {
    if (page_) static_cast<Page*>(page_)->route.store(static_cast<std::uint32_t>(route), std::memory_order_release);
}

void Bridge::SetDriverRumble(int slot, std::uint32_t generation) const {
    if (!rumble_) return;
    std::uint64_t request = 0;
    if (slot >= 0 && slot < 4 && generation) {
        const auto beat = static_cast<std::uint32_t>(GetTickCount64());
        request = (static_cast<std::uint64_t>(generation) << 32) |
            static_cast<std::uint32_t>((beat << 3) | static_cast<std::uint32_t>(slot + 1));
    }
    static_cast<RumbleSidecar*>(rumble_)->request.store(request, std::memory_order_release);
}

std::uint16_t Bridge::TitleRumble() const {
    if (!rumble_) return 0;
    const auto sample = static_cast<const RumbleSidecar*>(rumble_)->title.load(std::memory_order_acquire);
    const auto time = sample >> 16;
    const auto now = GetTickCount64();
    return time && now >= time && now - time <= 160 ? static_cast<std::uint16_t>(sample) : 0;
}

namespace {
struct RemotePage {
    std::atomic<std::uint32_t> magic, sequence;  // sequence is odd while the host writes
    std::atomic<std::uint64_t> tick;             // GetTickCount64 of the last state
    RemoteGamepad pad;
    std::atomic<std::uint32_t> rumble;           // written here: low | high << 8 | (GetTickCount64 & 0xFFFF) << 16
};
static_assert(sizeof(RemotePage) == 32, "the host maps 32 bytes");
RemotePage* remotePage = nullptr;
}  // namespace

bool ReadRemotePad(RemoteGamepad& pad) {
    static ULONGLONG nextOpen = 0;
    const ULONGLONG now = GetTickCount64();
    if (!remotePage) {
        if (now < nextOpen) return false;
        nextOpen = now + 2000;
        HANDLE mapping = OpenFileMappingW(FILE_MAP_READ | FILE_MAP_WRITE, FALSE, L"Local\\TwinPortRemotePad");
        if (!mapping) return false;
        remotePage = static_cast<RemotePage*>(MapViewOfFile(mapping, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, sizeof(RemotePage)));
        // The handle stays open for the game's life: it keeps the page's name, so a host started again finds
        // this same page. A view alone keeps the memory but not the name (the new host made a page of its own).
        if (!remotePage) {
            CloseHandle(mapping);
            return false;
        }
    }
    const RemotePage* page = remotePage;
    if (page->magic.load(std::memory_order_acquire) != 0x31525054) return false;  // "TPR1"
    // The last whole state counts until it is 250 ms old: meeting the host while it writes is not a pad unplugged.
    static RemoteGamepad last{};
    static std::uint64_t lastTick = 0;
    for (int attempt = 0; attempt < 3; ++attempt) {
        const auto seq = page->sequence.load(std::memory_order_acquire);
        if (seq & 1) continue;
        const RemoteGamepad next = page->pad;
        const auto tick = page->tick.load(std::memory_order_acquire);
        if (page->sequence.load(std::memory_order_acquire) != seq) continue;
        last = next;
        lastTick = tick;
        break;
    }
    if (GetTickCount64() - lastTick > 250) return false;  // the clock is read after the state: never behind it
    pad = last;
    return true;
}

void WriteRemoteRumble(std::uint8_t low, std::uint8_t high) {
    if (!remotePage) return;
    const auto stamp = static_cast<std::uint32_t>(GetTickCount64() & 0xFFFF);
    remotePage->rumble.store(low | (static_cast<std::uint32_t>(high) << 8) | (stamp << 16), std::memory_order_release);
}

std::filesystem::path PackageRoot() {
    static const std::filesystem::path root = [] {
        HMODULE self = nullptr;
        wchar_t path[MAX_PATH];
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                reinterpret_cast<LPCWSTR>(&PackageRoot), &self)) return std::filesystem::path{};
        const DWORD length = GetModuleFileNameW(self, path, MAX_PATH);
        if (length == 0 || length >= MAX_PATH) return std::filesystem::path{};
        std::error_code error;
        auto dir = std::filesystem::path(path).parent_path();
        for (int up = 0; up < 5 && dir.has_relative_path(); ++up, dir = dir.parent_path()) {
            if (std::filesystem::is_regular_file(dir / "versions.json", error)) return dir;
        }
        return std::filesystem::path{};
    }();
    return root;
}

std::filesystem::path PreferencesPath() {
    const auto root = PackageRoot();
    return root.empty() ? LegacyPreferencesPath() : root / "coop-input.cfg";
}

std::string SystemLocale() {
    wchar_t name[LOCALE_NAME_MAX_LENGTH]{};
    std::string out;
    if (GetUserDefaultLocaleName(name, LOCALE_NAME_MAX_LENGTH) > 0) {
        for (const wchar_t* ch = name; *ch; ++ch) out += static_cast<char>(*ch < 128 ? *ch : '?');
    }
    return out;
}

std::filesystem::path LiveStatePath() {
    const auto root = PackageRoot();
    return root.empty() ? std::filesystem::path{} : root / "coop-input-live.txt";
}

std::filesystem::path LegacyPreferencesPath() {
    if (const auto* data = _wgetenv(L"LARP_DATA_DIR"); data && *data) {
        return std::filesystem::path(data) / "coop-input.cfg";
    }
    if (const auto* appData = _wgetenv(L"LOCALAPPDATA"); appData && *appData) {
        return std::filesystem::path(appData) / "larp" / "data" / "coop-input.cfg";
    }
    return {};
}

bool SavePreferences(const std::filesystem::path& path, const std::string& contents) {
    if (path.empty()) return false;
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    if (error) return false;
    auto temporary = path;
    temporary += "." + std::to_string(GetCurrentProcessId()) + ".tmp";
    std::ofstream file(temporary, std::ios::trunc);
    file << contents;
    file.close();
    const bool saved = file &&
        MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    if (!saved) std::filesystem::remove(temporary, error);
    return saved;
}

bool GameHasFocus() {
    DWORD process = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &process);
    return process == GetCurrentProcessId();
}

} // namespace coop_input
