#pragma once

#include <shvi/vi_ui.hpp>

#include "twinport_i18n.h"

#include <array>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

namespace coop_menu {

using twinport_i18n::tr;
using twinport_i18n::trf;

enum class Operation {
    Create, Remove, Revive, ReviveAll, Assign, AssignProtagonist, Reunite, Camera, Transfer, SetTestingTarget,
    ToggleAppearance, BorrowNearby, BorrowAimed, BorrowQuickNearest, SetCloneCharacter,
    CopyWeaponsToClone, CopyWeaponsToAll, CycleCloneWeapon, SetCloneWeapon,
    ToggleClonePickups, ToggleSharePickups, CameraStyle, ToggleMarkers,
    ToggleFriendlyFire, ToggleAmmo, ToggleRevive, CycleHealthBars, CycleAimMode, SwapSplit
};
enum class SlotState { Empty, Creating, Active, Failed, Removing };

struct Command {
    Operation operation;
    std::size_t slot = 0;
    int device = -1;
    std::uint32_t hash = 0;
};

struct WeaponChoice {
    std::uint32_t hash;
    std::string name;
    bool operator==(const WeaponChoice& other) const {
        return hash == other.hash && name == other.name;
    }
};

struct CharacterChoice {
    std::uint32_t hash;
    std::string name;
    bool operator==(const CharacterChoice& other) const {
        return hash == other.hash && name == other.name;
    }
};

struct Device {
    int id;
    std::string name;
    bool available;
    bool operator==(const Device& other) const {
        return id == other.id && name == other.name && available == other.available;
    }
};

struct Slot {
    SlotState state = SlotState::Empty;
    bool downed = false;
    std::string assignment = "Automatic";
    std::string weapon = "Unarmed";
    std::string character = "Jason";
    std::vector<Device> devices;
    std::vector<WeaponChoice> weapons;
    std::vector<CharacterChoice> characters;
    bool operator==(const Slot& other) const {
        return state == other.state && downed == other.downed &&
            assignment == other.assignment && weapon == other.weapon &&
            character == other.character && devices == other.devices &&
            weapons == other.weapons && characters == other.characters;
    }
};

struct View {
    std::string protagonist;
    std::vector<Device> protagonistDevices;
    std::array<Slot, 3> clones;
    bool hasClones = false;
    bool cameraAvailable = false;
    bool cameraSelected = false;
    std::string cameraStyle;
    bool markersEnabled = true;
    bool borrowingEnabled = true;
    bool aimAvailable = false;
    bool clonePickupsEnabled = true;
    bool sharePickupsEnabled = true;
    bool testingEnabled = false;
    bool testingAvailable = false;
    std::size_t testingTargetIndex = 0;
    std::string testingTarget;
    bool friendlyFire = false;
    bool unlimitedAmmo = false;
    bool autoRevive = false;
    int healthBars = 3;  // coop_health::Mode: off, HUD, above heads, both
    int aimMode = 2;     // coop_aim::Mode: free, assisted, auto
    int splitLayout = 0; // 0 one picture, 1 top and bottom, 2 side by side
    std::string language;
    int languageGeneration = 0;
    bool operator==(const View& other) const {
        return languageGeneration == other.languageGeneration && language == other.language &&
            friendlyFire == other.friendlyFire && unlimitedAmmo == other.unlimitedAmmo &&
            autoRevive == other.autoRevive && healthBars == other.healthBars && aimMode == other.aimMode &&
            splitLayout == other.splitLayout &&
            protagonist == other.protagonist && protagonistDevices == other.protagonistDevices &&
            clones == other.clones && hasClones == other.hasClones &&
            cameraAvailable == other.cameraAvailable && cameraSelected == other.cameraSelected &&
            cameraStyle == other.cameraStyle && markersEnabled == other.markersEnabled &&
            borrowingEnabled == other.borrowingEnabled && aimAvailable == other.aimAvailable &&
            clonePickupsEnabled == other.clonePickupsEnabled &&
            sharePickupsEnabled == other.sharePickupsEnabled &&
            testingEnabled == other.testingEnabled && testingAvailable == other.testingAvailable &&
            testingTargetIndex == other.testingTargetIndex &&
            testingTarget == other.testingTarget;
    }
};

class Menu {
public:
    bool IsOpen() const { return menu_ && menu_->IsOpen(); }
    void SetOpen(bool open) { if (menu_) menu_->SetOpen(open); }
    bool IsOnTestingPage() const {
        if (!IsOpen() || testingPath_.empty()) return false;
        const auto path = menu_->Path();
        return path.size() > testingPath_.size() && std::equal(testingPath_.begin(), testingPath_.end(), path.begin());
    }

    // Root rows never move (the Revive row stays, dimmed, when nobody is down), so a rebuild keeps the player's place.
    void Update(const View& view) {
        if (view_ && *view_ == view) return;
        const bool open = IsOpen();
        const auto path = menu_ ? menu_->Path() : std::vector<int>{};
        view_ = view;
        menu_ = std::make_unique<shvi::ui::Menu>(tr("menu.title", "TWINPORT LOCAL CO-OP"));
        rootIcons_.clear();
        auto& root = menu_->Root();
        const auto onOff = [](bool on) { return on ? tr("common.on", "On") : tr("common.off", "Off"); };
        const auto onTag = [](bool on) { return on ? kTagOn : kTagMuted; };

        // 1. Players: one sheet each, with everything that belongs to that player.
        auto& players = menu_->AddPage(tr("menu.players", "Players"));
        std::size_t joined = 1;
        std::string downed;
        for (const auto& slot : view.clones) {
            if (slot.state != SlotState::Active) continue;
            ++joined;
            if (slot.downed) downed += (downed.empty() ? "P" : " P") + std::to_string(&slot - view.clones.data() + 2);
        }
        AddRoot(root.Submenu(tr("menu.players", "Players"), players)
            .Tag(std::to_string(joined) + " / 4", kStatus)
            .Hint(tr("menu.players.hint", "Controller, weapon and character of each player")), Icon::Players);
        AddPlayerOne(players, view);
        for (std::size_t index = 0; index < view.clones.size(); ++index) AddPlayer(players, view, index);

        // 2. The actions used most in play, one press each.
        if (!downed.empty()) {
            AddRoot(Button(root, tr("menu.revive_all", "Revive players"), {Operation::ReviveAll})
                .Tag(downed, kTagDowned)
                .Hint(tr("menu.revive_all.hint", "Bring every downed player back next to Player 1")), Icon::Revive);
        } else {
            AddRoot(Button(root, tr("menu.revive_all", "Revive players"), {Operation::ReviveAll})
                .Dim()
                .Hint(tr("menu.revive_all.none", "Nobody is down")), Icon::Revive);
        }
        AddRoot(Button(root, tr("menu.reunite", "Regroup team"), {Operation::Reunite})
            .Dim(!view.hasClones)
            .Hint(view.hasClones ? tr("menu.reunite.hint", "Bring every player next to Player 1")
                                 : tr("menu.reunite.needs_player", "Add a second player first (START on a controller)")), Icon::Regroup);

        // 3. Camera and display.
        auto& camera = menu_->AddPage(tr("menu.display", "Camera & display"));
        const std::string split = view.splitLayout == 2 ? tr("split.side", "Left/right (experimental)")
                                                         : tr("split.top_bottom", "Top/bottom");
        AddRoot(root.Submenu(tr("menu.display", "Camera & display"), camera)
            .Tag(view.splitLayout ? split : view.cameraSelected ? view.cameraStyle : tr("common.off", "Off"),
                 onTag(view.splitLayout || view.cameraSelected)), Icon::Camera);
        // Split screen: each player has a camera, so no dynamic camera; A swaps the direction, kept for the next game.
        if (view.splitLayout) {
            Button(camera, tr("menu.display.split_button", "Split screen"), {Operation::SwapSplit})
                .Tag(split, kStatus)
                .Hint(tr("menu.display.split_hint", "A: top/bottom or left/right. TwinPort keeps the choice"));
        } else if (view.cameraAvailable) {
            Button(camera, tr("menu.camera.dynamic", "Dynamic camera"), {Operation::Camera})
                .Tag(onOff(view.cameraSelected), onTag(view.cameraSelected))
                .Hint(tr("menu.camera.dynamic_hint2", "Keeps every player in view. Shortcut: Ctrl+6"));
            Button(camera, tr("menu.camera.style", "Camera style"), {Operation::CameraStyle})
                .Tag(view.cameraStyle, kStatus)
                .Hint(tr("menu.camera.style_hint", "Classic, Smart (frames everyone, avoids walls) or Aerial (from above)"));
        } else {
            camera.Section(tr("menu.camera.needs_player", "Dynamic camera: add a second player first"));
        }
        Button(camera, tr("menu.markers", "Player markers"), {Operation::ToggleMarkers})
            .Tag(onOff(view.markersEnabled), onTag(view.markersEnabled))
            .Hint(tr("menu.markers.hint", "Arrows for players off screen, distance warning"));
        const std::string bars[] = {tr("common.off", "Off"), tr("health.hud", "Screen corner"),
                                    tr("health.overhead", "Above heads"), tr("health.both", "Both")};
        const int barMode = view.healthBars >= 0 && view.healthBars < 4 ? view.healthBars : 3;
        Button(camera, tr("menu.health_bars", "Health bars"), {Operation::CycleHealthBars})
            .Tag(bars[barMode], onTag(barMode != 0))
            .Hint(tr("menu.health_bars.hint", "Health of each player, in a corner of the screen and/or above heads"));

        // 4. Co-op rules.
        auto& rules = menu_->AddPage(tr("menu.rules", "Co-op rules"));
        AddRoot(root.Submenu(tr("menu.rules", "Co-op rules"), rules)
            .Hint(tr("menu.rules.hint", "Friendly fire, ammo, revive, pickups")), Icon::Rules);
        Button(rules, tr("menu.rules.friendly_fire", "Friendly fire"), {Operation::ToggleFriendlyFire})
            .Tag(onOff(view.friendlyFire), view.friendlyFire ? kTagDowned : kTagMuted)
            .Hint(tr("menu.rules.friendly_fire_hint", "On: players can hurt each other"));
        Button(rules, tr("menu.rules.aim_mode", "Aim (players 2-4)"), {Operation::CycleAimMode})
            .Tag(view.aimMode == 0 ? tr("menu.rules.aim_free", "Free")
                 : view.aimMode == 1 ? tr("menu.rules.aim_assisted", "Assisted") : tr("menu.rules.aim_auto", "Automatic"),
                 view.aimMode == 0 ? kTagMuted : kTagOn)
            .Hint(view.aimMode == 0 ? tr("menu.rules.aim_free_hint", "Free: the right stick aims, with no help")
                  : view.aimMode == 1 ? tr("menu.rules.aim_assisted_hint", "Assisted: the right stick aims; the aim is pulled toward a nearby enemy and a near miss hits it")
                  : tr("menu.rules.aim_auto_hint", "Automatic: LT locks the best enemy; flick the right stick to switch target. Never a teammate"));
        Button(rules, tr("menu.rules.ammo", "Ammo"), {Operation::ToggleAmmo})
            .Tag(view.unlimitedAmmo ? tr("menu.rules.ammo_unlimited", "Unlimited") : tr("menu.rules.ammo_real", "Real"), kTagOn)
            .Hint(tr("menu.rules.ammo_hint", "Real: players 2 to 4 use up their ammo like Player 1"));
        Button(rules, tr("menu.rules.revive", "Revive"), {Operation::ToggleRevive})
            .Tag(view.autoRevive ? tr("menu.rules.revive_auto", "Automatic") : tr("menu.rules.revive_manual", "Manual"), kTagOn)
            .Hint(tr("menu.rules.revive_hint", "Manual: stand next to a downed teammate to revive them. Automatic: they get up after 5 seconds"));
        if (view.hasClones) {
            Button(rules, tr("menu.weapons.copy_all", "Copy Player 1 weapons to all players"), {Operation::CopyWeaponsToAll})
                .Hint(tr("menu.weapons.copy_all_hint2", "Every player gets the weapons Player 1 carries"));
        }
        Button(rules, tr("menu.pickups.ground2", "Ground pickups"), {Operation::ToggleClonePickups})
            .Tag(onOff(view.clonePickupsEnabled), onTag(view.clonePickupsEnabled))
            .Hint(tr("menu.pickups.ground_hint2", "Players 2 to 4 can pick up weapons and items from the ground"));
        Button(rules, tr("menu.pickups.share2", "Share pickups"), {Operation::ToggleSharePickups})
            .Tag(view.sharePickupsEnabled ? tr("menu.pickups.team", "Team") : tr("menu.pickups.own", "Own"), onTag(view.sharePickupsEnabled))
            .Hint(tr("menu.pickups.share_hint2", "Team: what one player picks up, everyone gets"));

        // 5. Options, with the technical tools kept out of the way in Advanced.
        auto& options = menu_->AddPage(tr("menu.options", "Options"));
        AddRoot(root.Submenu(tr("menu.options", "Options"), options), Icon::Options);
        options.Section(tr("menu.options.keys", "Menu: F8, or RB + D-pad right"));
        options.Section(tr("menu.options.join", "Join: START on a free controller"));
        options.Section(trf("menu.options.language", "Language: {0}", {view.language}));
        options.Section(tr("menu.options.launcher", "Language and external mods: TwinPort launcher"));
        auto& advanced = menu_->AddPage(tr("menu.advanced", "Advanced"));
        options.Submenu(tr("menu.advanced", "Advanced"), advanced)
            .Hint(tr("menu.advanced.hint", "Experimental and test tools"));
        AddAdvanced(advanced, view, {static_cast<int>(rootIcons_.size()) - 1, static_cast<int>(options.Items().size()) - 1});

        // 6. About and credits.
        auto& credits = menu_->AddPage(tr("menu.about", "About & credits"));
        AddRoot(root.Submenu(tr("menu.about", "About & credits"), credits), Icon::About);
        credits.Section("A little experiment by Tadikwa.");
        credits.Section(tr("menu.credits.original", "Original mod: 4PlayersCoop by vyksav and contributors"));
        credits.Section(tr("menu.credits.port", "VODKA port: ToxiCreep"));
        credits.Section(tr("menu.credits.vodka", "VODKA: skuza and contributors"));
        credits.Section(tr("menu.credits.shvi", "ScriptHook VI and NativeDB: their contributors"));

        menu_->RestorePath(path);
        menu_->SetOpen(open);
    }

    std::optional<Command> Handle(shvi::ui::Action action) {
        command_.reset();
        if (menu_) menu_->Handle(action);
        return command_;
    }

    shvi::ui::DrawList Layout() const {
        using namespace shvi::ui;
        if (!IsOpen()) return {};

        constexpr Color panel{4, 7, 5, 212};
        constexpr Color frame{30, 140, 60, 190};
        constexpr Color divider{70, 255, 110, 30};
        constexpr Color accent{40, 255, 90, 255};       // Matrix green
        constexpr Color red{235, 38, 38, 255};          // logo bolts and keys
        constexpr Color accentText{150, 255, 170, 255};
        constexpr Color muted{148, 190, 158, 255};
        constexpr Color white{226, 248, 230, 255};

        Style style;
        style.x = 0.030f;
        style.y = 0.050f;
        style.width = 0.365f;
        style.padX = 0.016f;
        style.headerHeight = 0.074f;
        style.subHeight = 0.047f;
        style.itemHeight = 0.043f;
        style.footerHeight = 0.063f;
        style.titleScale = 0.60f;
        style.subScale = 0.27f;
        style.itemScale = 0.36f;
        style.tagScale = 0.29f;
        style.hintScale = 0.28f;

        const auto& page = menu_->Current();
        const bool isRoot = &page == &menu_->Root();
        const auto& items = page.Items();
        // Longer translations widen the panel rather than being cut; short English labels keep the original width.
        for (const auto& item : items) {
            const bool section = item.kind == Item::Section;
            float need = (isRoot ? 0.028f : 0.0f) +
                TextWidth(item.label, section ? style.subScale : style.itemScale, font::Bold, style);
            if (!item.tag.empty()) need += TextWidth(item.tag, style.tagScale, font::Regular, style) + 0.044f;
            else if (item.kind == Item::Submenu) need += 0.020f;
            style.width = std::min(0.52f, std::max(style.width, need + 2.0f * style.padX + 0.004f));
        }
        const float headerNeed = 0.026f + TextWidth(menu_->Root().Title(), style.titleScale, font::Bold, style) + 0.012f +
            TextWidth(tr("menu.signature", "by Tadikwa"), 0.30f, font::Regular, style);
        style.width = std::min(0.52f, std::max(style.width, headerNeed + 2.0f * style.padX));
        const int top = menu_->ScrollTop(style);
        const int shown = std::min(style.maxVisible, static_cast<int>(items.size()) - top);
        const float left = style.x + style.padX;
        const float right = style.x + style.width - style.padX;
        const float headBottom = style.y + style.headerHeight;
        const float listTop = headBottom + style.subHeight;
        const float footerTop = listTop + shown * style.itemHeight + 0.007f;
        const float panelHeight = footerTop + style.footerHeight - style.y;
        const float valueRight = right - 0.020f;

        DrawList draw;
        draw.reserve(320);
        auto rect = [&](float x, float y, float w, float h, Color color) {
            draw.push_back({DrawCmd::Rect, x, y, w, h, color, {}});
        };
        auto text = [&](std::string label, float x, float centerY, float scale,
                        int face, Color color, Align align = Align::Left) {
            draw.push_back({DrawCmd::Text, x, centerY - scale * style.textHeight * 0.5f,
                            0, 0, color, std::move(label), scale, face, align});
        };

        // The engine backend exposes rectangles and text. Use horizontal strips at the
        // corners, with the X radius adjusted for the SDK's layout aspect ratio.
        auto rounded = [&](float x, float y, float w, float h, float radius, Color color) {
            const int slices = std::max(4, static_cast<int>(radius * 600.0f));
            const float step = radius / slices;
            rect(x, y + radius, w, h - 2.0f * radius, color);
            for (int i = 0; i < slices; ++i) {
                const float distance = 1.0f - (i + 0.5f) / slices;
                const float inset = radius * (1.0f - std::sqrt(1.0f - distance * distance)) / style.aspect;
                rect(x + inset, y + i * step, w - 2.0f * inset, step, color);
                rect(x + inset, y + h - (i + 1) * step, w - 2.0f * inset, step, color);
            }
        };
        auto roundedBorder = [&](float x, float y, float w, float h, float radius, float bx, float by, Color color) {
            const int slices = std::max(4, static_cast<int>(radius * 600.0f));
            const float step = radius / slices;
            rect(x, y + radius, bx, h - 2.0f * radius, color);
            rect(x + w - bx, y + radius, bx, h - 2.0f * radius, color);
            for (int i = 0; i < slices; ++i) {
                const float d0 = 1.0f - (i + 0.5f) / slices;
                const float inset0 = radius * (1.0f - std::sqrt(1.0f - d0 * d0)) / style.aspect;
                const float yt = y + i * step;
                const float yb = y + h - (i + 1) * step;
                if (i == 0) {
                    rect(x + inset0, y, w - 2.0f * inset0, by, color);
                    rect(x + inset0, y + h - by, w - 2.0f * inset0, by, color);
                } else {
                    const float dPrev = 1.0f - (i - 0.5f) / slices;
                    const float insetPrev = radius * (1.0f - std::sqrt(1.0f - dPrev * dPrev)) / style.aspect;
                    const float segW = std::max(bx, (insetPrev - inset0) + bx);
                    rect(x + inset0, yt, segW, step, color);
                    rect(x + w - inset0 - segW, yt, segW, step, color);
                    rect(x + inset0, yb, segW, step, color);
                    rect(x + w - inset0 - segW, yb, segW, step, color);
                }
            }
        };
        constexpr float borderY = 0.0012f;
        const float borderX = borderY / style.aspect;
        rounded(style.x + borderX, style.y + borderY, style.width - 2.0f * borderX,
                panelHeight - 2.0f * borderY, 0.020f - borderY, panel);
        roundedBorder(style.x, style.y, style.width, panelHeight, 0.020f, borderX, borderY, frame);

        const float headerMid = style.y + style.headerHeight * 0.5f;
        constexpr int logoSlices = 24;
        const float logoStep = 0.029f / logoSlices;
        for (int slash = 0; slash < 2; ++slash) {
            for (int i = 0; i < logoSlices; ++i) {
                const float slant = 0.0054f * (1.0f - (i + 0.5f) / logoSlices);
                rect(left + slash * 0.0081f + slant, headerMid - 0.0145f + i * logoStep,
                     0.0046f, logoStep, red);
            }
        }
        text(menu_->Root().Title(), left + 0.026f, headerMid, style.titleScale, font::Bold, white);
        text(tr("menu.signature", "by Tadikwa"), right, headerMid, 0.30f, font::Regular, muted, Align::Right);
        rect(left, headBottom, right - left, borderY, divider);

        const float subMid = (headBottom + listTop) * 0.5f;
        const auto [position, total] = menu_->Position();
        const std::string count = std::to_string(position) + " / " + std::to_string(total);
        const std::string caption = isRoot ? tr("menu.main_caption", "M A I N   M E N U") : menu_->Breadcrumb();
        const float countWidth = TextWidth(count, style.subScale, font::Regular, style);
        text(FitText(caption, right - left - countWidth - 0.014f, style.subScale, font::Bold, style),
             left, subMid, style.subScale, font::Bold, muted);
        text(count, right, subMid, style.subScale, font::Regular, muted, Align::Right);

        const int cursor = menu_->Cursor();
        const Item* active = cursor >= 0 && cursor < static_cast<int>(items.size()) ? &items[cursor] : nullptr;
        const bool hasSelection = active && active->Selectable();
        for (int row = 0; row < shown; ++row) {
            const int index = top + row;
            const Item& item = items[static_cast<std::size_t>(index)];
            const bool selected = hasSelection && index == cursor;
            const float rowY = listTop + row * style.itemHeight;
            const float centerY = rowY + style.itemHeight * 0.5f;
            const float labelX = left + (isRoot ? 0.028f : 0.0f);
            if (selected) {
                const float x = left - 0.006f;
                const float y = rowY + 0.002f;
                const float w = right - x + 0.006f;
                const float h = style.itemHeight - 0.004f;
                constexpr Color base{6, 26, 12, 150};
                rounded(x - 0.0012f, y - 0.0015f, 0.0064f, h + 0.003f, 0.004f, {40, 255, 90, 40});
                rounded(x, y, 0.0036f, h, 0.0025f, accent);
                // Small color increments keep the green fade smooth while staying translucent
                constexpr int bands = 64;
                constexpr float shadeStart = 0.0036f;
                const float shadeWidth = std::max(0.05f, w - shadeStart);
                const float step = shadeWidth / bands;
                for (int i = 0; i < bands; ++i) {
                    const float remaining = 1.0f - static_cast<float>(i) / (bands - 1);
                    const float weight = remaining * remaining;
                    const Color shade{static_cast<std::uint8_t>(base.r + 10 * weight),
                                      static_cast<std::uint8_t>(base.g + 92 * weight),
                                      static_cast<std::uint8_t>(base.b + 32 * weight),
                                      static_cast<std::uint8_t>(92 + 108 * weight)};
                    rect(x + shadeStart + i * step, y, step, h, shade);
                }
            } else if (row == 0 || !hasSelection || index - 1 != cursor) {
                rect(left, rowY, right - left, borderY, divider);
            }

            if (isRoot) {
                DrawRootIcon(draw, index, left + 0.005f, centerY, selected ? accentText : muted, style.aspect);
            }

            float labelRight = right;
            if (item.kind == Item::Submenu) {
                text(">", right, centerY, style.itemScale, font::Regular,
                     selected ? white : muted, Align::Right);
            }
            if (!item.tag.empty()) {
                const bool warm = item.tagColor == kTagActive || item.tagColor == kTagOn;
                const bool danger = item.tagColor == kTagDowned;
                const Color ink = warm ? accentText : danger ? Color{255, 130, 130, 255} : white;
                const std::string tag = FitText(item.tag, style.width * 0.37f, style.tagScale, font::Regular, style);
                const float tagWidth = std::max(0.030f, TextWidth(tag, style.tagScale, font::Regular, style) + 0.014f);
                constexpr float tagHeight = 0.026f;
                const float tagX = valueRight - tagWidth;
                rounded(tagX, centerY - tagHeight * 0.5f, tagWidth, tagHeight, tagHeight * 0.5f, item.tagColor);
                text(tag, tagX + tagWidth * 0.5f, centerY, style.tagScale, font::Regular, ink, Align::Center);
                labelRight = tagX - 0.010f;
            } else if (item.kind == Item::Submenu) {
                labelRight = valueRight;
            }

            const bool section = item.kind == Item::Section;
            const float scale = section ? style.subScale : style.itemScale;
            const int face = selected || section ? font::Bold : font::Regular;
            text(FitText(item.label, labelRight - labelX, scale, face, style), labelX, centerY,
                 scale, face, section || (item.dim && !selected) ? muted : white);
        }

        if (static_cast<int>(items.size()) > shown) {
            const float track = shown * style.itemHeight;
            const float thumb = track * shown / items.size();
            const float thumbY = listTop + track * top / items.size();
            rect(right + 0.007f, listTop, 0.0015f, track, divider);
            rect(right + 0.007f, thumbY, 0.0015f, thumb, accent);
        }

        rect(left, footerTop, right - left, borderY, divider);
        const float footerMid = footerTop + style.footerHeight * 0.5f;
        if (active && !active->hint.empty()) {
            text(FitText(active->hint, right - left, style.hintScale, font::Regular, style),
                 left, footerMid, style.hintScale, font::Regular, muted);
        } else {
            auto keycap = [&](const char* key, float x, float w, Color edge, Color ink) {
                constexpr float h = 0.028f;
                const float y = footerMid - h * 0.5f;
                rounded(x + borderX, y + borderY, w - 2.0f * borderX, h - 2.0f * borderY,
                        0.007f - borderY, {14, 4, 4, 170});
                roundedBorder(x, y, w, h, 0.007f, borderX, borderY, edge);
                text(key, x + w * 0.5f, footerMid, style.hintScale, font::Regular, ink, Align::Center);
            };
            // Keyboard and controller keys side by side: the menu opens from either.
            const auto capWidth = [&](const char* key) { return TextWidth(key, style.hintScale, font::Regular, style) + 0.012f; };
            float backX = left;
            if (hasSelection) {
                const float enterW = capWidth("Enter / A");
                keycap("Enter / A", left, enterW, red, white);
                const std::string verb = active->kind == Item::Submenu ? tr("menu.key.open", "Open") : tr("menu.key.run", "Run");
                const float verbEnd = left + enterW + 0.007f + TextWidth(verb, style.hintScale, font::Regular, style);
                text(verb, left + enterW + 0.007f, footerMid, style.hintScale, font::Regular, muted);
                rect(verbEnd + 0.006f, footerMid - 0.009f, borderX, 0.018f, frame);
                backX = verbEnd + 0.017f;
            }
            const float backW = capWidth("Backspace / B");
            keycap("Backspace / B", backX, backW, red, white);
            text(tr("menu.key.back", "Back"), backX + backW + 0.008f, footerMid, style.hintScale, font::Regular, muted);
        }
        return draw;
    }

    static shvi::ui::DrawList AppearancePrompt(std::size_t slot, const std::string& instruction) {
        using Cmd = shvi::ui::DrawCmd;
        return {
            {Cmd::Rect, 0.032f, 0.055f, 0.41f, 0.112f, {13, 14, 18, 185}, {}},
            {Cmd::Text, 0.046f, 0.070f, 0, 0, {250, 248, 242, 255}, trf("borrow.title", "Borrow appearance for Player {0}", {std::to_string(slot + 2)})},
            {Cmd::Text, 0.046f, 0.100f, 0, 0, {218, 178, 96, 255}, instruction},
            {Cmd::Text, 0.046f, 0.130f, 0, 0, {158, 154, 144, 255}, tr("borrow.keys", "Left/Right or LB/RB: switch NPC | Enter/A: confirm | Backspace/B: cancel")},
            {Cmd::Rect, 0.032f, 0.055f, 0.41f, 0.0024f, {218, 178, 96, 255}, {}}
        };
    }

    static void AppendReticle(shvi::ui::DrawList& out, float sx, float sy, shvi::ui::Color color, const char* label) {
        using Cmd = shvi::ui::DrawCmd;
        constexpr float kArm = 0.0085f;
        constexpr float kThickX = 0.0018f;
        constexpr float kThickY = 0.0032f;
        constexpr float kGap = 0.0040f;
        out.push_back({Cmd::Rect, sx - kGap - kArm, sy - kThickY * 0.5f, kArm, kThickY, color, {}});
        out.push_back({Cmd::Rect, sx + kGap, sy - kThickY * 0.5f, kArm, kThickY, color, {}});
        out.push_back({Cmd::Rect, sx - kThickX * 0.5f, sy - kGap - kArm * 1.6f, kThickX, kArm * 1.6f, color, {}});
        out.push_back({Cmd::Rect, sx - kThickX * 0.5f, sy + kGap, kThickX, kArm * 1.6f, color, {}});
        if (label && *label) {
            out.push_back({Cmd::Text, sx + kGap + kArm + 0.003f, sy - 0.011f, 0, 0, color, label});
        }
    }

    // The target a player's shots go to: four corners in their colour around it, their tag above.
    // `row` > 0 when another player holds the same target: a wider frame, the tag one line up.
    static void AppendTargetMark(shvi::ui::DrawList& out, float sx, float sy, float dist, int row,
                                 shvi::ui::Color color, const std::string& label) {
        using Cmd = shvi::ui::DrawCmd;
        const float d = dist < 2.0f ? 2.0f : dist;
        float halfH = 0.9f / d;
        halfH = halfH < 0.03f ? 0.03f : halfH > 0.2f ? 0.2f : halfH;
        float halfW = halfH * 0.35f < 0.012f ? 0.012f : halfH * 0.35f;
        halfW += 0.006f * static_cast<float>(row);
        halfH += 0.010f * static_cast<float>(row);
        constexpr float kThickX = 0.0018f, kThickY = 0.0032f;
        const float armX = halfW * 0.55f, armY = halfH * 0.3f;
        const float l = sx - halfW, r = sx + halfW, t = sy - halfH, b = sy + halfH;
        out.push_back({Cmd::Rect, l, t, armX, kThickY, color, {}});
        out.push_back({Cmd::Rect, l, t, kThickX, armY, color, {}});
        out.push_back({Cmd::Rect, r - armX, t, armX, kThickY, color, {}});
        out.push_back({Cmd::Rect, r - kThickX, t, kThickX, armY, color, {}});
        out.push_back({Cmd::Rect, l, b - kThickY, armX, kThickY, color, {}});
        out.push_back({Cmd::Rect, l, b - armY, kThickX, armY, color, {}});
        out.push_back({Cmd::Rect, r - armX, b - kThickY, armX, kThickY, color, {}});
        out.push_back({Cmd::Rect, r - kThickX, b - armY, kThickX, armY, color, {}});
        out.push_back({Cmd::Rect, sx - 0.0015f, sy - 0.0027f, 0.003f, 0.0054f, color, {}});
        if (!label.empty()) {
            // Several players on one target: their labels stack above the frames instead of overlapping.
            Cmd text{Cmd::Text, sx, t - 0.026f - 0.028f * static_cast<float>(row), 0, 0, color, label, 0.27f,
                     shvi::ui::font::Bold, shvi::ui::Align::Center};
            out.push_back(std::move(text));
        }
    }

private:
    enum class Icon { Players, Revive, Regroup, Camera, Rules, Options, About };

    void AddRoot(shvi::ui::Page&, Icon icon) { rootIcons_.push_back(icon); }

    static std::string SlotStateText(const Slot& slot) {
        return slot.state == SlotState::Active ? (slot.downed ? tr("slot.downed", "Downed") : tr("slot.active", "Active")) :
            slot.state == SlotState::Creating ? tr("slot.joining", "Joining...") :
            slot.state == SlotState::Removing ? tr("slot.removing", "Removal pending") :
            slot.state == SlotState::Failed ? tr("slot.failed2", "Could not join") : tr("slot.free", "Free");
    }
    static shvi::ui::Color SlotStateColor(const Slot& slot) {
        return slot.state == SlotState::Active ? (slot.downed ? kTagDowned : kTagActive) :
            slot.state == SlotState::Creating ? kTagCreating :
            slot.state == SlotState::Removing ? kTagCreating :
            slot.state == SlotState::Failed ? kTagFailed : kTagMuted;
    }

    void AddPlayerOne(shvi::ui::Page& players, const View& view) {
        auto& sheet = menu_->AddPage(tr("menu.protagonist", "Player 1"));
        players.Submenu(tr("menu.protagonist", "Player 1"), sheet).Tag(view.protagonist, kStatus);
        if (view.protagonistDevices.empty()) {
            sheet.Section(tr("menu.device.no_bridge", "Device assignment requires the co-op input bridge"));
            return;
        }
        auto& devices = menu_->AddPage(tr("menu.controller", "Controller"));
        sheet.Submenu(tr("menu.controller", "Controller"), devices).Tag(view.protagonist, kStatus);
        if (view.protagonist.find(tr("device.disconnected", " - disconnected")) != std::string::npos) {
            sheet.Section(tr("menu.device.reconnect", "Reconnect the controller or choose another device"));
        }
        for (const auto& device : view.protagonistDevices) {
            if (device.available) Button(devices, device.name, {Operation::AssignProtagonist, 0, device.id});
            else devices.Section(device.name);
        }
    }

    void AddPlayer(shvi::ui::Page& players, const View& view, std::size_t index) {
        const auto& slot = view.clones[index];
        const auto name = trf("menu.clone", "Player {0}", {std::to_string(index + 2)});
        auto& sheet = menu_->AddPage(name);
        players.Submenu(name, sheet).Tag(SlotStateText(slot), SlotStateColor(slot));
        switch (slot.state) {
            case SlotState::Empty:
                Button(sheet, tr("slot.join", "Add this player"), {Operation::Create, index})
                    .Hint(tr("slot.join_hint", "Or press START on a free controller"));
                break;
            case SlotState::Failed:
                Button(sheet, tr("slot.retry", "Retry creation"), {Operation::Create, index});
                sheet.Section(tr("slot.failed_note2", "The game did not add this player"));
                break;
            case SlotState::Creating:
                sheet.Section(tr("slot.joining", "Joining..."));
                break;
            case SlotState::Removing:
                sheet.Section(tr("slot.removing", "Removal pending"));
                return;
            case SlotState::Active: {
                if (slot.downed) {
                    Button(sheet, tr("slot.revive", "Revive"), {Operation::Revive, index})
                        .Tag(tr("slot.downed", "Downed"), kTagDowned)
                        .Hint(tr("slot.revive_hint2", "Back on their feet next to Player 1"));
                }
                break;
            }
        }
        auto& devices = menu_->AddPage(tr("menu.controller", "Controller"));
        sheet.Submenu(tr("menu.controller", "Controller"), devices).Tag(slot.assignment, kStatus);
        for (const auto& device : slot.devices) {
            if (device.available) Button(devices, device.name, {Operation::Assign, index, device.id});
            else devices.Section(device.name);
        }
        if (slot.state != SlotState::Active) return;
        auto& weaponPage = menu_->AddPage(tr("menu.weapon", "Weapon"));
        sheet.Submenu(tr("menu.weapon", "Weapon"), weaponPage).Tag(slot.weapon, kStatus);
        Button(weaponPage, tr("menu.weapon.copy", "Copy Player 1 weapons"), {Operation::CopyWeaponsToClone, index})
            .Hint(tr("menu.weapon.copy_hint2", "This player gets the weapons Player 1 carries"));
        Button(weaponPage, tr("menu.weapon.cycle", "Cycle weapon"), {Operation::CycleCloneWeapon, index})
            .Hint(tr("menu.weapon.cycle_hint", "Switch to next weapon (in-game: Tab, LB, or L1)"));
        for (const auto& w : slot.weapons) Button(weaponPage, w.name, {Operation::SetCloneWeapon, index, -1, w.hash});
        auto& skinPage = menu_->AddPage(tr("menu.characters.page", "Story Characters [Beta]"));
        sheet.Submenu(tr("menu.character", "Character"), skinPage)
            .Tag(slot.character, kStatus)
            .Hint(tr("menu.characters.hint", "Available characters depend on your current story progress (Beta)"));
        skinPage.Section(tr("menu.characters.progress", "Available characters depend on your story progress"));
        skinPage.Section(tr("menu.characters.textures", "Some characters may lack textures in early chapters"));
        for (const auto& ch : slot.characters) {
            Button(skinPage, ch.name, {Operation::SetCloneCharacter, index, -1, ch.hash})
                .Hint(tr("menu.characters.item_hint2", "This player becomes this story character"));
        }
        Button(sheet, tr("slot.leave", "Remove this player"), {Operation::Remove, index})
            .Hint(tr("slot.leave_hint", "The character leaves the game; START brings it back"));
    }

    void AddAdvanced(shvi::ui::Page& advanced, const View& view, std::vector<int> prefix) {
        advanced.Section(tr("menu.advanced.note", "Test tools: they can make the game unstable"));
        auto& appearance = menu_->AddPage(tr("menu.borrow.page", "Appearance borrowing [Beta]"));
        advanced.Submenu(tr("menu.borrow", "Appearance borrowing"), appearance)
            .Tag(view.borrowingEnabled ? tr("common.beta", "Beta") : tr("common.off", "Off"), view.borrowingEnabled ? kTagDowned : kTagMuted)
            .Hint(tr("menu.borrow.hint2", "Give a player the look of a passer-by (vehicle and AI bugs possible)"));
        appearance.Section(tr("menu.borrow.warning2", "WARNING: may cause vehicle and AI bugs"));
        Button(appearance, view.borrowingEnabled ? tr("menu.borrow.disable", "Disable borrowing") : tr("menu.borrow.enable", "Enable borrowing"),
            {Operation::ToggleAppearance});
        if (view.borrowingEnabled) {
            for (std::size_t index = 0; index < view.clones.size(); ++index) {
                if (view.clones[index].state != SlotState::Active) continue;
                const auto name = trf("menu.clone", "Player {0}", {std::to_string(index + 2)});
                auto& page = menu_->AddPage(name);
                appearance.Submenu(name, page).Tag(view.clones[index].character, kStatus);
                Button(page, tr("menu.npc.pick", "Pick nearby NPC (highlighted)"), {Operation::BorrowNearby, index})
                    .Hint(tr("menu.npc.pick_hint", "Highlights NPCs on screen: Left/Right cycles, Enter/A confirms"));
                Button(page, tr("menu.npc.nearest", "Take nearest NPC now"), {Operation::BorrowQuickNearest, index})
                    .Hint(tr("menu.npc.nearest_hint2", "This player takes the look of the closest passer-by"));
                if (view.aimAvailable) {
                    Button(page, tr("menu.npc.aim", "Aim at NPC"), {Operation::BorrowAimed, index})
                        .Hint(tr("menu.npc.aim_hint2", "Aim with Player 1, then confirm with Enter or A"));
                }
            }
            appearance.Section(tr("menu.borrow.keys", "Enter / A confirms. Backspace / B cancels."));
            appearance.Section(tr("menu.borrow.mission", "Story mission characters are never taken"));
        }

        auto& testing = menu_->AddPage(tr("menu.testing.page", "Direct control"));
        prefix.push_back(static_cast<int>(advanced.Items().size()));
        testingPath_ = std::move(prefix);
        advanced.Submenu(tr("menu.testing.page", "Direct control"), testing).Tag(view.testingAvailable ? view.testingTarget : "", kStatus);
        testing.Section(tr("menu.testing.note", "Live control: move characters while this page stays open (D-Pad navigates)"));
        if (view.testingAvailable) {
            Button(testing, tr("menu.testing.control_p1", "Control Player 1"), {Operation::SetTestingTarget, 0})
                .Tag(view.testingTargetIndex == 0 ? tr("slot.active", "Active") : "", view.testingTargetIndex == 0 ? kTagActive : kTagMuted);
            for (std::size_t idx = 0; idx < view.clones.size(); ++idx) {
                if (view.clones[idx].state != SlotState::Active) continue;
                Button(testing, trf("menu.testing.control_clone", "Control Player {0}", {std::to_string(idx + 2)}), {Operation::SetTestingTarget, idx + 1})
                    .Tag(view.testingTargetIndex == idx + 1 ? tr("slot.active", "Active") : "", view.testingTargetIndex == idx + 1 ? kTagActive : kTagMuted);
            }
            Button(testing, tr("menu.testing.cycle", "Cycle next character"), {Operation::Transfer})
                .Tag(view.testingTarget, kStatus)
                .Hint(tr("menu.testing.cycle_hint", "Stays in menu so you can pick the character you want"));
        } else if (view.testingEnabled) {
            testing.Section(view.hasClones ? tr("menu.testing.needs_device2", "Give Player 1 a controller first")
                                           : tr("menu.testing.needs_player", "Add a second player first"));
        } else {
            testing.Section(tr("menu.testing.dev_only", "Available in development and Demo mode"));
        }
    }

    void DrawRootIcon(shvi::ui::DrawList& draw, int index, float x, float centerY,
                      shvi::ui::Color color, float aspect) const {
        // Monochrome icons, drawn as horizontal runs to use the existing backend.
        static constexpr const char* icons[][10] = {
            { "..##..##..", ".#..##..#.", ".#..##..#.", "..##..##..", "..........", ".####.###.", "#....#...#", "#....#...#", "#....#...#", ".........." }, // Players
            { "...####...", "...#..#...", "...#..#...", "####..####", "#........#", "#........#", "####..####", "...#..#...", "...#..#...", "...####..." }, // Revive
            { ".......##.", "......#..#", ".....#...#", "....#...#.", "...#.#.#..", "..#.#.#...", ".#...#....", "#...#.....", "#..#......", ".##......." }, // Regroup
            { "..........", "...####...", "###....###", "#........#", "#...##...#", "#..#..#..#", "#..#..#..#", "#...##...#", "##########", ".........." }, // Camera
            { "##########", "#........#", "#..####..#", "#..#..#..#", "#..####..#", "#........#", ".#......#.", "..#....#..", "...#..#...", "....##...." }, // Rules
            { "....##....", ".#.####.#.", "..##..##..", ".##....##.", "###....###", "###....###", ".##....##.", "..##..##..", ".#.####.#.", "....##...." }, // Options
            { "...####...", "..#....#..", ".#..##..#.", "#........#", "#...##...#", "#...##...#", "#...##...#", ".#..##..#.", "..#....#..", "...####..." }, // About
        };
        if (index < 0 || static_cast<std::size_t>(index) >= rootIcons_.size()) return;
        constexpr float pixelY = 0.0022f;
        const float pixelX = pixelY / aspect;
        const auto& icon = icons[static_cast<int>(rootIcons_[static_cast<std::size_t>(index)])];
        for (int row = 0; row < 10; ++row) {
            int column = 0;
            while (column < 10) {
                if (icon[row][column] != '#') {
                    ++column;
                    continue;
                }
                const int start = column;
                while (column < 10 && icon[row][column] == '#') ++column;
                draw.push_back({shvi::ui::DrawCmd::Rect, x + start * pixelX,
                                centerY + (row - 5) * pixelY, (column - start) * pixelX, pixelY, color, {}});
            }
        }
    }

    shvi::ui::Page& Button(shvi::ui::Page& page, const std::string& name, Command command) {
        return page.Button(name, [this, command] { command_ = command; });
    }

    static constexpr shvi::ui::Color kStatus{16, 26, 20, 240};
    static constexpr shvi::ui::Color kTagActive{12, 70, 30, 242};
    static constexpr shvi::ui::Color kTagDowned{96, 14, 18, 242};
    static constexpr shvi::ui::Color kTagCreating{12, 70, 30, 242};
    static constexpr shvi::ui::Color kTagFailed{96, 14, 18, 242};
    static constexpr shvi::ui::Color kTagOn{10, 58, 26, 240};
    static constexpr shvi::ui::Color kTagMuted{22, 28, 24, 238};
    std::vector<int> testingPath_;
    std::vector<Icon> rootIcons_;
    std::optional<View> view_;
    std::unique_ptr<shvi::ui::Menu> menu_;
    std::optional<Command> command_;
};

} // namespace coop_menu
