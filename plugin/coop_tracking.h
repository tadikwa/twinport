#pragma once

// Following the other players: the arrow on the screen edge for a player out of view, the distance
// text, and the camera distance that keeps every player in frame. Pure maths, checked by coop_regression.

#include <shvi/vi_ui.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace coop_tracking {

constexpr float kAspect = 16.0f / 9.0f;  // the overlay's layout aspect

struct EdgeMarker {
    float x = 0.5f, y = 0.5f;         // arrow tip, screen units (0..1, y down)
    float dirX = 0.0f, dirY = -1.0f;  // unit direction on screen, square units
};

// localRight / localAhead: the player's offset in the camera's horizontal frame. Ahead is up on screen,
// so a player behind the camera gets an arrow on the bottom edge, never a mirrored one at the top.
// w, h: the picture in screen units (a split view's picture may be 1 x 2 of them).
inline EdgeMarker edge_marker(float localRight, float localAhead, float inset = 0.07f, float w = 1.0f,
                              float h = 1.0f) {
    float px = localRight, py = -localAhead;
    const float length = std::hypot(px, py);
    if (length < 1e-4f) { px = 0.0f; py = 1.0f; }
    else { px /= length; py /= length; }
    const float nx = px / kAspect;
    float t = 1e9f;
    if (std::fabs(nx) > 1e-6f) t = std::min(t, (w * 0.5f - inset) / std::fabs(nx));
    if (std::fabs(py) > 1e-6f) t = std::min(t, (h * 0.5f - inset) / std::fabs(py));
    return {w * 0.5f + nx * t, h * 0.5f + py * t, px, py};
}

// A player's own camera in a vehicle: it turns with the vehicle, and goes back behind it once the stick
// has been left alone for 1.5 s on the move. Radians.
inline float ride_yaw(float yaw, float before, float heading, float stickIdle, float speed, float dt) {
    constexpr float kTurn = 6.28318531f;
    yaw += std::remainder(heading - before, kTurn);
    if (stickIdle > 1.5f && speed > 3.0f) yaw += std::remainder(heading - yaw, kTurn) * (1.0f - std::exp(-2.0f * dt));
    return std::remainder(yaw, kTurn);
}

// A walking player who does not get anywhere: true once after 1.2 s with the stick pushed and less than 25 cm
// covered, then every 3.2 s at most. The walk task can be lost inside the title while the stick stays the same.
struct WalkWatch {
    float x = 0.0f, y = 0.0f;
    std::uint64_t since = 0;

    bool stuck(float atX, float atY, bool walking, std::uint64_t now) {
        if (!walking || !since || std::hypot(atX - x, atY - y) >= 0.25f) {
            x = atX, y = atY, since = now;
            return false;
        }
        if (now < since + 1200) return false;
        since = now + 2000;
        return true;
    }
};

inline std::string distance_text(float meters) {
    char text[24];
    if (!(meters >= 0.0f)) meters = 0.0f;
    if (meters < 999.5f) std::snprintf(text, sizeof(text), "%d m", static_cast<int>(meters + 0.5f));
    else std::snprintf(text, sizeof(text), "%.1f km", meters / 1000.0f);
    return text;
}

// A chevron of small squares (the overlay draws rectangles and text only), outlined in dark for
// daylight, with "P2 42 m" just inside the screen.
inline void append_edge_arrow(shvi::ui::DrawList& out, const EdgeMarker& m, shvi::ui::Color color,
                              const std::string& label, float w = 1.0f, float h = 1.0f) {
    using Cmd = shvi::ui::DrawCmd;
    constexpr float kDot = 0.0046f, kStep = 0.0040f, kSpread = 0.72f;
    constexpr int kDots = 5;
    const float c = std::cos(kSpread), s = std::sin(kSpread);
    const shvi::ui::Color shade{10, 12, 16, 170};
    for (int pass = 0; pass < 2; ++pass) {
        const float size = pass == 0 ? kDot * 1.7f : kDot;
        for (int side = -1; side <= 1; side += 2) {
            const float bx = -m.dirX, by = -m.dirY;  // the two arms run back from the tip
            const float ax = bx * c - side * by * s, ay = side * bx * s + by * c;
            for (int k = 0; k < kDots; ++k) {
                const float px = m.x + ax * kStep * k / kAspect, py = m.y + ay * kStep * k;
                out.push_back({Cmd::Rect, px - size * 0.5f / kAspect, py - size * 0.5f, size / kAspect, size,
                               pass == 0 ? shade : color, {}});
            }
        }
    }
    Cmd text{};
    text.kind = Cmd::Text;
    text.x = std::clamp(m.x - m.dirX * 0.048f / kAspect, 0.05f, w - 0.05f);
    text.y = std::clamp(m.y - m.dirY * 0.048f - 0.011f, 0.03f, h - 0.06f);
    text.scale = 0.24f;
    text.font = shvi::ui::font::Bold;
    text.color = color;
    text.align = shvi::ui::Align::Center;
    text.text = label;
    out.push_back(std::move(text));
}

// Distance back from `center` that fits every point in the view, for a camera at yaw (forward on the
// ground = (-sin yaw, cos yaw), as CoopCamera orbits) looking down by `pitch`. margin < 1 keeps the
// points inside that share of the half-screen. fovDeg is vertical.
template <class V>
float frame_distance(const std::vector<V>& points, V center, float yaw, float pitch, float fovDeg,
                     float aspect, float margin) {
    const float hx = -std::sin(yaw), hy = std::cos(yaw);
    const float cp = std::cos(pitch), sp = std::sin(pitch);
    const float fx = hx * cp, fy = hy * cp, fz = -sp;  // forward, camera to center
    const float rx = hy, ry = -hx;                     // right, horizontal
    const float ux = ry * fz, uy = -rx * fz, uz = rx * fy - ry * fx;  // up = right x forward
    const float tanV = std::tan(fovDeg * 0.5f * 3.14159265f / 180.0f) * margin;
    const float tanH = tanV * aspect;
    float need = 0.0f;
    for (const V& p : points) {
        const float ox = p.x - center.x, oy = p.y - center.y, oz = p.z - center.z;
        const float depth = ox * fx + oy * fy + oz * fz;
        const float side = std::fabs(ox * rx + oy * ry);
        const float height = std::fabs(ox * ux + oy * uy + oz * uz);
        need = std::max(need, std::max(side / tanH, height / tanV) - depth);
    }
    return need;
}

}  // namespace coop_tracking
