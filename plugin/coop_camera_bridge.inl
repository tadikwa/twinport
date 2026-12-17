// Included by the ScriptHook VI GTA VI profile for build 1794606036.
namespace coop_camera {
constexpr std::uintptr_t kApplyViewRva = 0x874E80;
constexpr std::uintptr_t kPublishCallRva = 0x4A24896;
constexpr std::uintptr_t kBuildFrameRva = 0xA81940;
constexpr std::uintptr_t kPrepareSceneRva = 0x11C68F0;
constexpr std::uintptr_t kPrepareSceneCallRva = 0xA81AE1;
constexpr std::uintptr_t kBuildFrustumRva = 0x11C6CA0;
constexpr std::uintptr_t kBuildFrustumCallRva = 0x11C6C34;
constexpr std::uintptr_t kSceneLensScaleRva = 0xAE6EC0;
constexpr std::uintptr_t kMainViewportOwnerRva = 0xA94D9F0;
constexpr std::uintptr_t kPublishSceneCameraRva = 0xF51CB0;
constexpr std::uintptr_t kPublishSceneCameraCallRva = 0xC6CB20;
constexpr std::uintptr_t kCopySceneCameraCallRva = 0xF5202A;
constexpr std::uintptr_t kPlayerControlCamHelperRva = 0x8012970;
constexpr std::uintptr_t kUpdatePlayerControlCamRva = 0xA81FA0;
constexpr std::uintptr_t kUpdatePlayerControlCamSceneLoadRva = 0xA82204;
constexpr std::uintptr_t kSceneHeadingRva = 0xA951450;
constexpr std::uintptr_t kScenePitchRva = 0xA02CFF8;
constexpr std::uint64_t kMaxFramesWithoutRequest = 30;
constexpr std::uint64_t kMaxFramesWithoutApplication = 6;

struct alignas(16) EngineCameraPose {
    float axes[3][4];
    gta6::ecs::PackedPosition position;
};
struct alignas(16) EngineCameraInput {
    EngineCameraPose pose;
    std::byte lensFields[0x10];
    float fovDegrees;
    std::byte extraFields[0x5C];
};
static_assert(offsetof(EngineCameraPose, position) == 0x30);
static_assert(sizeof(EngineCameraPose) == 0x40);
static_assert(offsetof(EngineCameraInput, fovDegrees) == 0x50);
static_assert(sizeof(EngineCameraInput) == 0xB0);

struct alignas(16) RenderVector {
    float lane[4];
};
struct alignas(16) FrustumTransform {
    RenderVector right, up, backward, origin;
};

using BuildFrame = void (*)();
using PrepareScene = void (*)(const EngineCameraPose*, float, float, const RenderVector*);
using BuildFrustum = void (*)(void*, const FrustumTransform*, const RenderVector*, const RenderVector*,
                              const RenderVector*, const RenderVector*);
using ApplyView = void (*)(void*, const EngineCameraInput*);
using PublishSceneCamera = void (*)(const EngineCameraInput*);
using UpdatePlayerControlCam = void (*)(void*);
BuildFrame originalBuildFrame = nullptr;
PrepareScene originalPrepareScene = nullptr;
BuildFrustum originalBuildFrustum = nullptr;
ApplyView originalApply = nullptr;
PublishSceneCamera originalPublishSceneCamera = nullptr;
UpdatePlayerControlCam originalUpdatePlayerControlCam = nullptr;
std::uintptr_t imageBase = 0;

SRWLOCK viewLock = SRWLOCK_INIT;
CoopCameraView requestedView{};
bool hasRequestedView = false;
std::uint64_t gameplayFrame = 0;
std::uint64_t requestedOnFrame = 0;
std::uint64_t generation = 0;
CoopCameraView sceneView{};
bool hasSceneView = false;
CoopCameraView appliedView{};
bool hasAppliedView = false;
std::uint64_t appliedOnFrame = 0;
std::atomic<bool> observedPublication{false};
std::atomic<bool> observedFrustumUpdate{false};
std::atomic<bool> observedSceneUpdate{false};
std::atomic<bool> observedControlHeadingOverride{false};

// TwinPort, experimental: a second player's camera rendered on some ticks.
// Only the render side (scene, frustum, viewport) takes its pose; gameplay
// heading and locomotion keep the first player's camera. The runner is told
// each such tick's view, so that its frame leaves through the second output.
using TickView = void (*)(std::uint32_t);
TickView tickView = nullptr;
CoopCameraView secondView{};
bool hasSecondView = false;
std::uint64_t secondOnFrame = 0;
std::uint32_t secondPeriod = 3;
std::atomic<bool> observedSecondView{false};
// The update side's scene camera also takes the second pose on the ticks that render it: hair strands
// and other camera-dependent work are prepared from it, so without it view 2 shows view 1's hair LOD.
// TWINPORT_SCENE_CAMERA=first restores the Alpha 3 behaviour for comparison.
bool sceneCameraSecond = true;
std::uint64_t sceneSecondFrame = 0;
std::atomic<bool> observedSceneMatch{false}, observedSceneMiss{false};

struct FrameView {
    CoopCameraView view;
    std::uint64_t generation;
    std::uint64_t frameNumber;
    bool second;
};
thread_local const FrameView* currentFrame = nullptr;

// The main viewport keeps the last frame's camera (pose at +0x830, lens at
// +0x880, valid bit 0x08 at +0x8A0); ApplyView derives the motion vectors
// and the motion blur from it. With alternating views that camera is the
// other player's, so each view keeps its own and puts it back first.
constexpr std::size_t kLastPoseOffset = 0x830;
constexpr std::size_t kLastLensOffset = 0x880;
constexpr std::size_t kLastFlagsOffset = 0x8A0;
constexpr std::byte kLastValid{0x08};
struct LastCamera {
    std::byte pose[0x40];
    std::byte lens[0x10];
    bool valid;
};
LastCamera lastCamera[2]{};
bool viewHistoryKnown = false;
thread_local int currentHistory = -1; // 0 first view, 1 second, -1 no alternation
// Diagnostic switch (VI_COOP_VIEW_HISTORY): 0 each view keeps its camera,
// 1 one shared camera (the title's own behaviour), 2 a camera cut every frame.
std::atomic<int> historyMode{0};
float loggedMainFov = 0.0f;

std::int32_t SetViewHistory(std::int32_t mode) {
    if (mode < 0 || mode > 2) return SHVI_E_INVALID_ARG;
    historyMode.store(mode, std::memory_order_relaxed);
    static const char* const names[] = {"kept per view", "shared (title)", "cut every frame"};
    SHVI_LOG("coop camera: last camera %s", names[mode]);
    return SHVI_OK;
}

void ClearView() {
    hasRequestedView = false;
    hasSceneView = false;
    hasAppliedView = false;
    ++generation;
}

bool HasRecentApplication() {
    return hasAppliedView && gameplayFrame - appliedOnFrame <= kMaxFramesWithoutApplication;
}

std::int32_t Publish(const CoopCameraView* view, CoopCameraView* rendered) {
    if (view) {
        for (const auto& row : view->pose) {
            for (float value : row) {
                if (!std::isfinite(value)) return SHVI_E_INVALID_ARG;
            }
        }
        const auto& position = view->pose[3];
        if (std::abs(position[0]) >= 1000000.0f || std::abs(position[1]) >= 1000000.0f ||
            !(view->fovDegrees >= 30.0f && view->fovDegrees <= 90.0f)) return SHVI_E_INVALID_ARG;
    }

    AcquireSRWLockExclusive(&viewLock);
    if (view) {
        requestedView = *view;
        hasRequestedView = true;
        requestedOnFrame = gameplayFrame;
    } else {
        ClearView();
    }
    const bool recentlyApplied = HasRecentApplication();
    if (recentlyApplied && rendered) *rendered = appliedView;
    ReleaseSRWLockExclusive(&viewLock);
    if (!view) return SHVI_OK;
    return recentlyApplied ? kCoopViewApplied : SHVI_E_NOT_READY;
}

bool ValidView(const CoopCameraView& view) {
    for (const auto& row : view.pose) {
        for (float value : row) {
            if (!std::isfinite(value)) return false;
        }
    }
    const auto& position = view.pose[3];
    return std::abs(position[0]) < 1000000.0f && std::abs(position[1]) < 1000000.0f &&
           view.fovDegrees >= 30.0f && view.fovDegrees <= 90.0f;
}

// Sets (or with null clears) the second player's pose, rendered one tick in
// `period` (2..8). Not ready without a runner that takes the second output.
std::int32_t PublishSecond(const CoopCameraView* view, std::int32_t period) {
    if (view && (!ValidView(*view) || period < 2 || period > 8)) return SHVI_E_INVALID_ARG;
    if (!tickView) return SHVI_E_NOT_READY;
    AcquireSRWLockExclusive(&viewLock);
    if (view) {
        secondView = *view;
        secondPeriod = static_cast<std::uint32_t>(period);
        secondOnFrame = gameplayFrame;
    }
    hasSecondView = view != nullptr;
    ReleaseSRWLockExclusive(&viewLock);
    return SHVI_OK;
}

void SetPose(EngineCameraPose& pose, const CoopCameraView& view) {
    std::memcpy(pose.axes, view.pose, sizeof(pose.axes));
    const auto& position = view.pose[3];
    pose.position = gta6::ecs::Encode({position[0], position[1], position[2]});
}

void PublishGameplaySceneCamera(const EngineCameraInput* input) {
    if (!input ||
        reinterpret_cast<std::uintptr_t>(_ReturnAddress()) != imageBase + kPublishSceneCameraCallRva + 5) {
        originalPublishSceneCamera(input);
        return;
    }

    CoopCameraView view{};
    AcquireSRWLockShared(&viewLock);
    const bool haveView = hasRequestedView;
    const auto requestGeneration = generation;
    if (haveView) view = requestedView;
    const bool secondNext = !haveView && sceneCameraSecond && hasSecondView && tickView &&
                            (gameplayFrame + 1) % secondPeriod == 0;
    if (secondNext) view = secondView;
    const auto nextFrame = gameplayFrame + 1;
    ReleaseSRWLockShared(&viewLock);
    if (secondNext) {
        EngineCameraInput adjusted = *input;
        SetPose(adjusted.pose, view);
        adjusted.fovDegrees = view.fovDegrees;
        originalPublishSceneCamera(&adjusted);
        sceneSecondFrame = nextFrame;
        return;
    }
    if (!haveView) {
        originalPublishSceneCamera(input);
        return;
    }

    // Both locomotion and the scene read the result of this game's update.
    // Supply the shared pose before it derives heading and camera history.
    EngineCameraInput adjusted = *input;
    SetPose(adjusted.pose, view);
    adjusted.fovDegrees = view.fovDegrees;
    originalPublishSceneCamera(&adjusted);

    AcquireSRWLockExclusive(&viewLock);
    if (generation == requestGeneration) {
        sceneView = view;
        hasSceneView = true;
    }
    ReleaseSRWLockExclusive(&viewLock);
    if (!observedSceneUpdate.exchange(true, std::memory_order_relaxed)) {
        SHVI_LOG("coop camera: scene camera and player heading published from the shared pose");
    }
}

void UpdateGameplayControlCamera(void* helper) {
    originalUpdatePlayerControlCam(helper);
    if (!helper ||
        helper != *reinterpret_cast<void* const*>(imageBase + kPlayerControlCamHelperRva)) {
        return;
    }

    AcquireSRWLockShared(&viewLock);
    const bool active = hasSceneView;
    ReleaseSRWLockShared(&viewLock);
    if (!active) return;

    // When an internal override slot (0..7) activates in CPlayerControlCameraHelper,
    // it replaces the player's movement heading with a latched or native-camera angle
    // instead of the published scene heading. Keep locomotion locked to the shared pose.
    const float heading = *reinterpret_cast<const float*>(imageBase + kSceneHeadingRva);
    const float pitch = *reinterpret_cast<const float*>(imageBase + kScenePitchRva);
    if (!std::isfinite(heading) || !std::isfinite(pitch)) return;

    auto* bytes = static_cast<std::byte*>(helper);
    const auto activeSlot = *reinterpret_cast<const std::int32_t*>(bytes + 0x5C);
    if (activeSlot >= 0 && activeSlot <= 7 &&
        !observedControlHeadingOverride.exchange(true, std::memory_order_relaxed)) {
        SHVI_LOG("coop camera: overrode player control heading slot %d with shared scene heading", activeSlot);
    }
    *reinterpret_cast<float*>(bytes + 0x68) = heading;
    *reinterpret_cast<float*>(bytes + 0x6C) = pitch;
    *reinterpret_cast<float*>(bytes + 0x70) = heading;
    *reinterpret_cast<float*>(bytes + 0x74) = pitch;
    *reinterpret_cast<float*>(bytes + 0x78) = heading;
    *reinterpret_cast<float*>(bytes + 0x7C) = pitch;
}

// Labs (Beta 3): the title's streaming pool, read only (RVAs of the 0.7.7 build, from the runner's
// pager table): g_mem_stream_pool_used, _budget, _starved, the peak, ten category budgets.
void LogStreamPool() {
    static std::uint32_t calls = 0;
    static int lines = 0;
    const auto at = [](std::uintptr_t rva) { return *reinterpret_cast<const volatile std::uint64_t*>(imageBase + rva); };
    const double mb = 1.0 / (1 << 20);
    // TWINPORT_STREAM_SCALE (labs): raise the ten category targets once, inside the native pool.
    static const bool scaled = [&] {
        char value[16]{};
        const DWORD n = GetEnvironmentVariableA("TWINPORT_STREAM_SCALE", value, sizeof(value));
        const double k = n && n < sizeof(value) ? std::atof(value) : 0.0;
        if (!(k > 1.0 && k <= 3.0)) return false;
        const std::uint64_t pool = at(0x9C3E060);
        std::uint64_t sum = 0;
        for (int i = 0; i < 10; ++i) sum += at(0x98D26E0 + i * 8);
        if (!pool || !sum) return false;
        const double room = static_cast<double>(pool) * 0.9 / static_cast<double>(sum);
        const double use = k < room ? k : room;
        for (int i = 0; i < 10; ++i) {
            auto* c = reinterpret_cast<volatile std::uint64_t*>(imageBase + 0x98D26E0 + i * 8);
            *c = static_cast<std::uint64_t>(static_cast<double>(*c) * use) & ~0xFFFFull;
        }
        SHVI_LOG("coop camera: stream category targets scaled by %.2f (asked %.2f, pool %.0f MB, targets %.0f MB before)",
                 use, k, pool * mb, sum * mb);
        return true;
    }();
    (void)scaled;
    if (++calls % 241 != 0 || lines >= 60) return;
    ++lines;
    const auto starved = *reinterpret_cast<const volatile std::uint8_t*>(imageBase + 0x98D26D0);
    char cats[160]{};
    int n = 0;
    for (int i = 0; i < 10 && n < static_cast<int>(sizeof(cats)) - 12; ++i)
        n += std::snprintf(cats + n, sizeof(cats) - n, " %.0f", at(0x98D26E0 + i * 8) * mb);
    SHVI_LOG("coop camera: stream pool used %.1f MB budget %.1f MB peak %.1f MB starved %u categories%s",
             at(0x98D26D8) * mb, at(0x9C3E060) * mb, at(0x75DDB98) * mb, starved, cats);
}

void BuildGameplayFrame() {
    LogStreamPool();
    FrameView frame{};
    AcquireSRWLockExclusive(&viewLock);
    ++gameplayFrame;
    if (hasRequestedView && gameplayFrame - requestedOnFrame > kMaxFramesWithoutRequest) {
        ClearView();
    }
    const bool haveView = hasSceneView;
    if (haveView) frame = {sceneView, generation, gameplayFrame, false};
    if (hasSecondView && gameplayFrame - secondOnFrame > kMaxFramesWithoutRequest) hasSecondView = false;
    // The shared camera wins: the second view runs only with each player's own camera.
    const bool secondOn = hasSecondView && !haveView && tickView;
    const bool second = secondOn && gameplayFrame % secondPeriod == 0;
    if (second) frame = {secondView, generation, gameplayFrame, true};
    if (second && sceneCameraSecond) {
        if (sceneSecondFrame == gameplayFrame) {
            if (!observedSceneMatch.exchange(true, std::memory_order_relaxed)) {
                SHVI_LOG("coop camera: scene camera of the second view published before its frame");
            }
        } else if (!observedSceneMiss.exchange(true, std::memory_order_relaxed)) {
            SHVI_LOG("coop camera: a second view frame was built without its scene camera");
        }
    }
    ReleaseSRWLockExclusive(&viewLock);

    if (secondOn) tickView(second ? 1u : 0u);
    if (second && !observedSecondView.exchange(true, std::memory_order_relaxed)) {
        SHVI_LOG("coop camera: second view rendered one tick in %u", secondPeriod);
    }
    // Keep one pose per frame even when the script publishes a new one mid-frame.
    const auto* previousFrame = currentFrame;
    const int previousHistory = currentHistory;
    currentFrame = haveView || second ? &frame : nullptr;
    // Only this thread builds frames: a stale camera after a pause would be a false motion.
    const int mode = historyMode.load(std::memory_order_relaxed);
    if (!secondOn || mode == 1) lastCamera[0].valid = lastCamera[1].valid = false;
    currentHistory = secondOn && viewHistoryKnown && mode != 1 ? (second ? 1 : 0) : -1;
    originalBuildFrame();
    currentFrame = previousFrame;
    currentHistory = previousHistory;
}

void ApplyWithViewHistory(void* owner, const EngineCameraInput* input) {
    if (currentHistory < 0) {
        originalApply(owner, input);
        return;
    }
    auto* bytes = static_cast<std::byte*>(owner);
    auto& last = lastCamera[currentHistory];
    if (last.valid && historyMode.load(std::memory_order_relaxed) != 2) {
        std::memcpy(bytes + kLastPoseOffset, last.pose, sizeof(last.pose));
        std::memcpy(bytes + kLastLensOffset, last.lens, sizeof(last.lens));
        bytes[kLastFlagsOffset] |= kLastValid;
    } else {
        bytes[kLastFlagsOffset] &= ~kLastValid; // the title's camera cut: no motion from the other view
    }
    originalApply(owner, input);
    std::memcpy(last.pose, bytes + kLastPoseOffset, sizeof(last.pose));
    std::memcpy(last.lens, bytes + kLastLensOffset, sizeof(last.lens));
    last.valid = (bytes[kLastFlagsOffset] & kLastValid) != std::byte{0};
}

// Labs (Beta 3): which centre the scene's `focus` carries, and a switch to give the
// second view its own. TWINPORT_SCENE_FOCUS: unset = keep, "raw" = P2 world position
// in lanes 0-2, "packed" = P2 position in the engine's packed form, "crossed" = each
// frame gets the other view's centre (P1 frames P2's camera, P2 frames P1's), for a
// decision the title takes one frame ahead.
int SceneFocusMode() {
    static const int mode = [] {
        char value[16]{};
        const DWORD n = GetEnvironmentVariableA("TWINPORT_SCENE_FOCUS", value, sizeof(value));
        const int m = n && !std::strcmp(value, "raw")       ? 1
                      : n && !std::strcmp(value, "packed")  ? 2
                      : n && !std::strcmp(value, "crossed") ? 3
                                                            : 0;
        SHVI_LOG("coop camera: scene focus mode %d (0 keep, 1 raw, 2 packed, 3 crossed)", m);
        return m;
    }();
    return mode;
}

void LogSceneFocus(bool second, const EngineCameraPose* pose, const RenderVector* focus, const float* view) {
    static std::atomic<std::uint32_t> calls{0};
    static std::atomic<int> lines{0};
    if (calls.fetch_add(1, std::memory_order_relaxed) % 241 != 0 || lines.load() >= 24 || !pose || !focus) return;
    ++lines;
    const auto camera = gta6::ecs::Decode(pose->position);
    std::int16_t sectors[2];
    std::memcpy(sectors, &focus->lane[3], sizeof(sectors));
    SHVI_LOG("coop camera: focus %s game camera (%.1f %.1f %.1f) view (%.1f %.1f %.1f) focus lanes (%.2f %.2f %.2f | %d %d)",
             second ? "P2" : "P1", camera.x, camera.y, camera.z, view ? view[0] : 0.0f, view ? view[1] : 0.0f,
             view ? view[2] : 0.0f, focus->lane[0], focus->lane[1], focus->lane[2], sectors[0], sectors[1]);
}

void PrepareGameplayScene(const EngineCameraPose* pose, float fov, float lensScale, const RenderVector* focus) {
    if (!currentFrame ||
        reinterpret_cast<std::uintptr_t>(_ReturnAddress()) != imageBase + kPrepareSceneCallRva + 5) {
        RenderVector crossed{};
        if (reinterpret_cast<std::uintptr_t>(_ReturnAddress()) == imageBase + kPrepareSceneCallRva + 5) {
            LogSceneFocus(false, pose, focus, nullptr);
            if (focus && SceneFocusMode() == 3) {
                AcquireSRWLockShared(&viewLock);
                const bool on = hasSecondView;
                const auto other = secondView;
                ReleaseSRWLockShared(&viewLock);
                if (on) {
                    crossed = *focus;
                    for (int n = 0; n < 3; ++n) crossed.lane[n] = other.pose[3][n];
                    focus = &crossed;
                }
            }
        }
        originalPrepareScene(pose, fov, lensScale, focus);
        return;
    }
    LogSceneFocus(currentFrame->second, pose, focus, currentFrame->view.pose[3]);
    RenderVector ownFocus{};
    const int focusMode = currentFrame->second && SceneFocusMode() != 3 ? SceneFocusMode() : 0;
    if (focusMode && focus) {
        const auto& p = currentFrame->view.pose[3];
        ownFocus = *focus;
        if (focusMode == 1) {
            for (int n = 0; n < 3; ++n) ownFocus.lane[n] = p[n];
        } else {
            const auto packed = gta6::ecs::Encode({p[0], p[1], p[2]});
            static_assert(sizeof(packed) == sizeof(ownFocus));
            std::memcpy(&ownFocus, &packed, sizeof(ownFocus));
        }
        focus = &ownFocus;
    }
    EngineCameraPose adjusted{};
    SetPose(adjusted, currentFrame->view);
    const float sharedFov = currentFrame->view.fovDegrees;
    if (lensScale != 1.0f) {
        const auto sceneLensScale = reinterpret_cast<float (*)(float)>(imageBase + kSceneLensScaleRva);
        lensScale = sceneLensScale(sharedFov);
    }
    originalPrepareScene(&adjusted, sharedFov, lensScale, focus);
}

void BuildGameplayFrustum(void* output, const FrustumTransform* transform, const RenderVector* horizontal,
                          const RenderVector* vertical, const RenderVector* nearPlane, const RenderVector* options) {
    if (!currentFrame ||
        reinterpret_cast<std::uintptr_t>(_ReturnAddress()) != imageBase + kBuildFrustumCallRva + 5 ||
        !(vertical->lane[0] > 0.0f) || !std::isfinite(horizontal->lane[0]) ||
        !std::isfinite(vertical->lane[0])) {
        originalBuildFrustum(output, transform, horizontal, vertical, nearPlane, options);
        return;
    }

    // This pass takes a different transform layout: right, up, -forward and world origin.
    FrustumTransform adjusted = *transform;
    const auto& view = currentFrame->view;
    for (int n = 0; n < 3; ++n) {
        adjusted.right.lane[n] = view.pose[0][n];
        adjusted.up.lane[n] = view.pose[2][n];
        adjusted.backward.lane[n] = -view.pose[1][n];
        adjusted.origin.lane[n] = view.pose[3][n];
    }
    // The original pass uses 70% of the vertical angle and folds an extra
    // horizontal scale into its aspect ratio. Preserve both adjustments.
    constexpr float kFrustumDegreesToRadians = 0.00610865233f;
    const float tanHalfFov = std::tan(view.fovDegrees * kFrustumDegreesToRadians);
    const float horizontalScale = horizontal->lane[0] / vertical->lane[0];
    const float tanHalfHorizontalFov = horizontalScale * tanHalfFov;
    const RenderVector sharedVertical{{tanHalfFov, tanHalfFov, tanHalfFov, tanHalfFov}};
    const RenderVector sharedHorizontal{{tanHalfHorizontalFov, tanHalfHorizontalFov,
                                         tanHalfHorizontalFov, tanHalfHorizontalFov}};
    originalBuildFrustum(output, &adjusted, &sharedHorizontal, &sharedVertical, nearPlane, options);
    if (!observedFrustumUpdate.exchange(true, std::memory_order_relaxed)) {
        SHVI_LOG("coop camera: scene frustum synchronized with the shared view");
    }
}

void ApplyGameplayView(void* owner, const EngineCameraInput* input) {
    if (!owner || !input ||
        reinterpret_cast<std::uintptr_t>(_ReturnAddress()) != imageBase + kPublishCallRva + 5 ||
        owner != *reinterpret_cast<void* const*>(imageBase + kMainViewportOwnerRva)) {
        originalApply(owner, input);
        return;
    }

    if (!observedPublication.exchange(true, std::memory_order_relaxed)) {
        SHVI_LOG("coop camera: main gameplay viewport publication observed");
    }

    if (!currentFrame) {
        // The first player's lens comes from the game; the second one's from the script.
        if (currentHistory == 0 && std::fabs(input->fovDegrees - loggedMainFov) > 2.0f) {
            loggedMainFov = input->fovDegrees;
            SHVI_LOG("coop camera: first view field of view %.1f degrees", loggedMainFov);
        }
        ApplyWithViewHistory(owner, input);
        return;
    }

    // The caller owns this input state. The engine still computes clipping,
    // projection and the published viewport from our temporary copy.
    EngineCameraInput adjusted = *input;
    SetPose(adjusted.pose, currentFrame->view);
    adjusted.fovDegrees = currentFrame->view.fovDegrees;
    ApplyWithViewHistory(owner, &adjusted);
    if (currentFrame->second) return;

    AcquireSRWLockExclusive(&viewLock);
    if (currentFrame->generation == generation &&
        (!hasAppliedView || currentFrame->frameNumber >= appliedOnFrame)) {
        appliedView = currentFrame->view;
        appliedOnFrame = currentFrame->frameNumber;
        hasAppliedView = true;
    }
    ReleaseSRWLockExclusive(&viewLock);
}

// Diagnostics only, for one ECS generation. The original LOD query still
// computes and publishes all results. The latest camera tick is a timestamp
// for correlation, not an attribution of a worker's job to P1 or P2.
constexpr std::uintptr_t kLodQueryRva = 0x51ECDE0;
constexpr std::uintptr_t kLodQueryPrimaryCallRva = 0x3D43D7B;
constexpr std::uintptr_t kLodQueryExtraCallRva = 0x3D43E95;
constexpr std::uintptr_t kLodOriginRva = 0xAB56F80;
constexpr std::uintptr_t kLodOriginModeRva = 0xAB56F74;
constexpr std::uintptr_t kLodFocusModeRva = 0xAB56F20;
constexpr std::uintptr_t kLodExtraOriginsRva = 0xAB56FA4;
using LodQuery = bool (*)(std::uintptr_t, const RenderVector*, float, float*, void*, std::uint32_t*, std::uint8_t);
LodQuery originalLodQuery = nullptr;
std::uint32_t lodTraceEntity = 0;
std::atomic<std::uint32_t> lodTraceLines{0};
bool lodTraceInstalled = false;
// TWINPORT_LOD_TRACE_ECS=player follows the player's CPed (global set by the profile), whatever its ECS id.
std::uintptr_t playerPedGlobal = 0;
bool lodTracePlayer = false;
// Bursts of 64 consecutive queries every 5 s, so 4096 lines cover the whole walk away and back (about 5 min).
std::atomic<std::uint64_t> lodTraceNextBurst{0};
std::atomic<std::uint32_t> lodTraceInBurst{0};
constexpr std::uint32_t kLodTraceLimit = 4096;

bool TraceLodQuery(std::uintptr_t taggedEntity, const RenderVector* point, float scale, float* best,
                   void* candidates, std::uint32_t* source, std::uint8_t extraPoint) {
    const auto caller = reinterpret_cast<std::uintptr_t>(_ReturnAddress()) - imageBase;
    const auto entity = taggedEntity & ~std::uintptr_t{0xF};
    if ((caller != kLodQueryPrimaryCallRva + 5 && caller != kLodQueryExtraCallRva + 5) ||
        !entity || !point || !best || !source || lodTraceLines.load(std::memory_order_relaxed) >= kLodTraceLimit) {
        return originalLodQuery(taggedEntity, point, scale, best, candidates, source, extraPoint);
    }

    std::uint32_t id = 0;
    std::memcpy(&id, reinterpret_cast<const void*>(entity + 0x9C), sizeof(id));
    std::uint32_t target = lodTraceEntity;
    if (lodTracePlayer) {
        std::uintptr_t ped = 0;
        std::memcpy(&ped, reinterpret_cast<const void*>(playerPedGlobal), sizeof(ped));
        target = 0;
        if (ped) std::memcpy(&target, reinterpret_cast<const void*>(ped + 0x9C), sizeof(target));
    }
    const auto tick = GetTickCount64();
    if (id != target || !target) return originalLodQuery(taggedEntity, point, scale, best, candidates, source, extraPoint);
    if (lodTraceInBurst.load(std::memory_order_relaxed) >= 64) {
        if (tick < lodTraceNextBurst.load(std::memory_order_relaxed))
            return originalLodQuery(taggedEntity, point, scale, best, candidates, source, extraPoint);
        lodTraceInBurst.store(0, std::memory_order_relaxed);
    }
    if (lodTraceInBurst.fetch_add(1, std::memory_order_relaxed) == 63)
        lodTraceNextBurst.store(tick + 5000, std::memory_order_relaxed);
    if (lodTraceLines.fetch_add(1, std::memory_order_relaxed) >= kLodTraceLimit) {
        return originalLodQuery(taggedEntity, point, scale, best, candidates, source, extraPoint);
    }

    std::uint64_t lastBuild = 0;
    AcquireSRWLockShared(&viewLock);
    lastBuild = gameplayFrame;
    ReleaseSRWLockShared(&viewLock);
    RenderVector origin{};
    std::uint32_t originMode = 0, focusMode = 0, extraOrigins = 0;
    std::memcpy(&origin, reinterpret_cast<const void*>(imageBase + kLodOriginRva), sizeof(origin));
    std::memcpy(&originMode, reinterpret_cast<const void*>(imageBase + kLodOriginModeRva), sizeof(originMode));
    std::memcpy(&focusMode, reinterpret_cast<const void*>(imageBase + kLodFocusModeRva), sizeof(focusMode));
    std::memcpy(&extraOrigins, reinterpret_cast<const void*>(imageBase + kLodExtraOriginsRva), sizeof(extraOrigins));
    const auto before = *best;
    const bool changed = originalLodQuery(taggedEntity, point, scale, best, candidates, source, extraPoint);
    SHVI_LOG("coop lod: tick=%llu latest_build=%llu tid=%lu ecs=%08X call=%llX "
             "mode=%u focus=%u extra_origins=%u extra_point=%u "
             "origin=(%.3f %.3f %.3f) point=(%.3f %.3f %.3f) "
             "scale=%.4f distance_before=%.4g distance_after=%.4g source=%u changed=%u",
             static_cast<unsigned long long>(tick), static_cast<unsigned long long>(lastBuild),
             GetCurrentThreadId(), id, static_cast<unsigned long long>(caller - 5),
             originMode, focusMode, extraOrigins, static_cast<unsigned>(extraPoint),
             origin.lane[0], origin.lane[1], origin.lane[2], point->lane[0], point->lane[1], point->lane[2],
             scale, before, *best, *source, static_cast<unsigned>(changed));
    return changed;
}

void BindLodTrace(std::uintptr_t base, std::size_t size) {
    char idText[9]{};
    const auto length = GetEnvironmentVariableA("TWINPORT_LOD_TRACE_ECS", idText, sizeof(idText));
    if (!length) return;
    unsigned id = 0;
    lodTracePlayer = std::strcmp(idText, "player") == 0 && playerPedGlobal;
    if (!lodTracePlayer && (length != 8 || std::strspn(idText, "0123456789abcdefABCDEF") != 8 ||
        sscanf_s(idText, "%8x", &id) != 1)) {
        SHVI_LOG("coop lod: TWINPORT_LOD_TRACE_ECS needs eight hexadecimal digits without a prefix");
        return;
    }

    constexpr std::uint8_t query[]{0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0x80, 0, 0, 0};
    constexpr std::uint8_t primaryCall[]{0xE8, 0x60, 0x90, 0x4A, 0x01};
    constexpr std::uint8_t extraCall[]{0xE8, 0x46, 0x8F, 0x4A, 0x01};
    const auto matches = [base](std::uintptr_t rva, const auto& bytes) {
        return std::memcmp(reinterpret_cast<const void*>(base + rva), bytes, sizeof(bytes)) == 0;
    };
    if (size < kLodExtraOriginsRva + sizeof(std::uint32_t) ||
        !matches(kLodQueryRva, query) ||
        !matches(kLodQueryPrimaryCallRva, primaryCall) ||
        !matches(kLodQueryExtraCallRva, extraCall)) {
        SHVI_LOG("coop lod: LOD query signature mismatch");
        return;
    }

    auto* entry = reinterpret_cast<void*>(base + kLodQueryRva);
    void* trampoline = nullptr;
    const auto status = MH_CreateHook(entry, reinterpret_cast<void*>(&TraceLodQuery), &trampoline);
    if (status != MH_OK) {
        SHVI_LOG("coop lod: LOD trace could not create hook (%d)", static_cast<int>(status));
        return;
    }
    originalLodQuery = reinterpret_cast<LodQuery>(trampoline);
    lodTraceEntity = id;
    lodTraceLines.store(0, std::memory_order_relaxed);
    const auto enabled = MH_EnableHook(entry);
    if (enabled != MH_OK) {
        MH_RemoveHook(entry);
        SHVI_LOG("coop lod: LOD trace could not enable hook (%d)", static_cast<int>(enabled));
        return;
    }
    lodTraceInstalled = true;
    SHVI_LOG("coop lod: trace enabled for ECS %08X, limit 2048 queries", id);
}

void Bind(EngineTable& table, std::uintptr_t base, std::size_t size) {
    constexpr std::uint8_t framePrefix[]{0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x53,
                                         0x48, 0x81, 0xEC, 0x00, 0x01, 0x00, 0x00};
    constexpr std::uint8_t scenePrefix[]{0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0xA0, 0x01, 0x00, 0x00};
    constexpr std::uint8_t frustumPrefix[]{0x48, 0x81, 0xEC, 0xA8, 0x00, 0x00, 0x00};
    constexpr std::uint8_t applyPrefix[]{0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x53,
                                         0x48, 0x81, 0xEC, 0x90, 0x01, 0x00, 0x00};
    constexpr std::uint8_t prepareCall[]{0xE8, 0x0A, 0x4E, 0x74, 0x00};
    constexpr std::uint8_t frustumCall[]{0xE8, 0x67, 0x00, 0x00, 0x00};
    constexpr std::uint8_t publishCall[]{0xE8, 0xE5, 0x05, 0xE5, 0xFB};
    constexpr std::uint8_t lensPrefix[]{0x48, 0x83, 0xEC, 0x28, 0xC5, 0xFA, 0x59, 0x05};
    constexpr std::uint8_t sceneCameraPrefix[]{0x56, 0x57, 0x48, 0x81, 0xEC, 0xF8, 0x00, 0x00, 0x00};
    constexpr std::uint8_t sceneCameraCall[]{0xE8, 0x8B, 0x51, 0x2E, 0x00};
    constexpr std::uint8_t sceneCameraCopy[]{0xE8, 0x81, 0xD8, 0x45, 0x04};
    constexpr std::uint8_t updateControlPrefix[]{0x56, 0x57, 0x48, 0x83, 0xEC, 0x38, 0x48, 0x89, 0xCE};
    constexpr std::uint8_t updateControlSceneLoad[]{0xC5, 0xFA, 0x10, 0x05, 0x44, 0xF2, 0xEC, 0x09};
    const auto matches = [base](std::uintptr_t rva, const auto& bytes) {
        return std::memcmp(reinterpret_cast<const void*>(base + rva), bytes, sizeof(bytes)) == 0;
    };
    if (size < kSceneHeadingRva + sizeof(float) ||
        !matches(kBuildFrameRva, framePrefix) || !matches(kPrepareSceneRva, scenePrefix) ||
        !matches(kBuildFrustumRva, frustumPrefix) || !matches(kApplyViewRva, applyPrefix) ||
        !matches(kPrepareSceneCallRva, prepareCall) || !matches(kBuildFrustumCallRva, frustumCall) ||
        !matches(kPublishCallRva, publishCall) || !matches(kSceneLensScaleRva, lensPrefix) ||
        !matches(kPublishSceneCameraRva, sceneCameraPrefix) ||
        !matches(kPublishSceneCameraCallRva, sceneCameraCall) ||
        !matches(kCopySceneCameraCallRva, sceneCameraCopy) ||
        !matches(kUpdatePlayerControlCamRva, updateControlPrefix) ||
        !matches(kUpdatePlayerControlCamSceneLoadRva, updateControlSceneLoad)) {
        SHVI_LOG("coop camera: gameplay frame signature mismatch");
        return;
    }

    imageBase = base;
    char sceneMode[16]{};
    const auto sceneModeLength = GetEnvironmentVariableA("TWINPORT_SCENE_CAMERA", sceneMode, sizeof(sceneMode));
    sceneCameraSecond = !(sceneModeLength > 0 && sceneModeLength < sizeof(sceneMode) && std::strcmp(sceneMode, "first") == 0);
    if (!sceneCameraSecond) SHVI_LOG("coop camera: TWINPORT_SCENE_CAMERA=first, the scene camera stays the first view's");
    // ApplyView's reads of the last camera: lea r15,[rsi+830h] and test byte [rsi+8A0h],8.
    constexpr std::uint8_t lastPoseLoad[]{0x4C, 0x8D, 0xBE, 0x30, 0x08, 0x00, 0x00};
    constexpr std::uint8_t lastValidTest[]{0xF6, 0x86, 0xA0, 0x08, 0x00, 0x00, 0x08};
    constexpr std::uint8_t lastLensStore[]{0xC5, 0xFB, 0x11, 0x86, 0x80, 0x08, 0x00, 0x00};
    viewHistoryKnown = matches(kApplyViewRva + 0x45A, lastPoseLoad) && matches(kApplyViewRva + 0x4C6, lastValidTest) &&
                       matches(kApplyViewRva + 0x5AE, lastLensStore);
    SHVI_LOG("coop camera: last camera kept per view %s",
             viewHistoryKnown ? "(motion vectors of each view)" : "unavailable, signature mismatch");
    const auto createHook = [base](std::uintptr_t rva, auto detour, auto& original) {
        void* trampoline = nullptr;
        const auto result = MH_CreateHook(reinterpret_cast<void*>(base + rva),
                                          reinterpret_cast<void*>(detour), &trampoline);
        original = reinterpret_cast<decltype(detour)>(trampoline);
        if (result != MH_OK) {
            SHVI_LOG("coop camera: could not hook RVA %llX (%s)",
                     static_cast<unsigned long long>(rva), MH_StatusToString(result));
        }
        return result;
    };
    auto status = createHook(kBuildFrameRva, &BuildGameplayFrame, originalBuildFrame);
    if (status == MH_OK) status = createHook(kPrepareSceneRva, &PrepareGameplayScene, originalPrepareScene);
    if (status == MH_OK) status = createHook(kBuildFrustumRva, &BuildGameplayFrustum, originalBuildFrustum);
    if (status == MH_OK) status = createHook(kApplyViewRva, &ApplyGameplayView, originalApply);
    if (status == MH_OK) status = createHook(kPublishSceneCameraRva, &PublishGameplaySceneCamera, originalPublishSceneCamera);
    if (status == MH_OK) status = createHook(kUpdatePlayerControlCamRva, &UpdateGameplayControlCamera, originalUpdatePlayerControlCam);
    if (status == MH_OK) status = MH_QueueEnableHook(reinterpret_cast<void*>(base + kPrepareSceneRva));
    if (status == MH_OK) status = MH_QueueEnableHook(reinterpret_cast<void*>(base + kBuildFrustumRva));
    if (status == MH_OK) status = MH_QueueEnableHook(reinterpret_cast<void*>(base + kApplyViewRva));
    if (status == MH_OK) status = MH_QueueEnableHook(reinterpret_cast<void*>(base + kBuildFrameRva));
    if (status == MH_OK) status = MH_QueueEnableHook(reinterpret_cast<void*>(base + kPublishSceneCameraRva));
    if (status == MH_OK) status = MH_QueueEnableHook(reinterpret_cast<void*>(base + kUpdatePlayerControlCamRva));
    if (status == MH_OK) status = MH_ApplyQueued();
    if (status != MH_OK) {
        for (const auto rva : {kBuildFrameRva, kPrepareSceneRva, kBuildFrustumRva, kApplyViewRva,
                               kPublishSceneCameraRva, kUpdatePlayerControlCamRva}) {
            MH_QueueDisableHook(reinterpret_cast<void*>(base + rva));
        }
        MH_ApplyQueued();
        SHVI_LOG("coop camera: gameplay frame hook failed (%d)", static_cast<int>(status));
        return;
    }

    BindLodTrace(base, size);

    table.Bind<std::int32_t(const CoopCameraView*, CoopCameraView*)>(
        EngineHash("VI_COOP_SCENE_CAMERA"), &Publish);
    tickView = reinterpret_cast<TickView>(GetProcAddress(GetModuleHandleW(nullptr), "vodka_coop_tick_view"));
    table.Bind<std::int32_t(const CoopCameraView*, std::int32_t)>(
        EngineHash("VI_COOP_SECOND_VIEW"), &PublishSecond);
    table.Bind<std::int32_t(std::int32_t)>(EngineHash("VI_COOP_VIEW_HISTORY"), &SetViewHistory);
    SHVI_LOG("coop camera: second view output %s", tickView ? "available" : "not offered by this runner");
    SHVI_LOG("coop camera: scene camera, control heading and viewport hooks installed");
}

void Disable() {
    Publish(nullptr, nullptr);
    if (tickView) PublishSecond(nullptr, 0);
    if (!imageBase) return;
    if (lodTraceInstalled) MH_QueueDisableHook(reinterpret_cast<void*>(imageBase + kLodQueryRva));
    for (const auto rva : {kBuildFrameRva, kPrepareSceneRva, kBuildFrustumRva, kApplyViewRva,
                           kPublishSceneCameraRva, kUpdatePlayerControlCamRva}) {
        MH_QueueDisableHook(reinterpret_cast<void*>(imageBase + rva));
    }
    MH_ApplyQueued();
}
} // namespace coop_camera
