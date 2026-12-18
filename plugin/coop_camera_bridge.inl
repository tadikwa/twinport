// Included by the ScriptHook VI GTA VI profile for build 1794606036.
#include <tlhelp32.h>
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

constexpr std::uintptr_t kReadSceneMatrixRva = 0x520BD90;
constexpr std::uintptr_t kReadSceneProviderRva = 0x3150D80;
constexpr std::uintptr_t kReadScenePositionRva = 0x4EC37C0;
constexpr std::uintptr_t kAudioPositionReadReturnRva = 0x10DFC77;
struct alignas(16) SceneMatrixReadback { float rows[4][4]; };
using ReadSceneMatrix = void (*)(SceneMatrixReadback*);
using ReadSceneProvider = bool (*)(const void*, const void*, SceneMatrixReadback*);
ReadSceneMatrix originalReadSceneMatrix = nullptr;
ReadSceneProvider originalReadSceneProvider = nullptr;
using ReadScenePosition = void (*)(float*);
ReadScenePosition originalReadScenePosition = nullptr;
std::atomic<unsigned> audioPositionTraceLines{0};
std::atomic<bool> traceSceneReadersInSplit{false};
std::atomic<bool> traceSceneReaders{false};
std::atomic<unsigned> sceneReaderTraceLines{0};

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
extern bool sharedLodActive;
void ClearSharedLodView(bool reset);
std::uint64_t secondOnFrame = 0;
std::uint32_t secondPeriod = 3;
std::atomic<bool> observedSecondView{false};
float lodSecondCamera[3]{};  // labs LOD trace: P2's camera position, last published
std::atomic<bool> lodSecondCameraSet{false};
// The update side's scene camera also takes the second pose on the ticks that render it: hair strands
// and other camera-dependent work are prepared from it, so without it view 2 shows view 1's hair LOD.
// TWINPORT_SCENE_CAMERA=first restores the Alpha 3 behaviour for comparison.
bool sceneCameraSecond = true;
bool audioCameraTrace = false;
std::atomic<unsigned> audioCameraLines{0};
LARGE_INTEGER audioCameraQpcFrequency{};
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
thread_local int decorBuildThreadView = -1;
bool discoverDecorPlayers = false;
void BeginDecorDiscovery(std::uint64_t frame, int view);
void EndDecorDiscovery();
std::int32_t PublishLocalPed(std::uint64_t object);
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
        for (int n = 0; n < 3; ++n) lodSecondCamera[n] = view->pose[3][n];  // labs LOD trace
        lodSecondCameraSet.store(true, std::memory_order_relaxed);
    }
    hasSecondView = view != nullptr;
    if (!view) PublishLocalPed(0);
    if (!view && sharedLodActive) ClearSharedLodView(true);
    ReleaseSRWLockExclusive(&viewLock);
    return SHVI_OK;
}

void SetPose(EngineCameraPose& pose, const CoopCameraView& view) {
    std::memcpy(pose.axes, view.pose, sizeof(pose.axes));
    const auto& position = view.pose[3];
    pose.position = gta6::ecs::Encode({position[0], position[1], position[2]});
}

// Beta 3, split-screen LOD. The engine measures every entity's LOD distance from one origin, the camera
// published on that tick, so in split each entity's request alternated between P1's and P2's distance
// (trace: Jason at 2 m, then 87 m, every other tick). Each tick records both players' cameras; the bounds
// distance of the main LOD query then takes the nearer one (same metric, same factor). Thresholds,
// hysteresis and the ECS commit stay native. TWINPORT_LOD_MIN=0 turns it off.
SRWLOCK lodCameraLock = SRWLOCK_INIT;
float lodCamera[2][3]{};
std::uint64_t lodCameraFrame[2]{}, lodLatestFrame = 0;
constexpr std::uint64_t kLodCameraMaxAge = 8;

void RecordLodCameras(std::uint64_t frame, const float* first, const float* second) {
    AcquireSRWLockExclusive(&lodCameraLock);
    lodLatestFrame = frame;
    const float* sources[2]{first, second};
    for (int n = 0; n < 2; ++n) {
        if (!sources[n]) continue;
        std::memcpy(lodCamera[n], sources[n], sizeof(lodCamera[n]));
        lodCameraFrame[n] = frame;
    }
    ReleaseSRWLockExclusive(&lodCameraLock);
}

// Beta 3, split-screen LOD of the scene's entities (characters included). 0x7A340 measures each entity
// from the render camera block 0x9A62E00, which PrepareScene fills for the view of the tick, and derives
// its distance, screen size and detail level. In split the block alternates between P1's and P2's camera,
// so the far view lowered the detail the near view needs. Each view's block is kept after PrepareScene;
// an entity nearer to the other view's camera is measured from that block. TWINPORT_LOD_NEAR=0 turns it off.
constexpr std::uintptr_t kCameraBlockRva = 0x9A62E00;
constexpr std::size_t kCameraBlockSize = 0x180;
struct alignas(16) CameraBlock { std::uint8_t bytes[kCameraBlockSize]; };
SRWLOCK viewCameraLock = SRWLOCK_INIT;
CameraBlock viewCamera[2]{};
std::uint64_t viewCameraFrame[2]{};
std::atomic<std::uint64_t> latestBuiltFrame{0};
int currentSplitView = -1;  // the frame-building thread's view while split is on, else -1
bool entityLodEnabled = false, keepViewCameras = false;
bool sharedLodActive = false;
#include "coop_shared_lod.inl"

void (*pedLodProbe)(int view) = nullptr;  // labs trace, set when the LOD trace is on

void KeepViewCamera() {
    if (pedLodProbe) pedLodProbe(currentSplitView);
    if (currentSplitView < 0 || !keepViewCameras) return;
    AcquireSRWLockExclusive(&viewCameraLock);
    std::memcpy(&viewCamera[currentSplitView], reinterpret_cast<const void*>(imageBase + kCameraBlockRva),
                kCameraBlockSize);
    viewCameraFrame[currentSplitView] = latestBuiltFrame.load(std::memory_order_relaxed);
    ReleaseSRWLockExclusive(&viewCameraLock);
}

// The scene publisher is observed here; these samples are not listener data.
void TraceAudioSceneCamera(std::uint64_t frame, const EngineCameraPose& p1, const EngineCameraPose& published,
                           const EngineCameraPose& p2, bool second) {
    if (!audioCameraTrace || audioCameraLines.fetch_add(1, std::memory_order_relaxed) >= 1800) return;
    LARGE_INTEGER qpc{};
    QueryPerformanceCounter(&qpc);
    const auto a = gta6::ecs::Decode(p1.position);
    const auto b = gta6::ecs::Decode(published.position);
    const auto c = gta6::ecs::Decode(p2.position);
    SHVI_LOG("coop audio camera: f=%llu qpc=%lld ms=%llu tid=%lu scene=P%d "
             "p1=(%.3f %.3f %.3f) p1_axis1=(%.4f %.4f %.4f) p1_axis2=(%.4f %.4f %.4f) "
             "published=(%.3f %.3f %.3f) axis1=(%.4f %.4f %.4f) axis2=(%.4f %.4f %.4f) "
             "p2=(%.3f %.3f %.3f) p2_axis1=(%.4f %.4f %.4f) p2_axis2=(%.4f %.4f %.4f)",
             static_cast<unsigned long long>(frame), static_cast<long long>(qpc.QuadPart),
             static_cast<unsigned long long>(GetTickCount64()), GetCurrentThreadId(), second ? 2 : 1,
             a.x, a.y, a.z, p1.axes[1][0], p1.axes[1][1], p1.axes[1][2], p1.axes[2][0], p1.axes[2][1], p1.axes[2][2],
             b.x, b.y, b.z, published.axes[1][0], published.axes[1][1], published.axes[1][2],
             published.axes[2][0], published.axes[2][1], published.axes[2][2],
             c.x, c.y, c.z, p2.axes[1][0], p2.axes[1][1], p2.axes[1][2],
             p2.axes[2][0], p2.axes[2][1], p2.axes[2][2]);
}

// Readback format: these two native getters decode the packed final row to
// floating point. The caller and QPC distinguish consumers of the shared pose.
void LogSceneReader(std::uintptr_t reader, std::uintptr_t caller, const SceneMatrixReadback* out) {
    if (!out || !traceSceneReadersInSplit.load(std::memory_order_relaxed)) return;
    if (sceneReaderTraceLines.load(std::memory_order_relaxed) >= 4096) return;
    const auto frame = latestBuiltFrame.load(std::memory_order_relaxed);
    struct Sample { std::uintptr_t reader, caller; std::uint64_t frame; };
    thread_local Sample samples[64]{};
    auto& sample = samples[((caller >> 4) ^ (caller >> 11) ^ reader) & 63];
    if (sample.reader == reader && sample.caller == caller && sample.frame == frame) return;
    sample = {reader, caller, frame};
    if (sceneReaderTraceLines.fetch_add(1, std::memory_order_relaxed) >= 4096) return;
    LARGE_INTEGER qpc{};
    QueryPerformanceCounter(&qpc);
    const auto& up = out->rows[1];
    const auto& backward = out->rows[2];
    const auto& position = out->rows[3];
    SHVI_LOG("coop scene read: getter=%llX caller=%llX built_f=%llu qpc=%lld tid=%lu "
             "pos=(%.4f,%.4f,%.4f) up=(%.4f,%.4f,%.4f) back=(%.4f,%.4f,%.4f)",
             static_cast<unsigned long long>(reader), static_cast<unsigned long long>(caller - imageBase),
             static_cast<unsigned long long>(frame), static_cast<long long>(qpc.QuadPart), GetCurrentThreadId(),
             position[0], position[1], position[2], up[0], up[1], up[2],
             backward[0], backward[1], backward[2]);
}

void TraceSceneMatrixRead(SceneMatrixReadback* out) {
    originalReadSceneMatrix(out);
    LogSceneReader(kReadSceneMatrixRva, reinterpret_cast<std::uintptr_t>(_ReturnAddress()), out);
}

bool TraceSceneProviderRead(const void* provider, const void* input, SceneMatrixReadback* out) {
    const bool success = originalReadSceneProvider(provider, input, out);
    if (success) LogSceneReader(kReadSceneProviderRva, reinterpret_cast<std::uintptr_t>(_ReturnAddress()), out);
    return success;
}

void TraceAudioPositionRead(float* out) {
    originalReadScenePosition(out);
    if (!out || reinterpret_cast<std::uintptr_t>(_ReturnAddress()) != imageBase + kAudioPositionReadReturnRva ||
        !traceSceneReadersInSplit.load(std::memory_order_relaxed) ||
        audioPositionTraceLines.fetch_add(1, std::memory_order_relaxed) >= 1024) return;
    LARGE_INTEGER qpc{};
    QueryPerformanceCounter(&qpc);
    SHVI_LOG("coop scene read position: getter=4EC37C0 caller=10DFC77 built_f=%llu qpc=%lld tid=%lu "
             "pos=(%.4f,%.4f,%.4f)", static_cast<unsigned long long>(latestBuiltFrame.load(std::memory_order_relaxed)),
             static_cast<long long>(qpc.QuadPart), GetCurrentThreadId(), out[0], out[1], out[2]);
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
    const bool split = !haveView && hasSecondView && tickView;
    float secondCamera[3]{};
    if (split) std::memcpy(secondCamera, secondView.pose[3], sizeof(secondCamera));
    const bool secondNext = split && sceneCameraSecond && (gameplayFrame + 1) % secondPeriod == 0;
    if (secondNext || (split && audioCameraTrace)) view = secondView;
    const auto nextFrame = gameplayFrame + 1;
    ReleaseSRWLockShared(&viewLock);
    if (traceSceneReaders.load(std::memory_order_relaxed))
        traceSceneReadersInSplit.store(split, std::memory_order_relaxed);
    {   // every tick, so the recorded cameras go stale as soon as the split ends
        const auto own = gta6::ecs::Decode(input->pose.position);
        const float first[3]{own.x, own.y, own.z};
        RecordLodCameras(nextFrame, split && !secondNext ? first : nullptr, split ? secondCamera : nullptr);
    }
    if (secondNext) {
        EngineCameraInput adjusted = *input;
        SetPose(adjusted.pose, view);
        adjusted.fovDegrees = view.fovDegrees;
        TraceAudioSceneCamera(nextFrame, input->pose, adjusted.pose, adjusted.pose, true);
        originalPublishSceneCamera(&adjusted);
        sceneSecondFrame = nextFrame;
        return;
    }
    if (!haveView) {
        if (split && audioCameraTrace) {
            EngineCameraPose secondPose{};
            SetPose(secondPose, view);
            TraceAudioSceneCamera(nextFrame, input->pose, input->pose, secondPose, false);
        }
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
    const auto builtFrame = gameplayFrame;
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
    const int previousSplitView = currentSplitView;
    currentSplitView = secondOn ? (second ? 1 : 0) : -1;
    const int previousDecorView = decorBuildThreadView;
    decorBuildThreadView = currentSplitView;
    latestBuiltFrame.store(builtFrame, std::memory_order_relaxed);
    if (sharedLodActive) ClearSharedLodView(!secondOn);
    if (discoverDecorPlayers) BeginDecorDiscovery(builtFrame, currentSplitView);
    originalBuildFrame();
    if (discoverDecorPlayers) EndDecorDiscovery();
    currentFrame = previousFrame;
    currentHistory = previousHistory;
    currentSplitView = previousSplitView;
    decorBuildThreadView = previousDecorView;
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

void PrepareGameplaySceneView(const EngineCameraPose*, float, float, const RenderVector*);

void PrepareGameplayScene(const EngineCameraPose* pose, float fov, float lensScale, const RenderVector* focus) {
    if (reinterpret_cast<std::uintptr_t>(_ReturnAddress()) == imageBase + kPrepareSceneCallRva + 5) {
        PrepareGameplaySceneView(pose, fov, lensScale, focus);
        KeepViewCamera();
        if (sharedLodActive) SetSharedLodView(currentSplitView, latestBuiltFrame.load(std::memory_order_relaxed));
        return;
    }
    originalPrepareScene(pose, fov, lensScale, focus);
}

void PrepareGameplaySceneView(const EngineCameraPose* pose, float fov, float lensScale, const RenderVector* focus) {
    if (!currentFrame) {
        RenderVector crossed{};
        {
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
std::atomic<std::uintptr_t> lodNear[32]{};
std::atomic<std::uint32_t> lodNearestToPed{~0u};
std::atomic<std::uint32_t> lodOriginP2{0}, lodOriginOther{0};

constexpr std::uintptr_t kLodBoundsRva = 0x51ED0A0;
using LodBounds = float (*)(std::uintptr_t, const RenderVector*);
bool lodMinEnabled = false, lodTraceEnabled = false;
std::atomic<std::uint32_t> lodMinApplied{0};

// The main candidate of 0x51ECDE0 (extra_point = 0) is 0x51ED0A0(entity, origin) / scale, appended to the
// candidate list then kept in *best if smaller. Measured from the other player's camera too, the nearer
// distance replaces that candidate and *best, as if the helper had returned it. Native when not split.
bool NearestLodQuery(std::uintptr_t taggedEntity, const RenderVector* point, float scale, float* best,
                     void* candidates, std::uint32_t* source, std::uint8_t extraPoint) {
    std::uint32_t slot = 0;
    if (candidates) std::memcpy(&slot, static_cast<const std::uint8_t*>(candidates) + 4, sizeof(slot));
    const float before = *best;
    const bool changed = originalLodQuery(taggedEntity, point, scale, best, candidates, source, extraPoint);
    if (extraPoint || !candidates || !(scale > 0.0f) || !std::isfinite(scale)) return changed;

    RenderVector origin{}, cameras[2]{};
    AcquireSRWLockShared(&lodCameraLock);
    const bool fresh = lodCameraFrame[0] && lodCameraFrame[1] &&
                       lodLatestFrame - lodCameraFrame[0] <= kLodCameraMaxAge &&
                       lodLatestFrame - lodCameraFrame[1] <= kLodCameraMaxAge;
    for (int n = 0; fresh && n < 2; ++n) std::memcpy(cameras[n].lane, lodCamera[n], sizeof(lodCamera[n]));
    ReleaseSRWLockShared(&lodCameraLock);
    std::uint32_t count = 0;
    std::memcpy(&count, static_cast<const std::uint8_t*>(candidates) + 4, sizeof(count));
    if (!fresh || count <= slot) return changed;  // the engine appended no candidate for the main origin
    std::memcpy(&origin, reinterpret_cast<const void*>(imageBase + kLodOriginRva), sizeof(origin));
    for (auto& camera : cameras) camera.lane[3] = origin.lane[3];

    const auto bounds = reinterpret_cast<LodBounds>(imageBase + kLodBoundsRva);
    float nearest = INFINITY;
    for (auto& camera : cameras) {
        const float dx = camera.lane[0] - origin.lane[0], dy = camera.lane[1] - origin.lane[1],
                    dz = camera.lane[2] - origin.lane[2];
        if (dx * dx + dy * dy + dz * dz < 0.0625f) continue;  // the native origin, already measured
        const float distance = bounds(taggedEntity, &camera) / scale;
        if (distance < nearest) nearest = distance;
    }
    auto* entry = reinterpret_cast<float*>(static_cast<std::uint8_t*>(candidates) + 8 + 4 * std::size_t{slot});
    if (!(nearest < *entry)) return changed;
    *entry = nearest;
    if (nearest < *best) {
        *best = nearest;
        *source = 0;  // the main origin's index, as the engine writes it for this candidate
    }
    if (lodTraceEnabled) lodMinApplied.fetch_add(1, std::memory_order_relaxed);
    return before > *best;
}

bool TraceLodQuery(std::uintptr_t caller, std::uintptr_t taggedEntity, const RenderVector* point, float scale,
                   float* best, void* candidates, std::uint32_t* source, std::uint8_t extraPoint);

// The query as the game gets it through the hook: the nearest-camera rule when enabled, else native.
bool RunLodQuery(std::uintptr_t caller, std::uintptr_t taggedEntity, const RenderVector* point, float scale,
                 float* best, void* candidates, std::uint32_t* source, std::uint8_t extraPoint) {
    if (lodMinEnabled && caller == kLodQueryPrimaryCallRva + 5 && best && source)
        return NearestLodQuery(taggedEntity, point, scale, best, candidates, source, extraPoint);
    return originalLodQuery(taggedEntity, point, scale, best, candidates, source, extraPoint);
}

bool LodQueryHook(std::uintptr_t taggedEntity, const RenderVector* point, float scale, float* best,
                  void* candidates, std::uint32_t* source, std::uint8_t extraPoint) {
    const auto caller = reinterpret_cast<std::uintptr_t>(_ReturnAddress()) - imageBase;
    return (lodTraceEnabled ? TraceLodQuery : RunLodQuery)(caller, taggedEntity, point, scale, best, candidates,
                                                            source, extraPoint);
}

bool TraceLodQuery(std::uintptr_t caller, std::uintptr_t taggedEntity, const RenderVector* point, float scale,
                   float* best, void* candidates, std::uint32_t* source, std::uint8_t extraPoint) {
    const auto entity = taggedEntity & ~std::uintptr_t{0xF};
    {   // labs: a summary every 5 s, to see whether the hook fires and why the filter matches nothing
        static std::atomic<std::uint64_t> next{0};
        static std::atomic<std::uint32_t> all{0}, primary{0}, extra{0}, matched{0};
        static std::atomic<std::uintptr_t> otherCaller{0}, sampleEntity{0};
        all.fetch_add(1, std::memory_order_relaxed);
        if (caller == kLodQueryPrimaryCallRva + 5) {
            primary.fetch_add(1, std::memory_order_relaxed);
            sampleEntity.store(entity, std::memory_order_relaxed);
        } else if (caller == kLodQueryExtraCallRva + 5) {
            extra.fetch_add(1, std::memory_order_relaxed);
        } else {
            otherCaller.store(caller, std::memory_order_relaxed);
        }
        std::uintptr_t ped = 0;
        if (playerPedGlobal) std::memcpy(&ped, reinterpret_cast<const void*>(playerPedGlobal), sizeof(ped));
        if (ped && entity == ped) matched.fetch_add(1, std::memory_order_relaxed);
        const auto now = GetTickCount64();
        auto due = next.load(std::memory_order_relaxed);
        if (now >= due && next.compare_exchange_strong(due, now + 5000)) {
            std::uint32_t pedId = 0, sampleId = 0;
            const auto sample = sampleEntity.load(std::memory_order_relaxed);
            if (ped) std::memcpy(&pedId, reinterpret_cast<const void*>(ped + 0x9C), sizeof(pedId));
            if (sample) std::memcpy(&sampleId, reinterpret_cast<const void*>(sample + 0x9C), sizeof(sampleId));
            SHVI_LOG("coop lod: summary calls=%u primary=%u extra=%u other_caller=%llX ped=%p ped_id=%08X "
                     "ped_matched=%u sample=%p sample_id=%08X lines=%u origin_p2=%u origin_other=%u "
                     "p2cam=(%.1f %.1f %.1f) min_applied=%u nearest_to_ped_mm=%u",
                     all.exchange(0), primary.exchange(0), extra.exchange(0),
                     static_cast<unsigned long long>(otherCaller.load()), reinterpret_cast<void*>(ped), pedId,
                     matched.exchange(0), reinterpret_cast<void*>(sample), sampleId, lodTraceLines.load(),
                     lodOriginP2.exchange(0), lodOriginOther.exchange(0), lodSecondCamera[0], lodSecondCamera[1],
                     lodSecondCamera[2], lodMinApplied.exchange(0), lodNearestToPed.exchange(~0u));
        }
    }
    if ((caller != kLodQueryPrimaryCallRva + 5 && caller != kLodQueryExtraCallRva + 5) ||
        !entity || !point || !best || !source || lodTraceLines.load(std::memory_order_relaxed) >= kLodTraceLimit) {
        return RunLodQuery(caller, taggedEntity, point, scale, best, candidates, source, extraPoint);
    }

    std::uint32_t id = 0;
    std::memcpy(&id, reinterpret_cast<const void*>(entity + 0x9C), sizeof(id));
    // The query runs on render-world entities (ECS world 4), not on the CPed (world 3): "player" follows
    // the entities near the origin while that origin is not P2's camera and the entity is far from P2.
    RenderVector liveOrigin{};
    std::memcpy(&liveOrigin, reinterpret_cast<const void*>(imageBase + kLodOriginRva), sizeof(liveOrigin));
    const float* p2 = lodSecondCamera;  // racy copy, diagnostics only
    const auto dist = [](const float* a, const float* b) {
        return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
    };
    const bool haveP2 = lodSecondCameraSet.load(std::memory_order_relaxed);
    const bool originIsP2 = haveP2 && dist(liveOrigin.lane, p2) < 0.5f;
    (originIsP2 ? lodOriginP2 : lodOriginOther).fetch_add(1, std::memory_order_relaxed);
    bool tracked = id == lodTraceEntity && id;
    if (lodTracePlayer) {
        for (const auto& slot : lodNear) tracked |= slot.load(std::memory_order_relaxed) == entity;
        std::uintptr_t ped = 0;
        if (playerPedGlobal) std::memcpy(&ped, reinterpret_cast<const void*>(playerPedGlobal), sizeof(ped));
        float pedAt[3]{INFINITY, INFINITY, INFINITY};
        if (ped) {
            gta6::ecs::PackedPosition packed{};
            std::memcpy(&packed, reinterpret_cast<const void*>(ped + gta6::ecs::object::kPosition), sizeof(packed));
            const auto p = gta6::ecs::Decode(packed);
            pedAt[0] = p.x, pedAt[1] = p.y, pedAt[2] = p.z;
        }
        // the player's own render entities: their point lies on the CPed's position
        {   // labs: the closest queried point to the player ped over the summary period (millimetres)
            const float d = dist(point->lane, pedAt);
            const auto mm = d < 1.0e6f ? static_cast<std::uint32_t>(d * 1000.0f) : ~0u;
            auto seen = lodNearestToPed.load(std::memory_order_relaxed);
            while (mm < seen && !lodNearestToPed.compare_exchange_weak(seen, mm)) {}
        }
        if (!tracked && haveP2 && dist(point->lane, pedAt) < 1.0f && dist(point->lane, p2) > 15.0f) {
            for (auto& slot : lodNear) {
                std::uintptr_t empty = 0;
                if (slot.compare_exchange_strong(empty, entity)) {
                    SHVI_LOG("coop lod: following entity %p ecs=%08X at %.2f m from the player ped, %.1f m from the "
                             "origin", reinterpret_cast<void*>(entity), id, dist(point->lane, pedAt),
                             dist(point->lane, liveOrigin.lane));
                    tracked = true;
                    break;
                }
            }
        }
    }
    const auto tick = GetTickCount64();
    if (!tracked) return RunLodQuery(caller, taggedEntity, point, scale, best, candidates, source, extraPoint);
    if (lodTraceInBurst.load(std::memory_order_relaxed) >= 64) {
        if (tick < lodTraceNextBurst.load(std::memory_order_relaxed))
            return RunLodQuery(caller, taggedEntity, point, scale, best, candidates, source, extraPoint);
        lodTraceInBurst.store(0, std::memory_order_relaxed);
    }
    if (lodTraceInBurst.fetch_add(1, std::memory_order_relaxed) == 63)
        lodTraceNextBurst.store(tick + 5000, std::memory_order_relaxed);
    if (lodTraceLines.fetch_add(1, std::memory_order_relaxed) >= kLodTraceLimit) {
        return RunLodQuery(caller, taggedEntity, point, scale, best, candidates, source, extraPoint);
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
    const bool changed = RunLodQuery(caller, taggedEntity, point, scale, best, candidates, source, extraPoint);
    SHVI_LOG("coop lod: tick=%llu latest_build=%llu tid=%lu ecs=%08X call=%llX "
             "mode=%u focus=%u extra_origins=%u extra_point=%u "
             "origin=(%.3f %.3f %.3f) point=(%.3f %.3f %.3f) "
             "scale=%.4f distance_before=%.4g distance_after=%.4g source=%u changed=%u "
             "origin_is_p2=%u point_to_p2cam=%.1f",
             static_cast<unsigned long long>(tick), static_cast<unsigned long long>(lastBuild),
             GetCurrentThreadId(), id, static_cast<unsigned long long>(caller - 5),
             originMode, focusMode, extraOrigins, static_cast<unsigned>(extraPoint),
             origin.lane[0], origin.lane[1], origin.lane[2], point->lane[0], point->lane[1], point->lane[2],
             scale, before, *best, *source, static_cast<unsigned>(changed),
             static_cast<unsigned>(originIsP2), haveP2 ? dist(point->lane, p2) : -1.0f);
    return changed;
}

// Labs (trace only): the level the selector 0x4E6F7B0 returns for a followed entity, and the levels the
// update state keeps (+0x4AC applied, +0x4B0 bounded, +0x4B4 after transition), with the player ped's distance.
constexpr std::uintptr_t kLodSelectRva = 0x4E6F7B0;
using LodSelect = int (*)(std::uint8_t*, std::uintptr_t, float, float);
LodSelect originalLodSelect = nullptr;
bool lodSelectInstalled = false;

void LogDecorGeometry(const std::uint8_t* state, std::uintptr_t entity, float distance, int selected);
float StableDecorDistance(const std::uint8_t* state, std::uintptr_t taggedEntity, float distance,
                          float factor, std::uintptr_t caller);
void ObserveDecorDiscovery(const std::uint8_t* state, std::uintptr_t entity, float distance,
                           float factor, int selected, std::uintptr_t caller);
void ObserveDecorUpdateSelection(const std::uint8_t* state, std::uintptr_t entity, std::uintptr_t caller,
                                 float distance, float effective, float factor, int level);
int TraceLodSelect(std::uint8_t* state, std::uintptr_t taggedEntity, float distance, float factor) {
    const auto caller = reinterpret_cast<std::uintptr_t>(_ReturnAddress());
    const auto effective = StableDecorDistance(state, taggedEntity, distance, factor, caller);
    const int level = originalLodSelect(state, taggedEntity, effective, factor);
    const auto entity = taggedEntity & ~std::uintptr_t{0xF};
    ObserveDecorUpdateSelection(state, entity, caller, distance, effective, factor, level);
    if (discoverDecorPlayers) ObserveDecorDiscovery(state, entity, distance, factor, level, caller);
    LogDecorGeometry(state, entity, distance, level);
    bool tracked = false;
    for (const auto& slot : lodNear) tracked |= entity && slot.load(std::memory_order_relaxed) == entity;
    static std::atomic<std::uint64_t> next{0};
    const auto now = GetTickCount64();
    auto due = next.load(std::memory_order_relaxed);
    if (!tracked || !state || now < due || !next.compare_exchange_strong(due, now + 100)) return level;
    std::int32_t applied = 0, bounded = 0, shown = 0;
    std::uint32_t id = 0;
    std::memcpy(&applied, state + 0x4AC, sizeof(applied));
    std::memcpy(&bounded, state + 0x4B0, sizeof(bounded));
    std::memcpy(&shown, state + 0x4B4, sizeof(shown));
    std::memcpy(&id, reinterpret_cast<const void*>(entity + 0x9C), sizeof(id));
    gta6::ecs::PackedPosition packed{};
    std::memcpy(&packed, reinterpret_cast<const void*>(entity + gta6::ecs::object::kPosition), sizeof(packed));
    const auto at = gta6::ecs::Decode(packed);
    float pedDistance = -1.0f;
    std::uintptr_t ped = 0;
    if (playerPedGlobal) std::memcpy(&ped, reinterpret_cast<const void*>(playerPedGlobal), sizeof(ped));
    if (ped) {
        std::memcpy(&packed, reinterpret_cast<const void*>(ped + gta6::ecs::object::kPosition), sizeof(packed));
        const auto p = gta6::ecs::Decode(packed);
        pedDistance = std::sqrt((p.x - at.x) * (p.x - at.x) + (p.y - at.y) * (p.y - at.y) + (p.z - at.z) * (p.z - at.z));
    }
    SHVI_LOG("coop lod: select ecs=%08X distance=%.2f factor=%.3f level=%d applied=%d bounded=%d shown=%d "
             "to_player_ped=%.2f", id, distance, factor, level, applied, bounded, shown, pedDistance);
    return level;
}

// 0x7A340(camera, settings, kind, entity): entity+0x10 is its world position, the camera's is at +0.
constexpr std::uintptr_t kEntityLodRva = 0x7A340;
using EntityLod = void (*)(const void*, void*, std::uint32_t, std::uint8_t*);
EntityLod originalEntityLod = nullptr;
bool entityLodInstalled = false;
std::atomic<std::uint32_t> entityLodCalls{0}, entityLodSplit{0}, entityLodNearer{0}, entityLodNearestToPed{~0u};

float Distance2(const float* a, const float* b) {
    return (a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]);
}

bool PlayerPedPosition(float out[3]) {
    std::uintptr_t ped = 0;
    if (playerPedGlobal) std::memcpy(&ped, reinterpret_cast<const void*>(playerPedGlobal), sizeof(ped));
    if (!ped) return false;
    gta6::ecs::PackedPosition packed{};
    std::memcpy(&packed, reinterpret_cast<const void*>(ped + gta6::ecs::object::kPosition), sizeof(packed));
    const auto p = gta6::ecs::Decode(packed);
    out[0] = p.x, out[1] = p.y, out[2] = p.z;
    return true;
}

void TraceEntityLod(const std::uint8_t* entity, int liveView, float liveDistance, float otherDistance, bool nearer) {
    const auto now = GetTickCount64();
    static std::atomic<std::uint64_t> nextSummary{0}, nextLine{0};
    static std::atomic<std::uint32_t> lines{0};
    float ped[3]{};
    const bool havePed = PlayerPedPosition(ped);
    float at[3];
    std::memcpy(at, entity + 0x10, sizeof(at));
    const float toPed = havePed ? std::sqrt(Distance2(at, ped)) : INFINITY;
    {
        const auto mm = toPed < 1.0e6f ? static_cast<std::uint32_t>(toPed * 1000.0f) : ~0u;
        auto seen = entityLodNearestToPed.load(std::memory_order_relaxed);
        while (mm < seen && !entityLodNearestToPed.compare_exchange_weak(seen, mm)) {}
    }
    auto due = nextSummary.load(std::memory_order_relaxed);
    if (now >= due && nextSummary.compare_exchange_strong(due, now + 5000)) {
        SHVI_LOG("coop lod: entity summary calls=%u split=%u nearer=%u nearest_to_ped_mm=%u", entityLodCalls.exchange(0),
                 entityLodSplit.exchange(0), entityLodNearer.exchange(0), entityLodNearestToPed.exchange(~0u));
        // Labs: the player ped seen as a draw-list entity (0x25F7910 reads +0x28 handler, +0x30 type, +0x90 fade).
        std::uintptr_t pedObject = 0;
        if (playerPedGlobal) std::memcpy(&pedObject, reinterpret_cast<const void*>(playerPedGlobal), sizeof(pedObject));
        MEMORY_BASIC_INFORMATION info{};
        if (pedObject && VirtualQuery(reinterpret_cast<const void*>(pedObject), &info, sizeof(info)) &&
            info.State == MEM_COMMIT) {
            const auto* o = reinterpret_cast<const std::uint8_t*>(pedObject);
            std::uintptr_t archetype = 0, handler = 0, vtable = 0, compute = 0;
            std::memcpy(&archetype, o + 0x20, 8);
            std::memcpy(&handler, o + 0x28, 8);
            if (handler && VirtualQuery(reinterpret_cast<const void*>(handler), &info, sizeof(info)) &&
                info.State == MEM_COMMIT) {
                std::memcpy(&vtable, reinterpret_cast<const void*>(handler), 8);
                if (vtable - imageBase < 0x10000000) std::memcpy(&compute, reinterpret_cast<const void*>(vtable + 0x60), 8);
            }
            std::uint16_t lodBits = 0;
            std::memcpy(&lodBits, o + 0x96, 2);
            SHVI_LOG("coop lod: ped object %p archetype=%p handler=%p vtable_rva=%llX compute_rva=%llX type=%u "
                     "+34=%08X fade=%u +95=%02X +96=%04X",
                     o, reinterpret_cast<void*>(archetype), reinterpret_cast<void*>(handler),
                     static_cast<unsigned long long>(vtable ? vtable - imageBase : 0),
                     static_cast<unsigned long long>(compute ? compute - imageBase : 0), o[0x30],
                     *reinterpret_cast<const std::uint32_t*>(o + 0x34), o[0x90], o[0x95], lodBits);
        }
    }
    due = nextLine.load(std::memory_order_relaxed);
    if (!(toPed < 1.0f) || liveView < 0 || lines.load() >= 2000 || now < due ||
        !nextLine.compare_exchange_strong(due, now + 100)) {
        return;
    }
    ++lines;
    float level[6];
    std::memcpy(level, entity + 0x4C, sizeof(float));
    std::memcpy(level + 1, entity + 0x60, 4 * sizeof(float));
    std::memcpy(level + 5, entity + 0x70, sizeof(float));
    std::uint32_t bits = 0;
    std::memcpy(&bits, entity + 0x60, sizeof(bits));
    SHVI_LOG("coop lod: ped entity %p live_view=P%d live=%.1f other=%.1f nearer=%u | +4C=%.2f +60=%08X +64=%.3f "
             "+68=%.3f +6C=%.3f +70=%.3f +78=%u +84=%u +CA=%u +CB=%02X to_ped=%.2f",
             entity, liveView + 1, liveDistance, otherDistance, nearer ? 1u : 0u, level[0], bits, level[2], level[3],
             level[4], level[5], entity[0x78], entity[0x84], entity[0xCA], entity[0xCB], toPed);
}

// Labs: the ped's drawable LOD comes from 0x4E72600(handler, id) = component(id)+0x3B8 (0x4E726B0 finds it),
// not from the camera at draw time (0x3AF0B0). Log the player ped's value whenever it changes.
// Labs trace: a hardware write breakpoint (DR0) on the player ped's stored LOD byte, to name the code that writes it.
// The exception handler only records; ProbePedLod logs from the render thread.
struct LodWriter {
    std::atomic<std::uintptr_t> rip;
    std::uintptr_t callers[4];
    std::atomic<std::uint32_t> hits;
    std::uint8_t value;
    DWORD thread;
    bool logged;
};
LodWriter lodWriters[16]{};
std::uintptr_t lodWatchAddress = 0;

LONG CALLBACK LodWatchHandler(EXCEPTION_POINTERS* info) {
    if (info->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP || !(info->ContextRecord->Dr6 & 1)) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    info->ContextRecord->Dr6 = 0;
    const auto rip = static_cast<std::uintptr_t>(info->ContextRecord->Rip);
    for (auto& writer : lodWriters) {
        std::uintptr_t expected = 0;
        if (writer.rip.load() == rip || writer.rip.compare_exchange_strong(expected, rip)) {
            if (writer.hits.fetch_add(1) == 0) {
                writer.value = *reinterpret_cast<const std::uint8_t*>(lodWatchAddress);
                writer.thread = GetCurrentThreadId();
                CONTEXT context = *info->ContextRecord;
                for (auto& caller : writer.callers) {
                    DWORD64 base = 0;
                    auto* function = RtlLookupFunctionEntry(context.Rip, &base, nullptr);
                    if (function) {
                        void* data = nullptr;
                        DWORD64 frame = 0;
                        RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, context.Rip, function, &context, &data, &frame, nullptr);
                    } else {
                        context.Rip = *reinterpret_cast<const DWORD64*>(context.Rsp);
                        context.Rsp += 8;
                    }
                    caller = static_cast<std::uintptr_t>(context.Rip);
                    if (!caller) break;
                }
            }
            break;
        }
    }
    return EXCEPTION_CONTINUE_EXECUTION;
}

DWORD WINAPI ArmLodWatch(void*) {
    const auto self = GetCurrentThreadId();
    auto snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    THREADENTRY32 entry{sizeof(entry)};
    std::uint32_t armed = 0;
    for (BOOL more = Thread32First(snapshot, &entry); more; more = Thread32Next(snapshot, &entry)) {
        if (entry.th32OwnerProcessID != GetCurrentProcessId() || entry.th32ThreadID == self) continue;
        auto thread = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_SET_CONTEXT, FALSE, entry.th32ThreadID);
        if (!thread) continue;
        if (SuspendThread(thread) != static_cast<DWORD>(-1)) {
            CONTEXT context{};
            context.ContextFlags = CONTEXT_DEBUG_REGISTERS;
            if (GetThreadContext(thread, &context)) {
                context.Dr0 = lodWatchAddress;
                context.Dr7 = (context.Dr7 & ~0xF0003ull) | 1 | (1ull << 16);  // L0, write, 1 byte
                armed += SetThreadContext(thread, &context) ? 1 : 0;
            }
            ResumeThread(thread);
        }
        CloseHandle(thread);
    }
    CloseHandle(snapshot);
    SHVI_LOG("coop lod: write watch on %p armed in %u threads", reinterpret_cast<void*>(lodWatchAddress), armed);
    return 0;
}

void WatchLodByte(std::uintptr_t address) {
    if (lodWatchAddress) {
        for (auto& writer : lodWriters) {
            const auto rip = writer.rip.load();
            if (!rip || writer.logged || !writer.hits.load()) continue;
            writer.logged = true;
            SHVI_LOG("coop lod: writer rip=+%llX value=%u thread=%lu callers +%llX +%llX +%llX +%llX",
                     static_cast<unsigned long long>(rip - imageBase), writer.value, writer.thread,
                     static_cast<unsigned long long>(writer.callers[0] - imageBase),
                     static_cast<unsigned long long>(writer.callers[1] - imageBase),
                     static_cast<unsigned long long>(writer.callers[2] - imageBase),
                     static_cast<unsigned long long>(writer.callers[3] - imageBase));
        }
        static std::uint64_t lastSummary = 0;
        const auto now = GetTickCount64();
        if (now - lastSummary > 5000) {
            lastSummary = now;
            for (auto& writer : lodWriters) {
                if (writer.rip.load()) {
                    SHVI_LOG("coop lod: writer +%llX hits=%u", static_cast<unsigned long long>(writer.rip.load() - imageBase),
                             writer.hits.load());
                }
            }
        }
        return;
    }
    char text[4]{};
    if (!GetEnvironmentVariableA("TWINPORT_LOD_WATCH", text, sizeof(text)) || std::strcmp(text, "1") != 0) return;
    lodWatchAddress = address;
    AddVectoredExceptionHandler(1, &LodWatchHandler);
    if (auto thread = CreateThread(nullptr, 0, &ArmLodWatch, nullptr, 0, nullptr)) CloseHandle(thread);
}

void ProbePedLod(int view) {
    static std::uint8_t last[4]{0xFF, 0xFF, 0xFF, 0xFF};
    static std::uint32_t lines = 0;
    std::uintptr_t ped = 0;
    if (playerPedGlobal) std::memcpy(&ped, reinterpret_cast<const void*>(playerPedGlobal), sizeof(ped));
    if (!ped || lines >= 3000) return;
    std::uint32_t id = 0;
    std::uintptr_t handler = 0;
    std::memcpy(&id, reinterpret_cast<const void*>(ped + 0x9C), 4);
    std::memcpy(&handler, reinterpret_cast<const void*>(ped + 0x28), 8);
    using Find = std::uint8_t* (*)(std::uint32_t);
    using Level = std::uint8_t (*)(std::uintptr_t, std::uint32_t);
    auto* component = reinterpret_cast<Find>(imageBase + 0x4E726B0)(id);
    if (!component || !handler) return;
    WatchLodByte(reinterpret_cast<std::uintptr_t>(component) + 0x3B8);
    const std::uint8_t now[4]{component[0x3B8], component[0x3BB],
                              reinterpret_cast<Level>(imageBase + 0x4E72600)(handler, id), static_cast<std::uint8_t>(view + 1)};
    if (std::memcmp(now, last, 3) == 0) return;
    std::memcpy(last, now, sizeof(last));
    ++lines;
    float ped3[3]{}, cam[3]{};
    PlayerPedPosition(ped3);
    std::memcpy(cam, reinterpret_cast<const void*>(imageBase + kCameraBlockRva), sizeof(cam));
    SHVI_LOG("coop lod: ped level view=P%d frame=%llu comp=%p +3B8=%u +3BB=%02X level=%u ped_to_cam=%.1f", view + 1,
             static_cast<unsigned long long>(latestBuiltFrame.load()), component, now[0], now[1], now[2],
             std::sqrt(Distance2(ped3, cam)));
}


// Beta 3 labs (Codex R-20261217-01): coherent camera block for the two local characters only.
// 0x7A340 reads the pose (+0x00/+0x20/+0x30) and the fields 0x10E5540 derives from it (+0xC0, +0xD0...).
// The old rule swapped only the pose, so the angle test mixed two cameras (effective distance 500/1000).
// Each view's whole block is now kept as 0x7A340 sees it during that view's own update (all fields of one
// camera), and P1's and P2's characters, identified by the ECS key (+0x48) of their records' LOD objects,
// are measured from the nearer view's block. Every other entity stays native.
// TWINPORT_LOD_AB=1 alternates the rule on and off every 10 s, for a before/after in one run.
// The trace (TWINPORT_LOD_TRACE_ECS=player) follows calculation, adjustment 0x7A1A0, record (L+0xA4),
// copy 0x123D570 and draw mask 0x523B610 for those characters, 4 frames every 90.
constexpr std::uintptr_t kRecordFindRva = 0x4D9FA40, kLodTypeRva = 0xABBE8D0;
constexpr std::uintptr_t kWorkCallReturnRva = 0x4EEBCFA;  // 0x4EEBCF5: batched update, entity = work entry
constexpr std::uintptr_t kLodAdjustRva = 0x7A1A0, kLodCopyRva = 0x123D570, kLodMaskRva = 0x523B610;
std::atomic<std::uintptr_t> localPed[2]{};      // CPed objects: P1 (profile global), P2 (plugin)
std::atomic<std::uint32_t> localKey[2][6]{};    // L+0x68 of each record slot, 0 = none
std::atomic<std::uintptr_t> localL[2][6]{};
CameraBlock derivedCamera[2]{};                 // under viewCameraLock
std::uint64_t derivedFrame[2]{};
constexpr std::uintptr_t kLodConeRva = 0x1644320;
constexpr std::uintptr_t kFirstLodConeCallRva = 0x7A4CC, kSecondLodConeCallRva = 0x7A54C;
std::atomic<bool> p1ConeReplayEnabled{false};
struct P1ConeSample {
    CameraBlock camera;
    std::uint64_t frame;
    std::uintptr_t persistent;
    std::uint32_t key;
};
P1ConeSample p1ConeSample{};  // under viewCameraLock
thread_local const std::uint8_t* p1ConeFlags = nullptr;

using LodCone = std::uint64_t (*)(const void*, float, const void*, float, float, const void*,
                                 float, std::uint8_t, const std::uint8_t*);
LodCone originalLodCone = nullptr;

struct ScopedP1ConeFlags {
    explicit ScopedP1ConeFlags(const std::uint8_t* flags) : previous(p1ConeFlags) { p1ConeFlags = flags; }
    ~ScopedP1ConeFlags() { p1ConeFlags = previous; }
    const std::uint8_t* previous;
};

std::uint64_t ReplayP1LodCone(const void* derivedAxis, float lensCorrection, const void* poseAxis, float fov,
                            float scale, const void* direction, float distance, std::uint8_t second,
                            const std::uint8_t* flags) {
    if (flags && flags == p1ConeFlags) {
        const auto caller = reinterpret_cast<std::uintptr_t>(_ReturnAddress());
        if (caller == imageBase + kFirstLodConeCallRva + 5 || caller == imageBase + kSecondLodConeCallRva + 5) {
            const auto nativeVisible = static_cast<std::uint8_t>(*flags | 1);
            return originalLodCone(derivedAxis, lensCorrection, poseAxis, fov, scale, direction,
                                   distance, second, &nativeVisible);
        }
    }
    return originalLodCone(derivedAxis, lensCorrection, poseAxis, fov, scale, direction, distance, second, flags);
}

bool lodAb = false, lodRuleOn = true;
bool p1VisAb = false, p1VisOn = true;  // TWINPORT_LOD_P1_VIS_AB: P1 replay ON/OFF every 10 s, P2 rule stays on
std::atomic<std::uint64_t> traceWindowEnd{0}, traceNextWindow{0};
std::atomic<std::uint32_t> lodLines{0};
constexpr std::uint32_t kLodLineLimit = 15000;
thread_local int lastCalcPed = -1;
thread_local std::uint8_t lastUsed8A = 0xFF;

std::int32_t PublishLocalPed(std::uint64_t object) {
    localPed[1].store(static_cast<std::uintptr_t>(object), std::memory_order_relaxed);
    return 1;
}

bool InTraceWindow() {
    return lodTraceEnabled && latestBuiltFrame.load(std::memory_order_relaxed) <= traceWindowEnd.load() &&
           lodLines.fetch_add(1, std::memory_order_relaxed) < kLodLineLimit;
}

// SEH only: no C++ objects. P2's object can disappear between two ticks.
void SehRefreshLocal(std::uintptr_t base, std::uintptr_t ped, int p) {
    std::uint32_t keys[6]{};
    std::uintptr_t objects[6]{};
    __try {
        if (ped) {
            const auto id = *reinterpret_cast<const std::uint32_t*>(ped + 0x9C);
            const auto record = reinterpret_cast<std::uintptr_t (*)(std::uint32_t)>(base + kRecordFindRva)(id);
            const auto type = *reinterpret_cast<const std::uint8_t*>(base + kLodTypeRva);
            for (int s = 0; record && s < 6; ++s) {  // as 0x123D570 reads it
                const auto index = *reinterpret_cast<const std::uint8_t*>(record + 0x18 + 6 * type + s);
                if (index >= 0x1E) continue;
                objects[s] = *reinterpret_cast<const std::uintptr_t*>(record + 0xA0 + 8 * index);
                if (objects[s]) keys[s] = *reinterpret_cast<const std::uint32_t*>(objects[s] + 0x68);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        for (int s = 0; s < 6; ++s) keys[s] = 0, objects[s] = 0;
    }
    for (int s = 0; s < 6; ++s) {
        localKey[p][s].store(keys[s], std::memory_order_relaxed);
        localL[p][s].store(objects[s], std::memory_order_relaxed);
    }
}

int LocalPedOfKey(std::uint32_t key, int* slot) {
    for (int p = 0; key && p < 2; ++p)
        for (int s = 0; s < 6; ++s)
            if (localKey[p][s].load(std::memory_order_relaxed) == key) return *slot = s, p;
    return -1;
}

int LocalPedOfObject(std::uintptr_t object) {
    if (!object) return -1;
    return object == localPed[0].load(std::memory_order_relaxed) ? 0
         : object == localPed[1].load(std::memory_order_relaxed) ? 1 : -1;
}

// After PrepareScene, on the frame-building thread, once per view.
void LodViewTick(int view) {
    std::uintptr_t p1 = 0;
    if (playerPedGlobal) std::memcpy(&p1, reinterpret_cast<const void*>(playerPedGlobal), sizeof(p1));
    localPed[0].store(p1, std::memory_order_relaxed);
    for (int p = 0; p < 2; ++p) SehRefreshLocal(imageBase, localPed[p].load(std::memory_order_relaxed), p);
    const bool on = !lodAb || (GetTickCount64() / 10000) % 2 == 0;
    if (on != lodRuleOn) SHVI_LOG("coop lod: rule %s (A/B) frame=%llu", on ? "ON" : "OFF",
                                  static_cast<unsigned long long>(latestBuiltFrame.load()));
    lodRuleOn = on;
    const bool p1On = !p1VisAb || (GetTickCount64() / 10000) % 2 == 0;
    if (p1On != p1VisOn) SHVI_LOG("coop lod: P1 replay %s (A/B) frame=%llu", p1On ? "ON" : "OFF",
                                  static_cast<unsigned long long>(latestBuiltFrame.load()));
    p1VisOn = p1On;
    if (!lodTraceEnabled) return;
    const auto frame = latestBuiltFrame.load(std::memory_order_relaxed);
    if (frame >= traceNextWindow.load()) {
        traceWindowEnd.store(frame + 3);
        traceNextWindow.store(frame + 90);
        SHVI_LOG("coop lod: window frame=%llu view=P%d rule=%u p1=%p p2=%p keys P1 %08X %08X %08X %08X %08X %08X "
                 "P2 %08X %08X %08X %08X %08X %08X", static_cast<unsigned long long>(frame), view + 1, on ? 1u : 0u,
                 reinterpret_cast<void*>(localPed[0].load()), reinterpret_cast<void*>(localPed[1].load()),
                 localKey[0][0].load(), localKey[0][1].load(), localKey[0][2].load(), localKey[0][3].load(),
                 localKey[0][4].load(), localKey[0][5].load(), localKey[1][0].load(), localKey[1][1].load(),
                 localKey[1][2].load(), localKey[1][3].load(), localKey[1][4].load(), localKey[1][5].load());
    }
    ProbePedLod(view);
}

void NearestEntityLod(const void* camera, void* settings, std::uint32_t kind, std::uint8_t* entity) {
    if (!entity || camera != reinterpret_cast<const void*>(imageBase + kCameraBlockRva)) {
        originalEntityLod(camera, settings, kind, entity);
        return;
    }
    const bool work = reinterpret_cast<std::uintptr_t>(_ReturnAddress()) == imageBase + kWorkCallReturnRva;
    std::uint32_t key = 0;
    std::memcpy(&key, entity + 0x48, sizeof(key));
    if (sharedLodActive && work && kind == 1) PrepareSharedLodVisibility(settings, entity, key);
    int slot = -1;
    const int ped = LocalPedOfKey(key, &slot);
    const auto* live = static_cast<const float*>(camera);
    float at[3];
    std::memcpy(at, entity + 0x10, sizeof(at));
    int liveView = -1;
    {
        AcquireSRWLockShared(&viewCameraLock);
        const auto latest = latestBuiltFrame.load(std::memory_order_relaxed);
        for (int n = 0; n < 2; ++n)
            if (viewCameraFrame[n] && latest - viewCameraFrame[n] <= kLodCameraMaxAge &&
                Distance2(reinterpret_cast<const float*>(viewCamera[n].bytes), live) <= 1.0e-4f) liveView = n;
        const bool record = liveView >= 0 && derivedFrame[liveView] != latest;
        ReleaseSRWLockShared(&viewCameraLock);
        if (record) {  // the live view's block as its own update uses it: one camera, all derived fields
            AcquireSRWLockExclusive(&viewCameraLock);
            std::memcpy(derivedCamera[liveView].bytes, camera, kCameraBlockSize);
            derivedFrame[liveView] = latest;
            ReleaseSRWLockExclusive(&viewCameraLock);
        }
    }
    if (ped < 0) {
        originalEntityLod(camera, settings, kind, entity);
        return;
    }
    CameraBlock other;
    bool use = false;
    std::uint64_t usedFrame = 0;
    float liveDistance = Distance2(at, live), otherDistance = INFINITY;
    if (liveView >= 0) {
        AcquireSRWLockShared(&viewCameraLock);
        const int o = 1 - liveView;
        const auto latest = latestBuiltFrame.load(std::memory_order_relaxed);
        if (derivedFrame[o] && latest - derivedFrame[o] <= kLodCameraMaxAge) {
            otherDistance = Distance2(at, reinterpret_cast<const float*>(derivedCamera[o].bytes));
            use = entityLodEnabled && !sharedLodActive && lodRuleOn && otherDistance < liveDistance;
            if (use) std::memcpy(other.bytes, derivedCamera[o].bytes, kCameraBlockSize), usedFrame = derivedFrame[o];
        }
        ReleaseSRWLockShared(&viewCameraLock);
    }
    const auto coneFlags = entity[0xC8];
    const auto frame = latestBuiltFrame.load(std::memory_order_relaxed);
    bool replayP1Cone = false;
    bool recordP1Cone = false;
    P1ConeSample sample{};
    if (!sharedLodActive && ped == 0 && work && liveView >= 0 && p1VisOn && p1ConeReplayEnabled.load(std::memory_order_relaxed)) {
        std::uintptr_t persistent = 0;
        std::memcpy(&persistent, entity + 0xD0, sizeof(persistent));
        if (persistent && localL[0][slot].load(std::memory_order_relaxed) + 0x20 == persistent) {
            if (liveView == 0 && !use && (coneFlags & 1)) {
                std::memcpy(sample.camera.bytes, camera, kCameraBlockSize);
                sample.frame = frame;
                sample.persistent = persistent;
                sample.key = key;
                recordP1Cone = true;
            }
            if (liveView == 1 && use && !(coneFlags & 1) && usedFrame && frame - usedFrame == 1) {
                AcquireSRWLockShared(&viewCameraLock);
                replayP1Cone = p1ConeSample.frame == usedFrame && p1ConeSample.key == key &&
                               p1ConeSample.persistent == persistent &&
                               Distance2(at, reinterpret_cast<const float*>(p1ConeSample.camera.bytes)) < liveDistance;
                if (replayP1Cone) other = p1ConeSample.camera;
                ReleaseSRWLockShared(&viewCameraLock);
            }
        }
    }
    const auto* used = use ? other.bytes : static_cast<const std::uint8_t*>(camera);
    const std::uint8_t before84 = entity[0x84];
    {
        const ScopedP1ConeFlags coneScope(replayP1Cone ? entity + 0xC8 : nullptr);
        originalEntityLod(used, settings, kind, entity);
    }
    if (recordP1Cone && entity[0x84] < 4) {
        AcquireSRWLockExclusive(&viewCameraLock);
        if (frame == latestBuiltFrame.load(std::memory_order_relaxed)) p1ConeSample = sample;
        ReleaseSRWLockExclusive(&viewCameraLock);
    }
    lastCalcPed = ped;
    lastUsed8A = used[0x8A];
    if (!InTraceWindow()) return;
    const auto* c = reinterpret_cast<const float*>(used);
    const auto* l = static_cast<const float*>(camera);
    std::uintptr_t persistent = 0;
    std::uint8_t pubFlags = 0, pubLevel = 0xFF;
    std::uint64_t pub40 = 0;
    if (work) {
        std::memcpy(&persistent, entity + 0xD0, sizeof(persistent));
        if (persistent) {
            pubFlags = reinterpret_cast<const std::uint8_t*>(persistent)[0xCB];
            pubLevel = reinterpret_cast<const std::uint8_t*>(persistent)[0x84];
            std::memcpy(&pub40, reinterpret_cast<const void*>(persistent + 0x40), sizeof(pub40));
        }
    }
    const auto object = work ? (persistent ? persistent - 0x20 : 0) : reinterpret_cast<std::uintptr_t>(entity) - 0x20;
    float raw = 0, first = 0, effective = 0;
    std::memcpy(&raw, entity + 0x4C, 4);
    std::memcpy(&first, entity + 0x60, 4);
    std::memcpy(&effective, entity + 0x68, 4);
    SHVI_LOG("coop lod: calc f=%llu tid=%lu P%d char s=%d key=%08X %s ent=%p L=%p lmatch=%u live=P%d used=%s/f%llu "
             "d_live=%.1f d_other=%.1f raw=%.2f +60=%.3f eff=%.3f lvl %u->%u set9=%u kind=%u | cam pos=(%.1f %.1f %.1f) "
             "c0=(%.3f %.3f %.3f %.3f) d0=%.3f d4=%.3f 88=%02X 8a=%u d8=%02X da=%02X db=%02X | live c0w=%.3f d0=%.3f 8a=%u "
             "| rec cb=%02X p40=%llX recLvl=%u | cone c8=%02X workCB=%02X p1Replay=%u",
             static_cast<unsigned long long>(latestBuiltFrame.load()), GetCurrentThreadId(), ped + 1, slot, key,
             work ? "work" : "direct", entity, reinterpret_cast<void*>(object),
             object == localL[ped][slot].load() ? 1u : 0u, liveView + 1, use ? "OTHER" : "live",
             static_cast<unsigned long long>(usedFrame), std::sqrt(liveDistance), std::sqrt(otherDistance), raw, first,
             effective, before84, entity[0x84], settings ? static_cast<const std::uint8_t*>(settings)[9] : 0xFFu, kind,
             c[0], c[1], c[2], c[0x30], c[0x31], c[0x32], c[0x33], c[0x34], c[0x35], used[0x88], used[0x8A], used[0xD8],
             used[0xDA], used[0xDB], l[0x33], l[0x34], static_cast<const std::uint8_t*>(camera)[0x8A], pubFlags,
             static_cast<unsigned long long>(pub40), pubLevel, coneFlags, entity[0xCB], replayP1Cone ? 1u : 0u);
}

// 0x7A1A0(group, work, persistent) runs after 0x7A340 on the batched path. It reads the GLOBAL camera block
// (+0x8A level floor, +0xD4, +0xDA, +0xDB), not the block given to 0x7A340: traced, not changed.
using LodAdjust = std::uint64_t (*)(void*, std::uint8_t*, std::uint8_t*);
LodAdjust originalLodAdjust = nullptr;
std::uint64_t TraceLodAdjust(void* group, std::uint8_t* work, std::uint8_t* persistent) {
    const int ped = lastCalcPed;
    lastCalcPed = -1;
    const std::uint8_t before = work ? work[0x84] : 0;
    const auto caller = reinterpret_cast<std::uintptr_t>(_ReturnAddress());
    const auto result = originalLodAdjust(group, work, persistent);
    if (sharedLodActive && caller == imageBase + 0x4EEBD0C) ObserveLodAdjust(group, work, persistent);
    if (ped < 0 || !work || !InTraceWindow()) return result;
    std::uint16_t c2 = 0;
    std::memcpy(&c2, work + 0xC2, 2);
    const auto* g = reinterpret_cast<const std::uint8_t*>(imageBase + kCameraBlockRva);
    float d4 = 0;
    std::memcpy(&d4, g + 0xD4, 4);
    SHVI_LOG("coop lod: adjust f=%llu tid=%lu P%d work=%p lvl %u->%u 78=%u 85=%u c2=%04X cc=%02X | global 8a=%u da=%u "
             "db=%u d4=%.2f | used 8a=%u", static_cast<unsigned long long>(latestBuiltFrame.load()),
             GetCurrentThreadId(), ped + 1, work, before, work[0x84], work[0x78], work[0x85], c2, work[0xCC], g[0x8A],
             g[0xDA], g[0xDB], d4, lastUsed8A);
    return result;
}

// 0x123D570(component) copies the first present slot's L+0xA4 into component+0x3B8.
using LodCopy = std::uint64_t (*)(std::uint8_t*);
LodCopy originalLodCopy = nullptr;
std::uint64_t TraceLodCopy(std::uint8_t* component) {
    const std::uint8_t before = component ? component[0x3B8] : 0;
    const auto result = originalLodCopy(component);
    if (!component) return result;
    std::uintptr_t object = 0;
    std::memcpy(&object, component + 8, sizeof(object));
    const int ped = LocalPedOfObject(object & ~std::uintptr_t{0xF});
    if (ped < 0 || !InTraceWindow()) return result;
    std::uint8_t levels[6];
    for (int s = 0; s < 6; ++s) {
        const auto l = localL[ped][s].load();
        levels[s] = l ? reinterpret_cast<const std::uint8_t*>(l)[0xA4] : 0xFF;
    }
    SHVI_LOG("coop lod: copy f=%llu tid=%lu P%d comp=%p 3B8 %u->%u fade=%u | recLvl slots %u %u %u %u %u %u",
             static_cast<unsigned long long>(latestBuiltFrame.load()), GetCurrentThreadId(), ped + 1, component, before,
             component[0x3B8], component[0x60], levels[0], levels[1], levels[2], levels[3], levels[4], levels[5]);
    return result;
}

// 0x523B610(handler, object, r8, word*): the drawable mask, 1 << level in the low bits (LOD 4 = 0x10).
using LodMask = std::uint64_t (*)(void*, std::uint8_t*, void*, std::uint16_t*);
LodMask originalLodMask = nullptr;
std::uint64_t TraceLodMask(void* handler, std::uint8_t* object, void* extra, std::uint16_t* word) {
    const auto result = originalLodMask(handler, object, extra, word);
    const int ped = LocalPedOfObject(reinterpret_cast<std::uintptr_t>(object));
    if (ped < 0 || !word || !InTraceWindow()) return result;
    SHVI_LOG("coop lod: mask f=%llu tid=%lu P%d view=P%d word=%04X bits=%02X fade=%u",
             static_cast<unsigned long long>(latestBuiltFrame.load()), GetCurrentThreadId(), ped + 1,
             currentSplitView + 1, *word, *word & 0x1F, object[0x90]);
    return result;
}

bool HookAt(std::uintptr_t rva, const std::uint8_t* bytes, std::size_t count, void* detour, void** original,
            const char* name) {
    auto* entry = reinterpret_cast<void*>(imageBase + rva);
    if (std::memcmp(entry, bytes, count) != 0) {
        SHVI_LOG("coop lod: %s signature mismatch", name);
        return false;
    }
    if (MH_CreateHook(entry, detour, original) != MH_OK) return false;
    if (MH_EnableHook(entry) == MH_OK) return true;
    MH_RemoveHook(entry);
    SHVI_LOG("coop lod: %s hook failed", name);
    return false;
}

void BindSceneReaderTrace(std::size_t size) {
    char trace[2]{};
    if (GetEnvironmentVariableA("TWINPORT_AUDIO_SCENE_READ_TRACE", trace, sizeof(trace)) != 1 || trace[0] != '1') return;
    constexpr std::uint8_t matrix[]{0xC5, 0xF9, 0x6F, 0x15, 0xD8, 0x11, 0xE2, 0x04};
    constexpr std::uint8_t provider[]{0xC5, 0xF9, 0x6F, 0x05, 0xE8, 0xC1, 0xED, 0x06};
    const bool matrixOk = size >= kReadSceneMatrixRva + sizeof(matrix) &&
        HookAt(kReadSceneMatrixRva, matrix, sizeof(matrix), reinterpret_cast<void*>(&TraceSceneMatrixRead),
               reinterpret_cast<void**>(&originalReadSceneMatrix), "scene matrix reader");
    const bool providerOk = size >= kReadSceneProviderRva + sizeof(provider) &&
        HookAt(kReadSceneProviderRva, provider, sizeof(provider), reinterpret_cast<void*>(&TraceSceneProviderRead),
               reinterpret_cast<void**>(&originalReadSceneProvider), "scene provider reader");
    constexpr std::uint8_t position[]{0x56, 0x57, 0x48, 0x83, 0xEC, 0x58, 0xC5, 0xF8, 0x29, 0x74, 0x24, 0x40};
    constexpr std::uint8_t positionCall[]{0xE8, 0x49, 0x3B, 0xDE, 0x03};
    const bool positionOk = size >= kReadScenePositionRva + sizeof(position) &&
        std::memcmp(reinterpret_cast<const void*>(imageBase + kAudioPositionReadReturnRva - sizeof(positionCall)),
                    positionCall, sizeof(positionCall)) == 0 &&
        HookAt(kReadScenePositionRva, position, sizeof(position), reinterpret_cast<void*>(&TraceAudioPositionRead),
               reinterpret_cast<void**>(&originalReadScenePosition), "scene position reader");
    traceSceneReaders.store(matrixOk || providerOk || positionOk, std::memory_order_relaxed);
    SHVI_LOG("coop scene read: matrix=%u provider=%u audio_position_candidate=%u",
             static_cast<unsigned>(matrixOk), static_cast<unsigned>(providerOk), static_cast<unsigned>(positionOk));
}

#include "coop_decor_trace.inl"

void BindLodChainTrace() {
    constexpr std::uint8_t copy[]{0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x79, 0x08, 0x48, 0x89, 0xCE};
    constexpr std::uint8_t mask[]{0x48, 0x83, 0xEC, 0x28, 0xC6, 0x44, 0x24, 0x20, 0x01, 0xE8};
    // push rsi; cmp byte ptr [rip -> 0x9A62EDA], 1
    std::uint8_t adjust[8]{0x56, 0x80, 0x3D, 0, 0, 0, 0, 0x01};
    const std::int32_t rel = static_cast<std::int32_t>(kCameraBlockRva + 0xDA - (kLodAdjustRva + 8));
    std::memcpy(adjust + 3, &rel, 4);
    const bool a = originalLodAdjust || HookAt(kLodAdjustRva, adjust, sizeof(adjust), reinterpret_cast<void*>(&TraceLodAdjust),
                          reinterpret_cast<void**>(&originalLodAdjust), "adjust 0x7A1A0");
    const bool b = HookAt(kLodCopyRva, copy, sizeof(copy), reinterpret_cast<void*>(&TraceLodCopy),
                          reinterpret_cast<void**>(&originalLodCopy), "copy 0x123D570");
    const bool m = HookAt(kLodMaskRva, mask, sizeof(mask), reinterpret_cast<void*>(&TraceLodMask),
                          reinterpret_cast<void**>(&originalLodMask), "mask 0x523B610");
    SHVI_LOG("coop lod: chain trace adjust=%u copy=%u mask=%u", a, b, m);
}

void BindSharedLod() {
    // On by default: without it both characters drop to their far model when the players are apart (in game, about 65 m).
    char mode[16] = "visibility";
    char asked[16]{};
    const auto n = GetEnvironmentVariableA("TWINPORT_LOD_SHARED", asked, sizeof(asked));
    if (n && n < sizeof(asked)) std::memcpy(mode, asked, sizeof(mode));
    if (n >= sizeof(asked) ||
        (std::strcmp(mode, "observe") && std::strcmp(mode, "merge") &&
         std::strcmp(mode, "hold") && std::strcmp(mode, "visibility"))) return;
    sharedLodVisibility = std::strcmp(mode, "visibility") == 0;
    sharedLodMerge = std::strcmp(mode, "merge") == 0;
    sharedLodHold = std::strcmp(mode, "hold") == 0;
    char traceHold[2]{};
    traceSharedLodHold = GetEnvironmentVariableA("TWINPORT_LOD_HOLD_TRACE", traceHold, sizeof(traceHold)) == 1 &&
                        traceHold[0] == '1';
    char keys[80]{};
    const auto keyLength = GetEnvironmentVariableA("TWINPORT_LOD_SHARED_KEYS", keys, sizeof(keys));
    if (keyLength && keyLength < sizeof(keys)) {
        const char* at = keys;
        for (auto& key : sharedLodTraceKeys) {
            if (std::strspn(at, "0123456789abcdefABCDEF") != 8) break;
            char* next = nullptr;
            key = std::strtoul(at, &next, 16);
            if (*next != ',') break;
            at = next + 1;
        }
    }

    if (sharedLodHold && !sharedLodTraceKeys[0]) {
        SHVI_LOG("coop lod: %s needs TWINPORT_LOD_SHARED_KEYS for the trial", mode);
        return;
    }
    constexpr std::uint8_t batch[]{0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54};
    constexpr std::uint8_t allocate[]{0x55, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54};
    constexpr std::uint8_t adjust[]{0x56, 0x80, 0x3D, 0x32, 0x8D, 0x9E, 0x09, 0x01};
    constexpr std::uint8_t adjustCall[]{0xE8, 0x94, 0xE4, 0x18, 0xFB};
    if (std::memcmp(reinterpret_cast<const void*>(imageBase + 0x4EEBD07), adjustCall, sizeof(adjustCall))) {
        SHVI_LOG("coop lod: shared selection call signature mismatch");
        return;
    }
    const bool a = HookAt(kLodBatchRva, batch, sizeof(batch), reinterpret_cast<void*>(&ObserveLodBatch),
                          reinterpret_cast<void**>(&originalLodBatch), "shared batch");
    const bool b = a && HookAt(kLodAllocateRva, allocate, sizeof(allocate), reinterpret_cast<void*>(&AllocateSharedLod),
                               reinterpret_cast<void**>(&originalLodAllocate), "shared allocation");
    const bool c = b && HookAt(kLodAdjustRva, adjust, sizeof(adjust), reinterpret_cast<void*>(&TraceLodAdjust),
                               reinterpret_cast<void**>(&originalLodAdjust), "shared adjust");
    if (!c) {
        if (b) MH_RemoveHook(reinterpret_cast<void*>(imageBase + kLodAllocateRva));
        if (a) MH_RemoveHook(reinterpret_cast<void*>(imageBase + kLodBatchRva));
        originalLodAllocate = nullptr;
        originalLodBatch = nullptr;
        originalLodAdjust = nullptr;
    }
    sharedLodActive = c;
    char traceMask[2]{};
    if (c && sharedLodTraceKeys[0] &&
        GetEnvironmentVariableA("TWINPORT_LOD_VIS_TRACE", traceMask, sizeof(traceMask)) == 1 && traceMask[0] == '1') {
        constexpr std::uint8_t refresh[]{0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0x80, 0x00, 0x00, 0x00};
        const bool ok = HookAt(0x4EEC500, refresh, sizeof(refresh), reinterpret_cast<void*>(&TraceSharedLodMaskRefresh),
                               reinterpret_cast<void**>(&originalLodMaskRefresh), "LOD visibility source");
        SHVI_LOG("coop lod: visibility source installed=%u", static_cast<unsigned>(ok));
    }
    SHVI_LOG("coop lod: shared selection mode=%s installed=%u", mode, static_cast<unsigned>(c));
}

void BindEntityLod(std::uintptr_t base, std::size_t size) {
    char text[4]{};
    entityLodEnabled = !(GetEnvironmentVariableA("TWINPORT_LOD_NEAR", text, sizeof(text)) && std::strcmp(text, "0") == 0);
    // TWINPORT_LOD_NEAR=0 with the trace still hooks, to measure the native distances.
    if (!entityLodEnabled && !lodTraceEnabled && !(sharedLodActive && sharedLodVisibility)) {
        SHVI_LOG("coop lod: entity nearest-camera LOD off (TWINPORT_LOD_NEAR=0)");
        return;
    }
    constexpr std::uint8_t prologue[]{0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0x58, 0x01, 0, 0};
    if (size < kCameraBlockRva + kCameraBlockSize ||
        std::memcmp(reinterpret_cast<const void*>(base + kEntityLodRva), prologue, sizeof(prologue)) != 0) {
        entityLodEnabled = false;
        SHVI_LOG("coop lod: entity LOD signature mismatch");
        return;
    }
    void* trampoline = nullptr;
    auto* entry = reinterpret_cast<void*>(base + kEntityLodRva);
    if (MH_CreateHook(entry, reinterpret_cast<void*>(&NearestEntityLod), &trampoline) != MH_OK) {
        entityLodEnabled = false;
        SHVI_LOG("coop lod: entity LOD could not create hook");
        return;
    }
    originalEntityLod = reinterpret_cast<EntityLod>(trampoline);
    entityLodInstalled = MH_EnableHook(entry) == MH_OK;
    keepViewCameras = entityLodInstalled;
    if (entityLodInstalled) pedLodProbe = &LodViewTick;  // local characters' keys, A/B phase, trace window
    if (entityLodInstalled && lodTraceEnabled) BindLodChainTrace();
    char coneOption[4]{};
    if (entityLodInstalled && entityLodEnabled &&
        !(GetEnvironmentVariableA("TWINPORT_LOD_P1_VIS", coneOption, sizeof(coneOption)) == 1 && coneOption[0] == '0')) {
        constexpr std::uint8_t prefix[]{0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0xB0, 0, 0, 0};
        constexpr std::uint8_t firstCall[]{0xE8, 0x4F, 0x9E, 0x5C, 0x01};
        constexpr std::uint8_t secondCall[]{0xE8, 0xCF, 0x9D, 0x5C, 0x01};
        const bool installed = size >= kLodConeRva + sizeof(prefix) &&
            std::memcmp(reinterpret_cast<const void*>(base + kFirstLodConeCallRva), firstCall, sizeof(firstCall)) == 0 &&
            std::memcmp(reinterpret_cast<const void*>(base + kSecondLodConeCallRva), secondCall, sizeof(secondCall)) == 0 &&
            HookAt(kLodConeRva, prefix, sizeof(prefix), reinterpret_cast<void*>(&ReplayP1LodCone),
                   reinterpret_cast<void**>(&originalLodCone), "P1 native LOD cone");
        p1ConeReplayEnabled.store(installed, std::memory_order_relaxed);
        p1VisAb = GetEnvironmentVariableA("TWINPORT_LOD_P1_VIS_AB", coneOption, sizeof(coneOption)) == 1 &&
                  coneOption[0] == '1';
        SHVI_LOG("coop lod: P1 native visibility replay %s%s", installed ? "on" : "unavailable",
                 p1VisAb ? ", A/B every 10 s" : "");
    }
    lodAb = GetEnvironmentVariableA("TWINPORT_LOD_AB", text, sizeof(text)) && std::strcmp(text, "1") == 0;
    if (!entityLodInstalled) {
        MH_RemoveHook(entry);
        entityLodEnabled = false;
    }
    SHVI_LOG("coop lod: local characters coherent-camera LOD %s%s", !entityLodInstalled ? "failed" : entityLodEnabled ? "on" : "off (traced)",
             lodAb ? ", A/B every 10 s" : "");
}

void BindLodTrace(std::uintptr_t base, std::size_t size) {
    char minText[4]{};
    lodMinEnabled = GetEnvironmentVariableA("TWINPORT_LOD_MIN", minText, sizeof(minText)) &&
                    std::strcmp(minText, "1") == 0;  // objects only, not validated: opt-in
    char idText[9]{};
    const auto length = GetEnvironmentVariableA("TWINPORT_LOD_TRACE_ECS", idText, sizeof(idText));
    unsigned id = 0;
    lodTracePlayer = length && std::strcmp(idText, "player") == 0 && playerPedGlobal;
    lodTraceEnabled = lodTracePlayer || (length == 8 && std::strspn(idText, "0123456789abcdefABCDEF") == 8 &&
                                         sscanf_s(idText, "%8x", &id) == 1);
    if (length && !lodTraceEnabled)
        SHVI_LOG("coop lod: TWINPORT_LOD_TRACE_ECS needs eight hexadecimal digits without a prefix");
    if (!lodTraceEnabled && !lodMinEnabled) {
        SHVI_LOG("coop lod: nearest-camera LOD off (TWINPORT_LOD_MIN=0)");
        return;
    }

    constexpr std::uint8_t query[]{0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0x80, 0, 0, 0};
    constexpr std::uint8_t primaryCall[]{0xE8, 0x60, 0x90, 0x4A, 0x01};
    constexpr std::uint8_t extraCall[]{0xE8, 0x46, 0x8F, 0x4A, 0x01};
    constexpr std::uint8_t bounds[]{0x48, 0x83, 0xEC, 0x38, 0xC5, 0xF8, 0x28, 0x02};
    constexpr std::uint8_t boundsCall[]{0xE8, 0x63, 0x02, 0x00, 0x00};  // at 0x51ECE38, the main candidate
    constexpr std::uint8_t pedComponent[]{0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D};  // ProbePedLod's two calls
    constexpr std::uint8_t pedLevel[]{0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xCF};
    const auto matches = [base](std::uintptr_t rva, const auto& bytes) {
        return std::memcmp(reinterpret_cast<const void*>(base + rva), bytes, sizeof(bytes)) == 0;
    };
    if (size < kLodExtraOriginsRva + sizeof(std::uint32_t) ||
        !matches(kLodQueryRva, query) ||
        !matches(kLodQueryPrimaryCallRva, primaryCall) ||
        !matches(kLodQueryExtraCallRva, extraCall) ||
        !matches(kLodBoundsRva, bounds) || !matches(0x51ECE38, boundsCall) ||
        !matches(0x4E726B0, pedComponent) || !matches(0x4E72600, pedLevel)) {
        lodTraceEnabled = false;
        SHVI_LOG("coop lod: LOD query signature mismatch");
        return;
    }

    auto* entry = reinterpret_cast<void*>(base + kLodQueryRva);
    void* trampoline = nullptr;
    const auto status = MH_CreateHook(entry, reinterpret_cast<void*>(&LodQueryHook), &trampoline);
    if (status != MH_OK) {
        SHVI_LOG("coop lod: LOD query could not create hook (%d)", static_cast<int>(status));
        return;
    }
    originalLodQuery = reinterpret_cast<LodQuery>(trampoline);
    lodTraceEntity = id;
    lodTraceLines.store(0, std::memory_order_relaxed);
    const auto enabled = MH_EnableHook(entry);
    if (enabled != MH_OK) {
        MH_RemoveHook(entry);
        SHVI_LOG("coop lod: LOD query could not enable hook (%d)", static_cast<int>(enabled));
        return;
    }
    lodTraceInstalled = true;
    constexpr std::uint8_t select[]{0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53,
                                    0x48, 0x81, 0xEC, 0xA8, 0x00, 0x00, 0x00};
    void* selectTrampoline = nullptr;
    if (lodTraceEnabled && matches(kLodSelectRva, select) &&
        MH_CreateHook(reinterpret_cast<void*>(base + kLodSelectRva), reinterpret_cast<void*>(&TraceLodSelect),
                      &selectTrampoline) == MH_OK) {
        originalLodSelect = reinterpret_cast<LodSelect>(selectTrampoline);
        lodSelectInstalled = MH_EnableHook(reinterpret_cast<void*>(base + kLodSelectRva)) == MH_OK;
        SHVI_LOG("coop lod: selector trace %s", lodSelectInstalled ? "on" : "failed");
    }
    SHVI_LOG("coop lod: nearest-camera LOD %s", lodMinEnabled ? "on" : "off (TWINPORT_LOD_MIN=0)");
    if (lodTraceEnabled) SHVI_LOG("coop lod: trace enabled for ECS %08X, limit %u queries", id, kLodTraceLimit);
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
    char audioTrace[4]{};
    audioCameraTrace = GetEnvironmentVariableA("TWINPORT_AUDIO_CAMERA_TRACE", audioTrace, sizeof(audioTrace)) == 1 &&
                       audioTrace[0] == '1';
    if (audioCameraTrace && QueryPerformanceFrequency(&audioCameraQpcFrequency)) {
        SHVI_LOG("coop audio camera: scene publication probe enabled source=%s qpc_hz=%lld",
                 sceneCameraSecond ? "alternating" : "P1", static_cast<long long>(audioCameraQpcFrequency.QuadPart));
    } else {
        audioCameraTrace = false;
    }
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
    BindSharedLod();
    BindEntityLod(base, size);
    BindSceneReaderTrace(size);

    table.Bind<std::int32_t(const CoopCameraView*, CoopCameraView*)>(
        EngineHash("VI_COOP_SCENE_CAMERA"), &Publish);
    BindDecorTrace(size);
    tickView = reinterpret_cast<TickView>(GetProcAddress(GetModuleHandleW(nullptr), "vodka_coop_tick_view"));
    table.Bind<std::int32_t(const CoopCameraView*, std::int32_t)>(
        EngineHash("VI_COOP_SECOND_VIEW"), &PublishSecond);
    table.Bind<std::int32_t(std::int32_t)>(EngineHash("VI_COOP_VIEW_HISTORY"), &SetViewHistory);
    table.Bind<std::int32_t(std::uint64_t)>(EngineHash("VI_COOP_LOCAL_PED"), &PublishLocalPed);  // labs LOD
    SHVI_LOG("coop camera: second view output %s", tickView ? "available" : "not offered by this runner");
    SHVI_LOG("coop camera: scene camera, control heading and viewport hooks installed");
}

void Disable() {
    Publish(nullptr, nullptr);
    if (tickView) PublishSecond(nullptr, 0);
    if (!imageBase) return;
    if (originalLodMaskRefresh) MH_QueueDisableHook(reinterpret_cast<void*>(imageBase + 0x4EEC500));
    if (sharedLodActive) {
        MH_QueueDisableHook(reinterpret_cast<void*>(imageBase + kLodBatchRva));
        MH_QueueDisableHook(reinterpret_cast<void*>(imageBase + kLodAllocateRva));
    }
    if (lodTraceInstalled) MH_QueueDisableHook(reinterpret_cast<void*>(imageBase + kLodQueryRva));
    if (originalDecorMipAdd) MH_QueueDisableHook(reinterpret_cast<void*>(imageBase + kDecorMipAddRva));
    if (lodSelectInstalled) MH_QueueDisableHook(reinterpret_cast<void*>(imageBase + kLodSelectRva));
    if (entityLodInstalled) MH_QueueDisableHook(reinterpret_cast<void*>(imageBase + kEntityLodRva));
    for (const auto [hooked, rva] : {std::pair{originalLodAdjust != nullptr, kLodAdjustRva},
                                     std::pair{originalLodCopy != nullptr, kLodCopyRva},
                                     std::pair{originalLodMask != nullptr, kLodMaskRva}}) {
        if (hooked) MH_QueueDisableHook(reinterpret_cast<void*>(imageBase + rva));
    }
    if (originalReadSceneMatrix) MH_QueueDisableHook(reinterpret_cast<void*>(imageBase + kReadSceneMatrixRva));
    if (originalReadSceneProvider) MH_QueueDisableHook(reinterpret_cast<void*>(imageBase + kReadSceneProviderRva));
    if (originalReadScenePosition) MH_QueueDisableHook(reinterpret_cast<void*>(imageBase + kReadScenePositionRva));
    for (const auto rva : {kBuildFrameRva, kPrepareSceneRva, kBuildFrustumRva, kApplyViewRva,
                           kPublishSceneCameraRva, kUpdatePlayerControlCamRva}) {
        MH_QueueDisableHook(reinterpret_cast<void*>(imageBase + rva));
    }
    if (originalDecorUpdate) MH_QueueDisableHook(reinterpret_cast<void*>(imageBase + kDecorUpdateRva));
    MH_ApplyQueued();
}
} // namespace coop_camera
