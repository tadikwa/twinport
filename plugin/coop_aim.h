// SPDX-License-Identifier: GPL-3.0-or-later
// Free aim of players 2 to 4. The camera is shared and may face them, so the right stick points on screen
// (twin-stick): pushed right, the aim turns toward the right of the screen; released, the aim stays.
// An optional assist bends the aim toward a hostile ped close to that direction, never toward a teammate.
// Heading convention of the plugin: 0 = +Y, counter-clockwise, radians; direction = (-sin, cos).
#pragma once

#include <cmath>

namespace coop_aim {

enum class Assist { Off, Light, Strong };
inline constexpr const char* kAssistKeys[] = {"off", "light", "strong"};
inline constexpr float kPi = 3.14159265358979f;

struct Tuning {
    float coneRad;  // a hostile within this angle of where the player points bends the aim
    float rate;     // how fast the aim settles on it, per second
};

inline Tuning tuning(Assist assist) {
    switch (assist) {
        case Assist::Off: return {0.0f, 0.0f};
        case Assist::Strong: return {28.0f * kPi / 180.0f, 14.0f};
        default: return {11.0f * kPi / 180.0f, 7.0f};
    }
}

inline Assist next(Assist assist) {
    return assist == Assist::Off ? Assist::Light : assist == Assist::Light ? Assist::Strong : Assist::Off;
}

inline float wrap(float r) {
    while (r > kPi) r -= 2.0f * kPi;
    while (r < -kPi) r += 2.0f * kPi;
    return r;
}

inline float heading_of(float dx, float dy) { return wrap(std::atan2(-dx, dy)); }

constexpr float kMinPitch = -0.75f;  // about -43 degrees
constexpr float kMaxPitch = 1.05f;   // about +60 degrees
constexpr float kStickDeadzone = 0.35f;

struct State {
    float yaw = 0.0f;
    float pitch = 0.0f;
};

// The stick, read on screen, turns the aim toward where it points: quick, but never a jump.
// camFx/camFy and camRx/camRy are the camera's forward and right on the ground.
inline bool steer(float& yaw, float stickRight, float stickUp,
                  float camFx, float camFy, float camRx, float camRy, float dt) {
    if (std::hypot(stickRight, stickUp) < kStickDeadzone) return false;
    const float dx = camFx * stickUp + camRx * stickRight, dy = camFy * stickUp + camRy * stickRight;
    if (std::hypot(dx, dy) < 1e-3f) return false;
    constexpr float kTurnRate = 12.0f;  // radians a second: half a turn in about a quarter of a second
    const float delta = wrap(heading_of(dx, dy) - yaw), step = kTurnRate * dt;
    yaw = wrap(yaw + (delta > step ? step : delta < -step ? -step : delta));
    return true;
}

// Unit vector of the aim.
inline void direction(const State& s, float& dx, float& dy, float& dz) {
    const float c = std::cos(s.pitch);
    dx = -std::sin(s.yaw) * c;
    dy = std::cos(s.yaw) * c;
    dz = std::sin(s.pitch);
}

// Yaw and pitch that point from (ox, oy, oz) to (tx, ty, tz).
inline State toward(float ox, float oy, float oz, float tx, float ty, float tz) {
    const float dx = tx - ox, dy = ty - oy, dz = tz - oz;
    State s;
    s.yaw = heading_of(dx, dy);
    s.pitch = std::atan2(dz, std::hypot(dx, dy));
    if (s.pitch < kMinPitch) s.pitch = kMinPitch;
    if (s.pitch > kMaxPitch) s.pitch = kMaxPitch;
    return s;
}

// Aim between where the player points (blend 0) and the assisted target (blend 1).
inline State blend(const State& base, const State& target, float k) {
    return {wrap(base.yaw + wrap(target.yaw - base.yaw) * k), base.pitch + (target.pitch - base.pitch) * k};
}

// The blend rises toward 1 while a hostile is in the cone and falls back to 0 otherwise.
inline float settle(float k, bool onTarget, float rate, float dt) {
    const float step = (rate > 0.0f ? rate : 8.0f) * dt;
    k += onTarget ? step : -step;
    return k < 0.0f ? 0.0f : k > 1.0f ? 1.0f : k;
}

}  // namespace coop_aim
