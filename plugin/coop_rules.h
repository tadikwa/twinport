// SPDX-License-Identifier: GPL-3.0-or-later
// Co-op rules chosen in the menu, kept in coop-rules.ini next to coop-input.cfg.
// Same keys and values as 4PlayersCoop's coop.ini, so a copied file keeps its meaning.
#pragma once

#include "coop_aim.h"
#include "coop_health.h"
#include "twinport_i18n.h"

#include <string>

namespace coop_rules {

struct Rules {
    bool friendlyFire = false;
    bool unlimitedAmmo = false;
    bool autoRevive = false;
    bool markers = true;
    coop_health::Mode healthBars = coop_health::kDefaultMode;
    // Shared camera: on when a second player joins, Smart style unless the player chose otherwise.
    bool dynamicCamera = true;
    int cameraStyle = 1;  // index in kCameraStyles, same order as CoopCamera::Style
    coop_aim::Mode aimMode = coop_aim::Mode::Auto;  // players 2 to 4
    bool operator==(const Rules& o) const {
        return friendlyFire == o.friendlyFire && unlimitedAmmo == o.unlimitedAmmo && autoRevive == o.autoRevive &&
               markers == o.markers && healthBars == o.healthBars && dynamicCamera == o.dynamicCamera &&
               cameraStyle == o.cameraStyle && aimMode == o.aimMode;
    }
};

inline constexpr const char* kCameraStyles[] = {"classic", "smart", "aerial"};

inline bool parse_switch(const std::string& value, bool fallback) {
    if (value == "on" || value == "1" || value == "true") return true;
    if (value == "off" || value == "0" || value == "false") return false;
    return fallback;
}

inline Rules parse(const std::string& text) {
    Rules rules;
    const auto values = twinport_i18n::parse(text);
    const auto get = [&](const char* key) {
        const auto it = values.find(key);
        return it == values.end() ? std::string{} : it->second;
    };
    rules.friendlyFire = parse_switch(get("friendly_fire"), rules.friendlyFire);
    rules.unlimitedAmmo = parse_switch(get("infinite_ammo"), rules.unlimitedAmmo);
    rules.markers = parse_switch(get("markers"), rules.markers);
    const auto revive = get("clone_revive");
    rules.autoRevive = revive == "auto" ? true : revive == "manual" ? false : rules.autoRevive;
    rules.healthBars = coop_health::parse(get("health_bars"));
    rules.dynamicCamera = parse_switch(get("dynamic_camera"), rules.dynamicCamera);
    for (int i = 0; i < 3; ++i)
        if (get("camera_style") == kCameraStyles[i]) rules.cameraStyle = i;
    for (int i = 0; i < 3; ++i) {
        if (get("aim_assist") == coop_aim::kLegacyKeys[i]) rules.aimMode = static_cast<coop_aim::Mode>(i);
        if (get("aim_mode") == coop_aim::kModeKeys[i]) rules.aimMode = static_cast<coop_aim::Mode>(i);
    }
    return rules;
}

inline std::string serialize(const Rules& rules) {
    const auto on = [](bool value) { return value ? "on" : "off"; };
    return std::string("# TwinPort co-op rules, written by the in-game menu\n") +
           "friendly_fire = " + on(rules.friendlyFire) + "\n" +
           "infinite_ammo = " + on(rules.unlimitedAmmo) + "\n" +
           "clone_revive = " + (rules.autoRevive ? "auto" : "manual") + "\n" +
           "health_bars = " + coop_health::keys[static_cast<std::size_t>(rules.healthBars)] + "\n" +
           "markers = " + on(rules.markers) + "\n" +
           "dynamic_camera = " + on(rules.dynamicCamera) + "\n" +
           "camera_style = " + kCameraStyles[rules.cameraStyle] + "\n" +
           "aim_mode = " + coop_aim::kModeKeys[static_cast<int>(rules.aimMode)] + "\n";
}

}  // namespace coop_rules
