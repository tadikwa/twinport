#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string_view>

namespace coop_health {

enum class Mode { Off, Hud, Overhead, Both };
inline constexpr Mode kDefaultMode = Mode::Both;
inline constexpr std::array<const char*, 4> labels{"OFF", "HUD", "Overhead", "Both"};
inline constexpr std::array<const char*, 4> keys{"off", "hud", "overhead", "both"};

inline Mode parse(std::string_view value) {
    for (std::size_t i = 0; i < keys.size(); ++i)
        if (value == keys[i] || value == labels[i]) return static_cast<Mode>(i);
    return kDefaultMode;
}

inline Mode next(Mode mode) {
    return static_cast<Mode>((static_cast<unsigned>(mode) + 1) % keys.size());
}

inline bool hud(Mode mode) { return mode == Mode::Hud || mode == Mode::Both; }
inline bool overhead(Mode mode) { return mode == Mode::Overhead || mode == Mode::Both; }

struct Gauge {
    float fraction = 0;
    float fill = 0;
    int maximum = 0;

    void update(int current, int limit, float dt, bool replaced) {
        if (limit <= 0) {
            *this = {};
            return;
        }
        const float target = std::clamp(static_cast<float>(current) / limit, 0.f, 1.f);
        // Keep the numeric reading exact. Only animate the trail of the fill.
        if (replaced || maximum != limit || target == 0 || fraction == 0)
            fill = target;
        else
            fill += (target - fill) * (1.f - std::exp(-dt * 20.f));
        fraction = target;
        maximum = limit;
    }
};

// Teammate revive: a living teammate stays close to a downed player for kReviveHoldMs.
inline constexpr float kReviveRange = 3.0f;  // metres, centre to centre: the downed body lies stretched out
inline constexpr std::uint64_t kReviveHoldMs = 3000;

// Percentage done (0 when nobody helps, 100 = stand up now); `since` remembers when help started.
inline int revive_step(std::uint64_t& since, bool helped, std::uint64_t now) {
    if (!helped) {
        since = 0;
        return 0;
    }
    if (!since) since = now;
    return static_cast<int>(std::min<std::uint64_t>(100, (now - since) * 100 / kReviveHoldMs));
}

} // namespace coop_health
