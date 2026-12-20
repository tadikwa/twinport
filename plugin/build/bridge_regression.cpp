#include "../coop_input_bridge.h"
#include <windows.h>
#include <atomic>
#include <cstring>
#include <thread>

bool test_input_page() {
    constexpr std::uintptr_t address = 0x5A52434F0000ull;
    auto* page = static_cast<std::uint32_t*>(
        VirtualAlloc(reinterpret_cast<void*>(address), 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!page) return false;
    coop_input::Bridge bridge;
    coop_input::Snapshot snapshot;
    const bool rejectedEmpty = !bridge.Read(snapshot);
    page[0] = 0x504f4f43;
    page[1] = 2;
    const bool rejectedUnknownVersion = !bridge.Read(snapshot);
    page[1] = 1;
    page[4] = 1;
    page[6] = 0x00ff1020;
    page[7] = 0x00008001;
    page[8] = 0x7fff0000;
    const bool read = bridge.Read(snapshot);
    const bool correctFrame = snapshot.connected == 1 &&
        snapshot.pads[0].buttonsAndSticks == 0x0000800100ff1020 &&
        snapshot.pads[0].look == 0x7fff0000;
    bridge.SetRoute(coop_input::Route::Keyboard);
    const bool wroteRoute = page[2] == 1;
    page[3] = 1;
    page[4] = 4;
    bridge.Read(snapshot);
    const bool ignoredPartialFrame = snapshot.connected == 1;
    bridge.SetDriverRumble(0, 7);
    const bool oldRunnerUntouched = page[28] == 0 && bridge.TitleRumble() == 0;

    page[3] = 2;
    page[22] = 0x31524256;
    page[23] = 7;
    coop_input::Bridge extended;
    const bool readExtension = extended.Read(snapshot) && snapshot.motorGeneration[0] == 7;
    extended.SetDriverRumble(0, 7);
    const bool wroteLease = (page[28] & 7) == 1 && page[29] == 7 && page[2] == 1;
    extended.SetDriverRumble(-1);
    const bool clearedLease = page[28] == 0 && page[29] == 0;
    auto* effects = reinterpret_cast<std::uint64_t*>(page + 30);
    *effects = (GetTickCount64() << 16) | 0x3412;
    const bool currentEffect = extended.TitleRumble() == 0x3412;
    *effects = ((GetTickCount64() - 180) << 16) | 0x3412;
    const bool expiredEffect = extended.TitleRumble() == 0;

    VirtualFree(page, 0, MEM_RELEASE);
    return rejectedEmpty && rejectedUnknownVersion && read && correctFrame && wroteRoute && ignoredPartialFrame &&
        oldRunnerUntouched && readExtension && wroteLease && clearedLease && currentEffect && expiredEffect;
}

// The host writes while the game reads: a pad in use must never look unplugged, and a silent one must.
bool test_remote_page() {
    HANDLE mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, 32, L"Local\\TwinPortRemotePad");
    if (!mapping || GetLastError() == ERROR_ALREADY_EXISTS) return false;
    auto* bytes = static_cast<std::uint8_t*>(MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, 32));
    if (!bytes) return false;
    auto& sequence = *reinterpret_cast<std::atomic<std::uint32_t>*>(bytes + 4);
    const auto write = [&](std::uint64_t tick, std::uint16_t buttons, int busy) {
        sequence.fetch_add(1);
        std::memcpy(bytes + 8, &tick, 8);
        std::memcpy(bytes + 16, &buttons, 2);
        for (int i = 0; i < busy; ++i) YieldProcessor();
        sequence.fetch_add(1);
    };
    write(GetTickCount64(), 0x1000, 0);
    *reinterpret_cast<std::uint32_t*>(bytes) = 0x31525054;
    coop_input::RemoteGamepad pad{};
    if (!coop_input::ReadRemotePad(pad)) return false;
    std::atomic<bool> stop = false;
    std::thread host([&] { while (!stop) { write(GetTickCount64(), 0x1000, 2000); for (int i = 0; i < 500; ++i) YieldProcessor(); } });
    bool held = true;
    const auto end = GetTickCount64() + 500;
    while (GetTickCount64() < end) held = held && coop_input::ReadRemotePad(pad) && pad.buttons == 0x1000;
    stop = true;
    host.join();
    write(GetTickCount64() - 300, 0x1000, 0);
    const bool silent = !coop_input::ReadRemotePad(pad);
    write(GetTickCount64(), 0x2000, 0);
    const bool back = coop_input::ReadRemotePad(pad) && pad.buttons == 0x2000;
    sequence.fetch_add(1);  // a host killed while writing
    Sleep(300);
    const bool dead = !coop_input::ReadRemotePad(pad);
    UnmapViewOfFile(bytes);
    CloseHandle(mapping);
    return held && silent && back && dead;
}
