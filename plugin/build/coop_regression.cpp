#include "../story_probe.cpp"

bool test_input_page();
bool test_remote_page();

static void test_driver_stability();

namespace {
std::uint64_t hash;
std::vector<std::uint64_t> args;
std::uint64_t result[2];
std::uint64_t occupants[4];
int passengers = 3;
int unavailableSeat = -2;

std::vector<Ref> skinCandidates;

int list_mock_peds(std::uint32_t kind, Ref* out, int max) {
    if (kind != SHVI_ENTITY_PED) std::abort();
    if (!out) return static_cast<int>(skinCandidates.size());
    const int count = std::min(max, static_cast<int>(skinCandidates.size()));
    std::copy_n(skinCandidates.begin(), count, out);
    return count;
}

void native_init(std::uint64_t next) {
    hash = next;
    args.clear();
}
void native_push(std::uint64_t argument) {
    args.push_back(argument);
}
std::uint64_t* native_call() {
    result[0] = result[1] = 0;
    if (hash == shvi_engine_hash("DOES_ENTITY_EXIST")) result[0] = args.at(0) != 0;
    else if (hash == shvi_engine_hash("GET_ENTITY_COORDS")) {
        const Vec3 position{static_cast<float>(args.at(1)), 0, 0};
        std::memcpy(result, &position, sizeof(position));
    }
    else if (hash == shvi_engine_hash("GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS")) result[0] = passengers;
    else if (hash == shvi_engine_hash("GET_PED_IN_VEHICLE_SEAT")) {
        result[0] = occupants[static_cast<int>(args.at(2)) + 1];
    } else if (hash == shvi_engine_hash("IS_VEHICLE_SEAT_FREE")) {
        const int seat = static_cast<int>(args.at(2));
        result[0] = !occupants[seat + 1] && seat != unavailableSeat;
    } else {
        std::abort();
    }
    return result;
}

int driveStocks[2]{}, driveShots = 0, driveWrites = 0, driveReloads = 0;
bool driveProbePending = false, debitInRay = false;
Ref driveBlocker{}, drivingShooter{};

std::uint64_t* driver_ammo_native_call() {
    result[0] = result[1] = 0;
    if (hash == shvi_engine_hash("GET_PED_AMMO_TYPE_FROM_WEAPON")) {
        result[0] = 51;
    } else if (hash == shvi_engine_hash("GET_PED_AMMO_BY_TYPE")) {
        result[0] = driveStocks[args.at(0) - 2];
    } else if (hash == shvi_engine_hash("SET_PED_AMMO_BY_TYPE")) {
        ++driveWrites;
        driveStocks[args.at(0) - 2] = static_cast<int>(args.at(3));
    } else if (hash == shvi_engine_hash("MAKE_PED_RELOAD")) {
        ++driveReloads;
    } else if (hash == shvi_engine_hash("START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE")) {
        result[0] = 1;
    } else if (hash == shvi_engine_hash("GET_SHAPE_TEST_RESULT")) {
        result[0] = driveProbePending ? 1 : 2;
        if (valid(driveBlocker)) {
            *reinterpret_cast<std::uint64_t*>(args.at(1)) = 1;
            std::memcpy(reinterpret_cast<void*>(args.at(4)), &driveBlocker, sizeof(Ref));
        }
    } else if (hash == shvi_engine_hash("SHOOT_SINGLE_BULLET_BETWEEN_COORDS_IGNORE_ENTITY")) {
        ++driveShots;
        drivingShooter = {args.at(7), args.at(8)};
        if (debitInRay) --driveStocks[drivingShooter.lo - 2];
    } else {
        return native_call();
    }
    return result;
}

void expect(bool condition, const char* failure) {
    if (condition) return;
    std::fprintf(stderr, "%s\n", failure);
    std::exit(1);
}
}

// Adapted from 4PlayersCoop v2.1.0 vehicle speed and task-pressure tests (vyksav, 07e2114).
static void test_driver_stability() {
    expect(!refresh_driver_task(34, 34, 1000, 1549) && refresh_driver_task(34, 34, 1000, 1550) &&
           refresh_driver_task(34, 24, 1000, 1001), "Renew stable commands less often and apply pedal changes immediately.");
    expect(released_throttle(34, 9) && released_throttle(9, 1) && !released_throttle(34, 24) &&
           !released_throttle(34, 34), "Only a lower throttle or coasting resets steering.");
    expect(step_vehicle_steer(-0.4f, 0.0f, .016f, true) == 0.0f &&
           step_vehicle_steer(0.4f, 0.0f, .016f, true) == 0.0f &&
           step_vehicle_steer(0.0f, -0.68f, .016f, true) ==
               step_vehicle_steer(0.0f, -0.68f, .016f, false),
           "Center stale steering but keep an intentional steering request.");
    CloneSlot driver{};
    const Vec3 nose{0, 1, 0};
    observe_driver_speed(driver, {0, 0, 0}, nose, 1000);
    expect(!driver.lastForwardSpeed, "The first position is not a speed sample.");
    observe_driver_speed(driver, {0, 2, 0}, nose, 1040);
    observe_driver_speed(driver, {0, 2, 0}, nose, 1060);
    expect(driver.lastForwardSpeed == 50.0f, "Repeated physics samples must not authorize reverse.");
    observe_driver_speed(driver, {0, 2, 0}, nose, 1160);
    expect(driver.lastForwardSpeed == 0.0f, "A stationary interval permits reverse.");
    observe_driver_speed(driver, {0, 1, 0}, nose, 1200);
    expect(driver.lastForwardSpeed == -25.0f, "Reverse is a signed speed.");
    observe_driver_speed(driver, {0, 1, 0}, nose, 1700);
    expect(!driver.lastForwardSpeed, "A stale sample cannot authorize reverse.");
}

int main() {
    test_driver_stability();
    {
        DriverOrbit orbit;
        const Ref driver{3, 1}, vehicle{4, 1};
        const auto first = orbit.update(driver, vehicle, 0.25f, .5f, 0, false, .1f);
        const auto rear = orbit.update(driver, vehicle, 0.25f, 0, 0, true, .1f);
        const auto normal = orbit.update(driver, vehicle, 0.25f, 0, 0, false, .1f);
        expect(std::fabs(first.z - .12f) < .001f && std::fabs(normal.z - first.z) < .001f &&
               std::fabs(angle_diff_rad(rear.z, normal.z) - kPi) < .001f,
               "Stick orbits the car and rear view is temporary.");
        const auto transfer = orbit.update(Ref{3, 2}, vehicle, 0.25f, 0, 0, false, .1f);
        expect(std::fabs(transfer.z - .25f) < .001f, "A new driver must not inherit the previous orbit.");
    }
    {
        std::uint64_t since = 0;
        expect(coop_health::revive_step(since, false, 1000) == 0 && since == 0, "nobody beside a downed player: no revive");
        expect(coop_health::revive_step(since, true, 1000) == 0 && coop_health::revive_step(since, true, 2500) == 50,
               "standing beside a downed player fills the revive over three seconds");
        expect(coop_health::revive_step(since, false, 2600) == 0 && coop_health::revive_step(since, true, 2700) == 0,
               "stepping away starts the revive again");
        expect(coop_health::revive_step(since, true, 5700) == 100, "three seconds beside them revives");
    }
    expect(jump_still_running(200, false) && jump_still_running(1200, true),
        "Movement must wait for the take-off and for as long as the clone is in the air or climbing.");
    expect(!jump_still_running(400, false) && !jump_still_running(2000, true),
        "Movement must resume after landing, and after two seconds at most.");
    {
        namespace M = coop_aim;
        // camera looking +Y: forward (0, 1), right (1, 0)
        float yaw = 0.0f;
        expect(!M::steer(yaw, 0.2f, 0.1f, 0, 1, 1, 0, 0.016f) && yaw == 0.0f, "a resting stick keeps the aim");
        for (int i = 0; i < 60; ++i) M::steer(yaw, 1.0f, 0.0f, 0, 1, 1, 0, 0.016f);
        float dx = 0, dy = 0, dz = 0;
        M::direction({yaw, 0.0f}, dx, dy, dz);
        expect(dx > 0.99f && std::fabs(dy) < 0.05f, "stick right aims toward the right of the screen");
        yaw = 0.0f;
        M::steer(yaw, 1.0f, 0.0f, 0, -1, -1, 0, 0.016f);
        expect(yaw > 0.0f && yaw < 0.25f, "camera facing the player: stick right still turns toward screen right, gradually");
        const M::State up = M::toward(0, 0, 0, 0, 10, 10);
        expect(std::fabs(up.yaw) < 1e-4f && std::fabs(up.pitch - M::kPi / 4) < 1e-4f, "toward a target up a roof");
        const M::State half = M::blend({M::kPi - 0.1f, 0.0f}, {-M::kPi + 0.1f, 0.4f}, 0.5f);
        expect(std::fabs(std::fabs(half.yaw) - M::kPi) < 1e-3f && std::fabs(half.pitch - 0.2f) < 1e-4f,
               "the assist blend takes the short way round");
        float k = 0.0f;
        for (int i = 0; i < 10; ++i) k = M::settle(k, true, M::tuning(M::Mode::Assisted).rate, 0.016f);
        expect(k > 0.9f && M::settle(k, false, 7.0f, 1.0f) == 0.0f, "the assist settles in a fraction of a second");
        expect(M::tuning(M::Mode::Free).coneRad == 0.0f && M::tuning(M::Mode::Free).correctRad == 0.0f &&
               M::tuning(M::Mode::Auto).coneRad > M::tuning(M::Mode::Assisted).coneRad, "three aim modes");
        expect(M::next(M::Mode::Auto) == M::Mode::Assisted && M::next(M::Mode::Assisted) == M::Mode::Free &&
               M::next(M::Mode::Free) == M::Mode::Auto, "the menu cycles the three modes");
        coop_rules::Rules r;
        expect(r.aimMode == M::Mode::Auto, "automatic aim by default");
        r.aimMode = M::Mode::Free;
        const auto back = coop_rules::parse(coop_rules::serialize(r));
        expect(back.aimMode == M::Mode::Free && back == r, "the aim mode is saved");
        expect(coop_rules::parse("aim_assist = off\n").aimMode == M::Mode::Free &&
               coop_rules::parse("aim_assist = light\n").aimMode == M::Mode::Assisted &&
               coop_rules::parse("aim_assist = strong\n").aimMode == M::Mode::Auto, "0.6.0 rules files still read");

        // A flick switches once per push; the stick must come back to the centre first.
        bool armed = true;
        expect(!M::flicked(armed, 0.5f, 0.0f), "half a push is not a flick");
        expect(M::flicked(armed, 0.9f, 0.0f) && !M::flicked(armed, 1.0f, 0.0f), "one flick, one switch");
        expect(!M::flicked(armed, 0.1f, 0.0f) && M::flicked(armed, -0.9f, 0.0f), "back to the centre, flick again");

        // Hostiles around the current target, in camera axes (x right, y away from the camera).
        const float ox[] = {0.0f, 6.0f, -4.0f, 3.0f, 0.3f};
        const float oy[] = {0.0f, 0.5f, 0.0f, 9.0f, 0.2f};
        expect(M::pick_switch(ox, oy, 5, 1.0f, 0.0f) == 1, "flick right takes the hostile to the right");
        expect(M::pick_switch(ox, oy, 5, -1.0f, 0.0f) == 2, "flick left takes the hostile to the left");
        expect(M::pick_switch(ox, oy, 5, 0.0f, 1.0f) == 3, "flick up takes the one further away");
        expect(M::pick_switch(ox, oy, 5, 0.0f, -1.0f) == -1, "nobody that way: keep the target");

        // Auto: a hostile in sight beats a closer one behind a wall; one shooting at me beats a passive one.
        expect(M::acquire_score(0.2f, 20.0f, false, true) < M::acquire_score(0.1f, 8.0f, false, false), "in sight first");
        expect(M::acquire_score(0.3f, 15.0f, true, true) < M::acquire_score(0.2f, 12.0f, false, true), "threat first");
        expect(M::acquire_score(0.05f, 20.0f, false, true) < M::acquire_score(0.6f, 20.0f, false, true), "where I point");
        expect(M::acquire_score(M::kPi, 5.0f, true, true) < M::acquire_score(0.0f, 40.0f, false, true),
               "a close threat behind before a far one ahead");
        expect(M::acquire_score(0.8f, 20.0f, false, true) < M::acquire_score(0.3f, 10.0f, false, true, true),
               "a standing hostile before a downed one");
        expect(M::acquire_score(0.3f, 12.0f, false, true) < M::acquire_score(0.1f, 10.0f, false, true, false, 1),
               "two hostiles alike: the one nobody holds");
        expect(M::acquire_score(0.0f, 10.0f, false, true, false, 1) < M::acquire_score(0.6f, 20.0f, false, true),
               "the one a teammate holds when the other is far off");

        // Assisted: a near miss lands on the hostile, a wide miss does not.
        const M::Tuning at = M::tuning(M::Mode::Assisted);
        expect(M::corrects({0.0f, 0.0f}, {0.05f, 0.0f}, 20.0f, at), "3 degrees off at 20 m: corrected");
        expect(!M::corrects({0.0f, 0.0f}, {0.2f, 0.0f}, 20.0f, at), "11 degrees off at 20 m: a miss");
        expect(M::corrects({0.0f, 0.0f}, {0.15f, 0.0f}, 3.0f, at), "half a metre off up close: corrected");
        expect(!M::corrects({0.0f, 0.0f}, {0.01f, 0.0f}, 20.0f, M::tuning(M::Mode::Free)), "free aim is never corrected");

        // A teammate standing in the line of fire, or beside it.
        expect(M::near_segment(0, 0, 1, 0, 20, 1, 0.3f, 10, 1, 0.65f), "teammate in the line");
        expect(!M::near_segment(0, 0, 1, 0, 20, 1, 1.5f, 10, 1, 0.65f), "teammate beside the line");
        expect(!M::near_segment(0, 0, 1, 0, 20, 1, 0.0f, 22, 1, 0.65f), "teammate behind the target");
    }
    {
        namespace T = coop_tracking;
        // Own camera in a vehicle: turns with it across +-180 degrees, returns behind it only when the stick rests on the move.
        expect(std::fabs(T::ride_yaw(1.0f, 3.1f, -3.1f, 0.0f, 10.0f, 0.016f) - 1.0831853f) < 1e-3f, "view turns with the car");
        expect(std::fabs(T::ride_yaw(1.0f, 0.5f, 0.5f, 9.0f, 0.0f, 0.016f) - 1.0f) < 1e-4f, "parked: the view stays");
        float rideYaw = 3.0f;
        for (int i = 0; i < 300; ++i) rideYaw = T::ride_yaw(rideYaw, -3.0f, -3.0f, 2.0f, 10.0f, 0.016f);
        expect(std::fabs(rideYaw + 3.0f) < 0.01f, "driving: the view returns behind the car");
        const auto ahead = T::edge_marker(0.0f, 10.0f), behind = T::edge_marker(0.0f, -10.0f);
        const auto right = T::edge_marker(10.0f, 0.0f), behindLeft = T::edge_marker(-3.0f, -10.0f);
        expect(ahead.y < 0.1f && std::fabs(ahead.x - 0.5f) < 1e-3f, "a player ahead gets an arrow at the top");
        expect(behind.y > 0.9f && std::fabs(behind.x - 0.5f) < 1e-3f, "a player behind gets an arrow at the bottom");
        expect(right.x > 0.9f && std::fabs(right.y - 0.5f) < 1e-3f, "a player on the right gets an arrow on the right");
        expect(behindLeft.y > 0.9f && behindLeft.x < 0.5f, "behind and left stays bottom left, not mirrored");
        T::WalkWatch watch;
        expect(!watch.stuck(0, 0, true, 1000) && !watch.stuck(0.1f, 0, true, 2100), "walk watch waits");
        expect(watch.stuck(0.1f, 0, true, 2200) && !watch.stuck(0.1f, 0, true, 5300) && watch.stuck(0.1f, 0, true, 5400),
               "stuck once, then again 3.2 s later");
        expect(!watch.stuck(1.0f, 0, true, 9000) && !watch.stuck(1.0f, 0, false, 10100) && !watch.stuck(1.0f, 0, true, 10300),
               "moving or letting go starts over");
        expect(T::distance_text(42.4f) == "42 m" && T::distance_text(1234.0f) == "1.2 km" &&
               T::distance_text(-1.0f) == "0 m", "distance text");
        const Vec3 center{0, 0, 0, 0};
        const std::vector<Vec3> close{{1, 0, 0, 0}, {-1, 0, 0, 0}}, wide{{20, 0, 0, 0}, {-20, 0, 0, 0}};
        const float nearD = T::frame_distance(close, center, 0.0f, 0.4f, 55.0f, T::kAspect, 0.8f);
        const float farD = T::frame_distance(wide, center, 0.0f, 0.4f, 55.0f, T::kAspect, 0.8f);
        expect(farD > nearD * 10.0f && farD > 20.0f, "framing backs away as the players spread");
        // a point at the computed distance projects exactly on the margin
        const float tanH = std::tan(55.0f * 0.5f * 3.14159265f / 180.0f) * 0.8f * T::kAspect;
        expect(std::fabs(20.0f / farD - tanH) < 1e-3f, "framing puts the outermost player on the margin");
        const auto tall = T::edge_marker(0.0f, -10.0f, 0.07f, 1.0f, 2.0f);
        expect(std::fabs(tall.y - 1.93f) < 1e-3f && std::fabs(tall.x - 0.5f) < 1e-3f, "a split view's arrow on its own bottom edge");
    }
    {
        namespace H = view_hud;
        const auto cam = H::from_rotation({0, 0, 0, 0}, {0, 0, 0, 0}, 60.0f);  // looking north (+y)
        float x = 0, y = 0;
        const float t = std::tan(30.0f * 3.14159265f / 180.0f);
        expect(cam.ok && H::project(cam, {0, 10, 0, 0}, x, y) && std::fabs(x - 0.5f) < 1e-4f && std::fabs(y - 0.5f) < 1e-4f,
               "a point ahead projects at the centre");
        expect(H::project(cam, {10 * t * H::kFrameAspect, 10, 10 * t, 0}, x, y) && std::fabs(x - 1) < 1e-3f && std::fabs(y) < 1e-3f,
               "the vertical fov and the 16:9 frame reach the top right corner");
        expect(!H::project(cam, {0, -10, 0, 0}, x, y), "a point behind the camera is not projected");
        const auto west = H::from_rotation({0, 0, 0, 0}, {0, 0, 1.5707963f, 0}, 60.0f);  // radians, as the title
        expect(H::project(west, {-10, 0, 0, 0}, x, y) && std::fabs(x - 0.5f) < 1e-4f, "heading 90 looks west, as the title");
        // Side by side, centre band: the second player's picture is the right half, 1 x 2 HUD units.
        const auto sbs = H::region(2, false, 1);
        float px = 0, py = 0;
        expect(sbs.shown(0.5f, 0.5f, px, py) && std::fabs(px - 0.5f) < 1e-4f, "the frame's centre is the picture's");
        expect(!sbs.shown(0.2f, 0.5f, px, py), "the frame's left quarter is cut off");
        shvi::ui::DrawList in, out;
        in.push_back({shvi::ui::DrawCmd::Rect, sbs.w, sbs.h, 0, 0, {}, {}});
        H::place(out, in, sbs);
        expect(std::fabs(sbs.w - 1) < 1e-4f && std::fabs(sbs.h - 2) < 1e-4f && std::fabs(out[0].x - 1) < 1e-4f &&
               std::fabs(out[0].y - 1) < 1e-4f, "the picture's far corner is the window's");
        const auto tb = H::region(1, false, 0), whole = H::region(2, true, 1), viewer = H::region(0, false, 1);
        expect(std::fabs(tb.w - 2) < 1e-4f && std::fabs(tb.h - 1) < 1e-4f && tb.y == 0, "top and bottom: P1 on top, 2 x 1");
        expect(std::fabs(whole.w - 1) < 1e-4f && std::fabs(whole.h - 1) < 1e-4f && whole.x == 0.5f, "whole views keep 16:9");
        expect(viewer.w == 1 && viewer.h == 1 && viewer.x == 0 && viewer.sx == 1, "one view per output: the frame itself");
        shvi::ui::DrawList hud;
        hud.push_back({shvi::ui::DrawCmd::Rect, 0.5f, 0.25f, 0.1f, 0.02f, {12, 14, 18, 195}, {}});
        hud.push_back({shvi::ui::DrawCmd::Text, 0.5f, 0.3f, 0, 0, {95, 245, 130, 245}, "P2\nx", 0.24f, 1, shvi::ui::Align::Center});
        expect(H::serialize(hud) == "R 0.5000 0.2500 0.1000 0.0200 0c0e12c3\nT 0.5000 0.3000 0.2400 1 1 5ff582f5 P2 x\n",
               "the remote HUD's lines");
    }
    {
        namespace I = twinport_i18n;
        expect(I::match_locale("fr-FR") == "fr" && I::match_locale("pt_PT") == "pt-BR" &&
               I::match_locale("zh-Hans-CN") == "zh-CN" && I::match_locale("zh-TW").empty() &&
               I::match_locale("ES-mx") == "es" && I::match_locale("ja-JP").empty() && I::match_locale("auto").empty(),
               "locale tags map to the eight supported languages, traditional Chinese falls back to English");
        expect(I::resolve("auto", "de-DE", "fr-FR") == "de" && I::resolve("", "", "ru-RU") == "ru" &&
               I::resolve("it", "de-DE", "fr-FR") == "it" && I::resolve("auto", "ja-JP", "ko-KR") == "en",
               "language: launcher choice, then the game's language, then Windows, then English");
        const auto table = I::parse("\xEF\xBB\xBF# comment\r\nmenu.camera = Cam\xC3\xA9ra\r\n bad line\nhud.x = a\\nb\nempty =\n");
        expect(table.size() == 2 && table.at("menu.camera") == "Cam\xC3\xA9ra" && table.at("hud.x") == "a\nb",
               "translation files: BOM, comments, CRLF, escapes, empty values ignored");
        expect(I::parse("slot.x = \" - disconnected\"\n").at("slot.x") == " - disconnected",
               "translation files: quotes keep leading and trailing spaces");
        expect(I::format("{0} is far away: {1}", {"P2", "90 m"}) == "P2 is far away: 90 m" &&
               I::format("{1} {0} {2}", {"a", "b"}) == "b a {2}", "placeholders follow the translation's order");
        I::Catalog catalog;
        catalog.load("fr", "menu.camera = Cam\xC3\xA9ra\n");
        expect(catalog.get("menu.camera", "Camera") == "Cam\xC3\xA9ra" && catalog.get("menu.other", "Other") == "Other",
               "a missing translation shows the English text");
        catalog.get("menu.other", "Other");
        const auto missing = catalog.take_missing();
        expect(missing.size() == 1 && missing.count("menu.other") && catalog.take_missing().empty(),
               "each missing translation is reported once");
        const int generation = catalog.generation();
        catalog.load("en", "menu.camera = ignored\n");
        catalog.get("menu.other", "Other");
        expect(catalog.generation() != generation && catalog.size() == 0 && catalog.take_missing().empty(),
               "English uses the texts in the code and reports nothing missing");
    }
    expect(test_input_page(), "The plugin must use a supported, coherent host input page and update its route.");
    expect(test_remote_page(), "A remote pad must stay plugged in while the host writes, and leave once silent.");
    const auto pad = host_gamepad({0x0000800100ff1020, 0x7fff0000});
    expect(pad.wButtons == (kXInputLeftThumb | kXInputY) &&
        pad.bLeftTrigger == 255 && pad.sThumbLX == -32767 && pad.sThumbRY == 32767,
        "The plugin must decode the host's normalized controller frame.");
    {
        std::array<ClonePreferences, kMaxClones> prefs{};
        std::array<bool, kMaxClones> busy{};
        expect(drop_in_slot(prefs, busy, InputDevice::Pad1) == 0, "Start on a free pad must fill the first slot.");
        busy[0] = true;
        expect(drop_in_slot(prefs, busy, InputDevice::Pad2) == 1, "A third player must take the next slot.");
        prefs[2] = {InputDevice::Pad3, false};
        expect(drop_in_slot(prefs, busy, InputDevice::Pad3) == 2, "A pad set for a slot must join that slot.");
        busy[1] = true;
        expect(drop_in_slot(prefs, busy, InputDevice::Pad2) == kMaxClones,
            "Slot 3 is kept for its own pad, so a fourth pad finds no room.");
        busy[2] = true;
        expect(drop_in_slot(prefs, busy, InputDevice::Pad3) == kMaxClones, "A pad already playing must not join twice.");
    }
    XInputState gameplayPads[4]{};
    const bool gameplayConnected[4]{true, true, false, false};
    const WinMmPadInfo legacyPads[kMaxWinMmPads]{};
    constexpr auto count = static_cast<std::size_t>(InputDevice::Count);
    bool jump[count]{}, vehicle[count]{}, weapon[count]{}, interact[count]{};
    const auto playerTwo = [&] {
        return read_device_input(InputDevice::Pad1, gameplayPads, gameplayConnected, legacyPads, jump, vehicle, weapon, interact);
    };
    gameplayPads[0].Gamepad = host_gamepad({0x7fff7fff00000010, 0});
    const auto idle = playerTwo();
    expect(idle.moveRight == 0 && idle.moveFwd == 0 && !idle.jumpPressed,
        "The first controller must not move or jump with the second player.");
    gameplayPads[1].Gamepad = host_gamepad({0x7fff800100000004, 0});
    const auto northwest = playerTwo();
    expect(northwest.moveRight < -0.99f && northwest.moveFwd > 0.99f && northwest.sprint,
        "Player two must receive left, forward and the Xbox A sprint command.");
    gameplayPads[1].Gamepad = host_gamepad({0x80017fffffff0438, 0});
    const auto southeast = playerTwo();
    expect(southeast.moveRight > 0.99f && southeast.moveFwd < -0.99f && southeast.aim && southeast.fire &&
        southeast.jumpPressed && southeast.vehTogglePressed && southeast.interactPressed && southeast.weaponCyclePressed,
        "Player two must receive right, back, both triggers and the Xbox B/X/Y/LB commands.");
    const auto held = playerTwo();
    expect(!held.jumpPressed && !held.vehTogglePressed && !held.interactPressed && !held.weaponCyclePressed,
        "Holding a context button must not reissue its action on every tick.");
    gameplayPads[0].Gamepad.wButtons = kXInputRightShoulder | kXInputDpadLeft;
    GamepadMenuPoller standardMenu;
    expect(!standardMenu.poll(gameplayPads, gameplayConnected, legacyPads, 10).toggleMenu,
        "RB+D-Pad Left belongs to Kerosene and must never open co-op.");
    gameplayPads[0].Gamepad.wButtons = kXInputLeftThumb | kXInputRightThumb;
    expect(!standardMenu.poll(gameplayPads, gameplayConnected, legacyPads, 20).toggleMenu,
        "L3+R3 shows the game's stamina gauge and must not open co-op.");
    gameplayPads[0].Gamepad.wButtons = kXInputRightShoulder | kXInputDpadRight;
    expect(standardMenu.poll(gameplayPads, gameplayConnected, legacyPads, 30).toggleMenu,
        "RB+D-Pad Right must open co-op.");
    for (std::size_t slot = 0; slot < kControllerSlots.size(); ++slot) {
        expect(input_preference_device(input_preference_value(kControllerSlots[slot], false)) == kControllerSlots[slot],
            "Saved controller numbers must round-trip in physical host order.");
    }
    expect(input_preference_value(InputDevice::None, true) != input_preference_value(InputDevice::None, false),
        "Automatic and unassigned must remain distinct in the profile.");
    {
        // The launcher writes this file: player 1 on controller 2, player 2 (clone 1) on controller 1.
        const auto dir = std::filesystem::temp_directory_path() / ("coop-input-test-" + std::to_string(_getpid()));
        std::filesystem::create_directories(dir);
        _wputenv_s(L"LARP_DATA_DIR", dir.c_str());
        expect(coop_input::SavePreferences(coop_input::PreferencesPath(), "coop-input-v1\n3\n2\n-1\n-1\n"),
            "The assignment file must be writable.");
        InputDevice main = InputDevice::None;
        std::array<ClonePreferences, kMaxClones> prefs{};
        expect(read_input_preferences(main, prefs) && main == InputDevice::Pad1 &&
               prefs[0].device == InputDevice::Pad0 && !prefs[0].autoAssignDevice && prefs[1].autoAssignDevice,
            "The launcher's assignment must reach player 1 and clone 1.");
        expect(coop_input::SavePreferences(coop_input::PreferencesPath(), "coop-input-v1\n9\n2\n-1\n-1\n") &&
               !read_input_preferences(main, prefs),
            "A damaged assignment file must be ignored.");
        expect(live_input_state({InputDevice::Pad1, InputDevice::Pad0, InputDevice::Pad3, InputDevice::None}) ==
               "coop-input-live-v1\n" + std::to_string(_getpid()) + "\n3\n2\n5\n0\n",
            "The in-game state must list players 1-4 in the launcher's encoding.");
        expect(coop_input::SavePreferences(coop_input::PreferencesPath(), "coop-input-v1\n2\n2\n4\n2\n") &&
               read_input_preferences(main, prefs) && main == InputDevice::Pad0 &&
               prefs[0].device == InputDevice::None && prefs[0].autoAssignDevice &&
               prefs[1].device == InputDevice::Pad2 && prefs[2].device == InputDevice::None,
            "A controller chosen for two players must stay with the first one.");
        std::error_code error;
        std::filesystem::remove_all(dir, error);
    }
    {
        CloneInput in{};
        in.brake = 0.8f;
        in.throttle = 1.0f;
        in.handbrake = true;
        in.driverFireHeld = true;
        auto combat = read_driver_combat(in, false, true);
        expect(!combat.fire && combat.handbrake, "A right shoulder alone is still the driver's handbrake.");
        in.driverAimHeld = true;
        in.jumpPressed = true;
        combat = read_driver_combat(in, false, true);
        expect(combat.aim && combat.fire && combat.cycle && !combat.handbrake &&
               in.brake == 0.8f && in.throttle == 1.0f, "Aiming releases the trigger/pedal and handbrake conflict.");
        expect(!read_driver_combat(in, false, false).aim, "Unavailable seats and blocked input cannot fire.");
        in.fire = true;
        expect(!read_driver_combat(in, true, true).fire, "Keyboard fire alone cannot shoot while driving.");
        in.aim = true;
        expect(read_driver_combat(in, true, true).fire, "Keyboard aim and fire work together.");
    }
    const auto borrow = coop_menu::Menu::AppearancePrompt(1, "Aim at an NPC");
    expect(borrow[1].text == "Borrow appearance for Player 3", "Confirmation must name the receiving player.");
    shvi_api api{};
    api.size = sizeof(api);
    api.native_init = native_init;
    api.native_push64 = native_push;
    api.native_call = native_call;
    api.world_get_all = list_mock_peds;
    shvi::api() = &api;
    skinCandidates.resize(257, Ref{11, 30});
    skinCandidates.push_back({11, 1});
    skinCandidates.push_back({11, 3});
    const Ref exact = find_nearest_skin_source(Vec3{0, 0, 0}, 25, [](Ref candidate) {
        return candidate.hi != 1;
    });
    expect(same(exact, Ref{11, 3}), "Skin selection must preserve both halves of the eligible NPC reference.");
    // Adapted from the v2.1.0 task ownership and seat-change regressions (vyksav, 07e2114).
    {
        const Ref car{1, 0}, anotherCar{4, 0}, actor{2, 0};
        api.native_call_succeeded = [] { return 1; };
        occupants[2] = actor.lo;
        CloneSlot aiming{};
        aiming.actor = actor;
        aiming.passengerAimVehicle = car;
        aiming.passengerAimSeat = passenger_aim_seat(car, actor, 3);
        expect(aiming.passengerAimSeat == 1, "Find the actual passenger seat.");
        expect(take_passenger_aim_cleanup(aiming, car) && !take_passenger_aim_cleanup(aiming, car),
               "Only the same occupied seat can consume cleanup, once.");
        aiming.passengerAimVehicle = car;
        aiming.passengerAimSeat = 1;
        expect(!take_passenger_aim_cleanup(aiming, anotherCar), "Do not clear tasks after changing vehicles.");
        aiming.passengerAimVehicle = car;
        aiming.passengerAimSeat = 1;
        occupants[0] = actor.lo;
        occupants[2] = 0;
        expect(!take_passenger_aim_cleanup(aiming, car), "Do not clear tasks after moving to the wheel.");
        occupants[0] = 0;
        api.native_call_succeeded = nullptr;
    }
    expect(!valid(find_nearest_skin_source(Vec3{0, 0, 0}, 2, [](Ref candidate) {
        return candidate.hi != 1;
    })), "Skin selection must not substitute an NPC outside the requested radius.");
    {
        const Ref player{1, 0}, vehicle{9, 0};
        std::vector<CloneSlot> drivers(2);
        drivers[0].actor = {2, 0};
        drivers[1].actor = {3, 0};
        driveStocks[0] = 3;
        driveStocks[1] = 2;
        constexpr auto weapon = 0x5875B5DCu;
        api.native_call_succeeded = [] { return 1; };
        api.native_call = driver_ammo_native_call;
        const auto fire = [&](std::size_t index, std::uint64_t now, bool realAmmo) {
            fire_clone_weapon(drivers[index], weapon, {2, 20, 1}, now,
                              false, false, true, false, true, false, realAmmo,
                              player, drivers, true, vehicle);
        };
        driveBlocker = vehicle;
        fire(0, 1000, true);
        expect(!driveShots && !driveWrites, "Do not fire through the own vehicle.");
        driveBlocker = drivers[1].actor;
        fire(0, 1300, true);
        expect(!driveShots && !driveWrites, "Do not fire through a teammate.");
        driveBlocker = {};
        driveProbePending = true;
        fire(0, 1600, true);
        expect(!driveShots && !driveWrites, "An unresolved probe must not fire.");
        driveProbePending = false;
        fire(0, 1900, true);
        expect(driveShots == 1 && same(drivingShooter, drivers[0].actor) &&
               driveStocks[0] == 2 && driveStocks[1] == 2 && driveWrites == 1,
               "Credit the driver and debit only its stock of the same ammo type.");
        debitInRay = true;
        fire(1, 1900, true);
        debitInRay = false;
        expect(driveShots == 2 && driveStocks[0] == 2 && driveStocks[1] == 1 && driveWrites == 1,
               "A native debit for another driver is kept exactly once.");
        drivers[0].clipAmmoLeft = 0;
        fire(0, 2200, true);
        expect(driveReloads == 1 && driveShots == 2 && driveStocks[0] == 2,
               "A reload issues no projectile and creates no stock.");
        driveStocks[1] = 0;
        fire(1, 2200, true);
        expect(driveShots == 2 && driveWrites == 1, "An empty reserve blocks a shot.");
        fire(1, 2300, false);
        expect(driveReloads == 2 && driveShots == 2, "Infinite mode still honors the empty clip.");
        fire(1, 4200, false);
        expect(driveShots == 3 && driveStocks[1] == 0, "Infinite mode need not grant ammo.");
        api.native_call = native_call;
        api.native_call_succeeded = nullptr;
    }
    const Ref car{1, 0}, actor{2, 0}, teammate{3, 0};
    std::vector<CloneSlot> clones;
    expect(choose_vehicle_seat(car, true, {}, clones, actor, 100) == -1, "Empty vehicle should allow a driver.");
    // Adapted from the guarded-wheel cases in 4PlayersCoop v2.1.0 (vyksav, 07e2114).
    api.native_call_succeeded = [] { return 1; };
    expect(can_reclaim_guarded_wheel(car, actor, car, actor, {}, clones, 100),
           "Only the previous driver can reclaim its empty guarded wheel.");
    expect(!can_reclaim_guarded_wheel(car, actor, car, teammate, {}, clones, 100) &&
           !can_reclaim_guarded_wheel(car, actor, car, actor, {car, -1}, clones, 100),
           "Honor both driver identity and an incoming protagonist.");
    occupants[0] = teammate.lo;
    expect(!can_reclaim_guarded_wheel(car, actor, car, actor, {}, clones, 100),
           "An occupied guarded wheel cannot be reclaimed.");
    occupants[0] = 0;
    api.native_call_succeeded = [] { return 0; };
    expect(!can_reclaim_guarded_wheel(car, actor, car, actor, {}, clones, 100),
           "A failed seat observation cannot authorize a warp.");
    api.native_call_succeeded = nullptr;
    occupants[0] = 4;
    expect(choose_vehicle_seat(car, true, {}, clones, actor, 100) == 0, "NPC driver should stay in place.");
    occupants[0] = teammate.lo;
    occupants[1] = 9;
    expect(choose_vehicle_seat(car, true, {}, clones, actor, 100) == 1, "Skip an occupied passenger seat.");
    expect(free_passenger_seat(car, true, {car, 1}, clones, actor, 100) == 2, "Honor protagonist's seat reservation.");
    occupants[2] = occupants[3] = 9;
    expect(!choose_vehicle_seat(car, true, {}, clones, actor, 100), "Reject a full vehicle.");
    occupants[0] = occupants[1] = occupants[2] = occupants[3] = 0;
    expect(choose_vehicle_seat(car, true, {car, -1}, clones, actor, 100) == 0, "Honor incoming protagonist.");
    CloneSlot clone{};
    clone.actor = teammate;
    clone.targetVeh = car;
    clone.targetSeat = -1;
    clone.targetVehUntilMs = 200;
    clones.push_back(clone);
    expect(choose_vehicle_seat(car, true, {}, clones, actor, 100) == 0, "Honor incoming clone.");
    expect(choose_vehicle_seat(car, true, {}, clones, actor, 200) == -1, "Expire a clone's reservation.");
    unavailableSeat = -1;
    expect(choose_vehicle_seat(car, true, {}, clones, actor, 200) == 0, "Respect the engine's free-seat result.");
    passengers = 0;
    expect(!choose_vehicle_seat(car, true, {}, clones, actor, 200), "Reject a vehicle without a passenger seat.");
    // Adapted from the v2.1.0 task-registry test (vyksav, 07e2114).
    CloneSlot rider{};
    rider.usesNpcAppearance = true;
    rider.assignedVeh = car;
    rider.assignedVehUntilMs = 2800;
    rider.retryAssignedSeatAtMs = 1200;
    rider.leavePendingUntilMs = 1250;
    expect(!take_assigned_seat_retry(rider, 1199) && !take_assigned_seat_retry(rider, 1200),
           "Wait for the retry window and honor voluntary exit.");
    expect(take_assigned_seat_retry(rider, 1250) && !take_assigned_seat_retry(rider, 1251),
           "Consume the only retry even if seating is refused.");
    rider.retryAssignedSeatAtMs = 1200;
    expect(!take_assigned_seat_retry(rider, 2800), "Never retry after the reservation expires.");
    std::vector<CloneSlot> sparseClones(2);
    sparseClones[0].slotId = 2;
    sparseClones[1].slotId = 0;
    expect(find_active_clone(sparseClones, 1) == sparseClones.end(), "A vacant slot must not refer to another clone.");
    expect(next_demo_target(0, sparseClones) == 1 && next_demo_target(1, sparseClones) == 3 &&
           next_demo_target(3, sparseClones) == 0, "Controller transfer must skip empty slots.");
    expect(demo_device(0, 1, InputDevice::Joy0, sparseClones) == InputDevice::Joy0,
           "The main controller must use the selected slot.");
    expect(demo_device(2, 1, InputDevice::Joy0, sparseClones) == InputDevice::Keyboard,
           "The keyboard must go to the next active slot.");
    XInputState pads[4]{};
    const bool connected[4]{true, true, false, false};
    {
        const bool firstOnly[4]{true, false, false, false};
        const WinMmPadInfo legacyPads[kMaxWinMmPads]{};
        std::array<ClonePreferences, kMaxClones> preferences{};
        std::vector<CloneSlot> keyboardClone(1);
        keyboardClone[0].device = InputDevice::Keyboard;
        expect(pick_default_device(keyboardClone, firstOnly, legacyPads, InputDevice::Pad0,
                                   preferences, InputDevice::Keyboard) == InputDevice::Keyboard,
               "Keep the keyboard fallback while no second controller exists.");
        expect(pick_default_device(keyboardClone, connected, legacyPads, InputDevice::Pad0,
                                   preferences, InputDevice::Keyboard) == InputDevice::Pad1,
               "An automatic keyboard fallback should yield to the second XInput controller.");
        preferences[1] = {InputDevice::Pad1, false};
        expect(pick_default_device(keyboardClone, connected, legacyPads, InputDevice::Pad0,
                                   preferences, InputDevice::Keyboard) == InputDevice::Keyboard,
               "Keep the fallback if the second controller is reserved for another player.");
    }

    WinMmPadInfo joy[4]{};
    bool prevJump[static_cast<int>(InputDevice::Count)]{}, prevVeh[static_cast<int>(InputDevice::Count)]{},
         prevWeapon[static_cast<int>(InputDevice::Count)]{};
    pads[1].Gamepad.sThumbLY = 32767;
    pads[1].Gamepad.wButtons = kXInputA;
    auto input = read_device_input(InputDevice::Pad1, pads, connected, joy, prevJump, prevVeh, prevWeapon);
    expect(input.moveFwd > 0.99f && input.sprint && !input.jumpPressed, "A sprints while analog movement remains active.");
    pads[1].Gamepad.wButtons = kXInputX | kXInputY;
    input = read_device_input(InputDevice::Pad1, pads, connected, joy, prevJump, prevVeh, prevWeapon);
    expect(input.jumpPressed && input.vehTogglePressed, "X jumps and Y enters on the press.");
    input = read_device_input(InputDevice::Pad1, pads, connected, joy, prevJump, prevVeh, prevWeapon);
    expect(!input.jumpPressed && !input.vehTogglePressed, "Held input must not repeat.");
    CoopCamera camera{};
    camera.enable({Vec3{1, 2, 3}, Vec3{2, 3, 3}}, Vec3{1, -5, 7}, 56, true, Vec3{0, 0, 1.25f});
    camera.active = false;
    camera.renderConfirmed = true;
    camera.timeWithoutViewport = 3.0f;
    camera.resume();
    expect(camera.active && camera.hasPose && !camera.renderConfirmed && camera.timeWithoutViewport == 0,
           "A resumed camera must retry its viewport.");
    expect(std::fabs(camera.yawRad - 1.25f) < 0.001f, "A resumed camera must retain its orbit.");
    expect(trainer::ParseHashEntry("0xA1B2C3D4E5F60718") == 0xA1B2C3D4E5F60718ull,
           "Skin models must retain the full 64-bit model key.");
    coop_menu::Menu menu;
    coop_menu::View view{};
    view.protagonist = "Controller 1";
    view.clones[1].devices = {{-1, "Automatic", true}, {1, "Keyboard", true}};
    menu.Update(view);
    using shvi::ui::Action;
    menu.Handle(Action::Open);
    expect(!menu.Layout().empty(), "Opening the co-op menu must produce draw commands.");
    menu.Handle(Action::Select);  // Players
    menu.Handle(Action::Down);
    menu.Handle(Action::Down);
    menu.Handle(Action::Select);  // Player 3 sheet
    const auto create = menu.Handle(Action::Select);
    expect(create && create->operation == coop_menu::Operation::Create && create->slot == 1,
           "Create must target the selected clone slot.");
    view.clones[1].state = coop_menu::SlotState::Creating;
    menu.Update(view);
    expect(!menu.Handle(Action::Select), "A pending clone must not offer a second create command.");
    menu.Handle(Action::Down);
    const auto assign = menu.Handle(Action::Select);
    expect(assign && assign->operation == coop_menu::Operation::Assign && assign->slot == 1,
           "Assignment must target the selected clone slot.");
    view.clones[1].state = coop_menu::SlotState::Active;
    menu.Update(view);
    menu.Handle(Action::Back);  // Player 3 sheet
    menu.Handle(Action::Back);  // Players
    menu.Handle(Action::Select);
    for (int i = 0; i < 3; ++i) menu.Handle(Action::Down);  // Controller, Weapon, Character, Remove
    const auto remove = menu.Handle(Action::Select);
    expect(remove && remove->operation == coop_menu::Operation::Remove && remove->slot == 1,
           "Remove this player must target the selected clone slot.");
    {
        coop_rules::Rules rules;
        rules.friendlyFire = rules.unlimitedAmmo = rules.autoRevive = true;
        rules.markers = false;
        rules.healthBars = coop_health::Mode::Overhead;
        expect(coop_rules::parse(coop_rules::serialize(rules)) == rules, "Co-op rules must survive a save and a load.");
        expect(coop_rules::parse("") == coop_rules::Rules{}, "An absent rules file must give the defaults.");
        const auto upstream = coop_rules::parse("friendly_fire = ON\nclone_revive = auto\nhealth_bars = Both\n");
        expect(!upstream.friendlyFire && upstream.autoRevive && upstream.healthBars == coop_health::Mode::Both,
               "Unknown values must keep the default; known ones must apply.");
        expect(coop_rules::Rules{}.dynamicCamera && coop_rules::Rules{}.cameraStyle == 1,
               "The shared camera must default to on, Smart style.");
        expect(coop_rules::parse("camera_style = aerial\n").cameraStyle == 2 && !coop_rules::parse("dynamic_camera = off\n").dynamicCamera,
               "A saved camera choice must be kept.");
        rules.cameraStyle = 0;
        rules.dynamicCamera = false;
        expect(coop_rules::parse(coop_rules::serialize(rules)) == rules, "Camera off must survive a save and a load.");
    }
    shvi::ui::DrawList reticleList;
    coop_menu::Menu::AppendReticle(reticleList, 0.5f, 0.5f, {80, 235, 255, 235}, "P1");
    expect(reticleList.size() == 5, "Reticle helper must emit 4 crosshair ticks and 1 label.");
    expect(std::string(weapon_display_name(0x298D4E30u)) == "Duke 556 (Carbine)" &&
           std::string(weapon_display_name(joaat("WEAPON_UNARMED"))) == "Unarmed",
           "Weapon display names must resolve real GTA VI weapons and unarmed.");
    // Sticky auto-aim & stick-flick target switching test
    skinCandidates.clear();
    const Ref prot{100, 0};
    const Ref foeA{201, 5};
    const Ref foeB{202, 12};
    skinCandidates.push_back(prot);
    skinCandidates.push_back(teammate);
    skinCandidates.push_back(foeA);
    skinCandidates.push_back(foeB);
    Ref lock{};
    std::uint64_t switchMs = 0;
    float aimDx = 0.0f, aimDy = 0.0f;
    const Ref locked1 = update_aim_lock(lock, switchMs, prot, Vec3{0, 0, 0}, 0.0f, 0.0f,
                                        1.0f, 0.0f, 0.0f, 1.0f, 40.0f, prot, clones, false, false, 1000, aimDx, aimDy);
    expect(same(locked1, foeA), "Auto-aim must lock onto the closest non-teammate foe.");
    expect(is_teammate(teammate, prot, clones) && !is_teammate(Ref{teammate.lo, 77}, prot, clones) &&
               !is_teammate(Ref{prot.lo, 78}, prot, clones),
           "Only the same ped is a teammate: a shared low half does not make every ped one.");
    const Ref locked2 = update_aim_lock(lock, switchMs, prot, Vec3{0, 0, 0}, 0.1f, 0.0f,
                                        1.0f, 0.0f, 0.0f, 1.0f, 40.0f, prot, clones, false, false, 1200, aimDx, aimDy);
    expect(same(locked2, foeA), "Sticky auto-aim must hold the current lock while aiming.");
    const Ref locked3 = update_aim_lock(lock, switchMs, prot, Vec3{0, 0, 0}, 0.0f, 0.9f,
                                        1.0f, 0.0f, 0.0f, 1.0f, 40.0f, prot, clones, false, false, 1500, aimDx, aimDy);
    expect(same(locked3, foeA), "A stick pointed at the locked foe must keep it.");
    const Ref locked4 = update_aim_lock(lock, switchMs, prot, Vec3{8, 0, 0}, 0.0f, 0.9f,
                                        1.0f, 0.0f, 0.0f, 1.0f, 40.0f, prot, clones, false, false, 1800, aimDx, aimDy);
    expect(same(locked4, foeB), "A stick pointed at another foe must take that foe.");
    const Ref locked5 = update_aim_lock(lock, switchMs, prot, Vec3{0, 0, 0}, 0.9f, 0.0f,
                                        1.0f, 0.0f, 0.0f, 1.0f, 40.0f, prot, clones, false, false, 2100, aimDx, aimDy);
    expect(!valid(locked5) && aimDy > 0.99f, "A stick pointed at nobody must drop the lock and aim that way.");
    // Controller menu navigation + host_gamepad D-pad/Back/B/RB mapping test
    const auto menuPad = host_gamepad({0x0000000000000A48ull, 0}); // B(0x8) | UP(0x40) | RIGHT(0x200) | RB(0x800)
    expect((menuPad.wButtons & (kXInputB | kXInputDpadUp | kXInputDpadRight | kXInputRightShoulder)) ==
           (kXInputB | kXInputDpadUp | kXInputDpadRight | kXInputRightShoulder),
           "host_gamepad must decode B, D-Pad Up, D-Pad Right and RB for controller menu navigation.");
    GamepadMenuPoller poller{};
    XInputState menuPads[4]{};
    menuPads[0].Gamepad = menuPad;
    const bool menuConn[4]{true, false, false, false};
    const auto ev1 = poller.poll(menuPads, menuConn, joy, 1000);
    expect(ev1.toggleMenu && ev1.up && ev1.back, "RB+D-Pad Right must toggle menu and D-pad/B must trigger edge events.");
    const auto ev2 = poller.poll(menuPads, menuConn, joy, 1050);
    expect(!ev2.toggleMenu && !ev2.up && !ev2.back, "Held menu buttons must not immediately repeat.");
    const auto ev3 = poller.poll(menuPads, menuConn, joy, 1350);
    expect(ev3.up && !ev3.toggleMenu && !ev3.back, "Held D-Pad Up must auto-repeat after the initial delay.");
    menuPads[0].Gamepad = {};
    poller.poll(menuPads, menuConn, joy, 1400);
    menuPads[0].Gamepad.wButtons = kXInputRightShoulder | kXInputDpadLeft;
    menuPads[0].Gamepad.sThumbLY = 30000;
    const auto ev4 = poller.poll(menuPads, menuConn, joy, 1500, true);
    expect(!ev4.toggleMenu && !ev4.up, "RB+D-Pad Left is Kerosene's: it must not toggle the menu, and Left Stick must be ignored in Testing live control.");
    std::puts("All co-op regression checks passed.");
}
