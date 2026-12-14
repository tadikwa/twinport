// SPDX-License-Identifier: GPL-3.0-or-later
// Co-op rules chosen in the menu, kept in coop-rules.ini next to coop-input.cfg.
// Same keys and values as 4PlayersCoop's coop.ini, so a copied file keeps its meaning.
#pragma once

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
    bool operator==(const Rules& o) const {
        return friendlyFire == o.friendlyFire && unlimitedAmmo == o.unlimitedAmmo && autoRevive == o.autoRevive &&
               markers == o.markers && healthBars == o.healthBars;
    }
};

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
    return rules;
}

inline std::string serialize(const Rules& rules) {
    const auto on = [](bool value) { return value ? "on" : "off"; };
    return std::string("# TwinPort co-op rules, written by the in-game menu\n") +
           "friendly_fire = " + on(rules.friendlyFire) + "\n" +
           "infinite_ammo = " + on(rules.unlimitedAmmo) + "\n" +
           "clone_revive = " + (rules.autoRevive ? "auto" : "manual") + "\n" +
           "health_bars = " + coop_health::keys[static_cast<std::size_t>(rules.healthBars)] + "\n" +
           "markers = " + on(rules.markers) + "\n";
}

}  // namespace coop_rules
