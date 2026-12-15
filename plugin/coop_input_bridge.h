#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

namespace coop_input {

enum class Route : std::uint32_t { Legacy, Keyboard, Muted, Controller1 };

struct Snapshot {
    std::uint32_t connected = 0;
    struct Pad {
        std::uint64_t buttonsAndSticks = 0;
        std::uint32_t look = 0;
    } pads[4];
};

class Bridge {
public:
    bool Read(Snapshot& snapshot);
    void SetRoute(Route route) const;

private:
    void* page_ = nullptr;
};

// TwinPort Labs Remote: the pad of a player on another computer, written by the host
// streamer (labs/remote) in Local\TwinPortRemotePad. Same layout as XINPUT_GAMEPAD.
struct RemoteGamepad {
    std::uint16_t buttons;
    std::uint8_t leftTrigger, rightTrigger;
    std::int16_t lx, ly, rx, ry;
};
// False when the page is missing or its state is older than 250 ms.
bool ReadRemotePad(RemoteGamepad& pad);

// Folder of the co-op package (it holds versions.json) above this plugin; empty outside one.
std::filesystem::path PackageRoot();
// Assignment file shared by the launcher and the in-game menu: in the package, else the LARP data folder.
std::filesystem::path PreferencesPath();
std::filesystem::path LegacyPreferencesPath();
// What the running game really uses, for the launcher.
std::filesystem::path LiveStatePath();
bool SavePreferences(const std::filesystem::path& path, const std::string& contents);
bool GameHasFocus();
// Windows locale name such as "fr-FR", or "" when unavailable.
std::string SystemLocale();

} // namespace coop_input
