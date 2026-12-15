// SPDX-License-Identifier: GPL-3.0-or-later
// Aim of players 2 to 4. The camera is shared and may face them, so the right stick points on screen
// (twin-stick): pushed right, the aim turns toward the right of the screen; released, the aim stays.
// Three modes: Free (manual only), Assisted (free aim, pulled toward a hostile near it, and a shot that
// nearly touches one lands on it), Auto (locks the best hostile; a flick of the stick switches target).
// Never toward a teammate. Heading convention of the plugin: 0 = +Y, counter-clockwise, radians;
// direction = (-sin, cos).
#pragma once

#include <cmath>
#include <cstddef>

namespace coop_aim {

enum class Mode { Free, Assisted, Auto };
inline constexpr const char* kModeKeys[] = {"free", "assisted", "auto"};
// Keys of 0.6.0 and earlier (off, light, strong assist) still read.
inline constexpr const char* kLegacyKeys[] = {"off", "light", "strong"};
inline constexpr float kPi = 3.14159265358979f;

struct Tuning {
    float coneRad;     // a hostile within this angle of where the player points pulls the aim
    float rate;        // how fast the aim settles on it, per second
    float correctRad;  // Assisted: a shot this close to a hostile lands on it
    float correctMiss; // or a shot passing within this many metres of it
};

inline Tuning tuning(Mode mode) {
    switch (mode) {
        case Mode::Free: return {0.0f, 0.0f, 0.0f, 0.0f};
        case Mode::Auto: return {35.0f * kPi / 180.0f, 22.0f, 0.0f, 0.0f};
        default: return {9.0f * kPi / 180.0f, 9.0f, 4.5f * kPi / 180.0f, 0.55f};
    }
}

inline Mode next(Mode mode) {
    return mode == Mode::Auto ? Mode::Assisted : mode == Mode::Assisted ? Mode::Free : Mode::Auto;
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

// A flick: the stick leaves the centre and passes 0.7 in one push. Returns true once per push;
// `armed` comes back when the stick returns near the centre.
inline bool flicked(bool& armed, float x, float y) {
    const float m = std::hypot(x, y);
    if (m < 0.3f) armed = true;
    if (!armed || m < 0.7f) return false;
    armed = false;
    return true;
}

// Next target in the flick's direction. Offsets are each candidate minus the current target, on the
// ground in camera axes (x to the right of the screen, y away from the camera), so a flick to the right
// takes the hostile to the right of the current one. -1 when nobody lies that way (within 70 degrees).
inline int pick_switch(const float* offX, const float* offY, std::size_t count, float flickX, float flickY) {
    const float fl = std::hypot(flickX, flickY);
    if (fl < 1e-3f) return -1;
    const float fx = flickX / fl, fy = flickY / fl;
    int best = -1;
    float bestScore = 1e9f;
    for (std::size_t i = 0; i < count; ++i) {
        const float d = std::hypot(offX[i], offY[i]);
        if (d < 0.5f) continue;  // the current target itself, or someone at its side
        const float cosA = (offX[i] * fx + offY[i] * fy) / d;
        if (cosA < 0.34f) continue;
        const float score = d * (2.0f - cosA);
        if (score < bestScore) {
            bestScore = score;
            best = static_cast<int>(i);
        }
    }
    return best;
}

// Auto: which hostile to lock. Lower is better: near, fighting this player, in sight, standing, then close to
// where the player points; a hidden or downed one only when nobody else is there. One already locked by a
// teammate costs a little, so a group spreads over the enemies but can still all take the same one.
inline float acquire_score(float gapRad, float dist, bool threatensMe, bool visible, bool down = false,
                           int takenByMates = 0) {
    return gapRad * 0.6f + dist * 0.045f - (threatensMe ? 0.6f : 0.0f) + (visible ? 0.0f : 1.5f) +
           (down ? 1.2f : 0.0f) + 0.25f * static_cast<float>(takenByMates);
}

// Assisted: does a shot along `aim` land on a hostile at `to` (dist metres away)?
inline bool corrects(const State& aim, const State& to, float dist, const Tuning& t) {
    if (t.correctRad <= 0.0f) return false;
    const float dy = wrap(to.yaw - aim.yaw), dp = to.pitch - aim.pitch;
    const float gap = std::sqrt(dy * dy * std::cos(aim.pitch) * std::cos(aim.pitch) + dp * dp);
    return gap <= t.correctRad || dist * std::sin(gap < kPi / 2 ? gap : kPi / 2) <= t.correctMiss;
}

// Is point p within r metres of the segment a-b (a teammate in the line of fire)?
inline bool near_segment(float ax, float ay, float az, float bx, float by, float bz,
                         float px, float py, float pz, float r) {
    const float vx = bx - ax, vy = by - ay, vz = bz - az;
    const float len2 = vx * vx + vy * vy + vz * vz;
    float k = len2 > 1e-6f ? ((px - ax) * vx + (py - ay) * vy + (pz - az) * vz) / len2 : 0.0f;
    if (k <= 0.02f || k >= 0.98f) return false;  // behind the shooter or past the target: not in the line
    const float cx = ax + vx * k - px, cy = ay + vy * k - py, cz = az + vz * k - pz;
    return cx * cx + cy * cy + cz * cz <= r * r;
}

}  // namespace coop_aim
