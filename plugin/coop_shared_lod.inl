// Beta 4 Labs. Observe native requests, or arbitrate geometry before native allocation.
constexpr std::uintptr_t kLodAllocateRva = 0x10E4630;
constexpr std::uintptr_t kLodBatchRva = 0x4EEBCB0;
constexpr std::size_t kLodWorkStride = 0xE0;
constexpr unsigned kLodMaxGroup = 16384;
constexpr auto kLodCacheSlots = 16384u;
constexpr std::uintptr_t kLodFirstGroup = 0x983BD10;
bool sharedLodMerge = false;
bool sharedLodHold = false;
bool sharedLodVisibility = false;
std::atomic<unsigned> sharedLodVisibilityLines{0};
bool traceSharedLodHold = false;
std::atomic<unsigned> sharedLodHoldChecks{0};
int LocalPedOfKey(std::uint32_t key, int* slot);
std::uint32_t sharedLodTraceKeys[8]{};
std::atomic<unsigned> sharedLodLines{0};
SRWLOCK sharedLodLock = SRWLOCK_INIT;

struct SharedLodView {
    std::uint64_t frame, ms, epoch;
    int view;
    std::uint32_t period;
    std::uint8_t camera[0x38];
};
SharedLodView sharedLodCamera{}, sharedLodLastView[2]{};
std::uint64_t sharedLodEpoch = 1;

template <class T>
T ReadLod(const std::uint8_t* record, std::size_t at) {
    T value;
    std::memcpy(&value, record + at, sizeof(value));
    return value;
}

void ClearSharedLodView(bool reset) {
    AcquireSRWLockExclusive(&sharedLodLock);
    if (reset) {
        ++sharedLodEpoch;
        sharedLodLastView[0] = sharedLodLastView[1] = {};
    }
    sharedLodCamera = {};
    ReleaseSRWLockExclusive(&sharedLodLock);
}

void SetSharedLodView(int view, std::uint64_t frame) {
    AcquireSRWLockShared(&viewLock);
    const auto period = secondPeriod;
    const bool split = hasSecondView && !hasRequestedView && tickView;
    if (view < 0 || !split) {
        ReleaseSRWLockShared(&viewLock);
        return;
    }

    SharedLodView token{frame, GetTickCount64(), 0, view, period, {}};
    std::memcpy(token.camera, reinterpret_cast<const void*>(imageBase + kCameraBlockRva), sizeof(token.camera));
    AcquireSRWLockExclusive(&sharedLodLock);
    const auto& prior = sharedLodLastView[view];
    if (prior.frame) {
        float oldQuaternion[4], newQuaternion[4];
        std::memcpy(oldQuaternion, prior.camera + 0x10, sizeof(oldQuaternion));
        std::memcpy(newQuaternion, token.camera + 0x10, sizeof(newQuaternion));
        float dot = 0;
        for (int i = 0; i < 4; ++i) dot += oldQuaternion[i] * newQuaternion[i];
        float moved = 0;
        for (int i = 0; i < 3; ++i) {
            const float dx = ReadLod<float>(prior.camera, 4 * i) - ReadLod<float>(token.camera, 4 * i);
            moved += dx * dx;
        }
        // Discard cached requests on cuts, large moves, a break in cadence or a period change.
        if (!(moved <= 64 && std::abs(dot) >= 0.9659f) || token.ms - prior.ms > 250 ||
            token.frame <= prior.frame || token.frame - prior.frame > period || period != prior.period) {
            ++sharedLodEpoch;
            sharedLodLastView[0] = sharedLodLastView[1] = {};
        }
    }
    token.epoch = sharedLodEpoch;
    sharedLodLastView[view] = sharedLodCamera = token;
    ReleaseSRWLockExclusive(&sharedLodLock);
    ReleaseSRWLockShared(&viewLock);
}

bool SharedLodViewMatches() {
    return sharedLodCamera.frame &&
           std::memcmp(sharedLodCamera.camera, reinterpret_cast<const void*>(imageBase + kCameraBlockRva),
                       sizeof(sharedLodCamera.camera)) == 0;
}

struct SharedLodRequest {
    std::uint64_t frame, epoch;
    float anchor[3], raw, effective;
    std::uint8_t detail[5];
    std::uint8_t c8, cb;
};
struct SharedLodEntry {
    const std::uint8_t* persistent;
    const std::uint8_t* settings;
    std::uintptr_t owner;
    std::uint32_t key;
    SharedLodRequest requests[2];
    SharedLodRequest preceding[2];
    struct Visibility {
        std::uint64_t frame, epoch, ms;
        float anchor[3];
        std::uint8_t nativeMask;
    } visibility[2];
};
SharedLodEntry sharedLodCache[kLodCacheSlots]{};

SharedLodEntry& SharedLodEntryFor(const std::uint8_t* persistent, const std::uint8_t* settings, std::uint32_t key) {
    const auto hash = (reinterpret_cast<std::uintptr_t>(persistent) >> 4) ^ (key * 0x9E3779B9u) ^
                      (reinterpret_cast<std::uintptr_t>(settings) >> 3);
    return sharedLodCache[hash & (kLodCacheSlots - 1)];
}

bool IsSharedLodGroup(const std::uint8_t* group) {
    const auto address = reinterpret_cast<std::uintptr_t>(group);
    const auto first = imageBase + kLodFirstGroup;
    return address >= first && address - first <= 3 * 0xE8 && (address - first) % 0xE8 == 0;
}

bool SharedLodKeySelected(std::uint32_t key) {
    for (const auto wanted : sharedLodTraceKeys) {
        if (wanted && key == wanted) return true;
    }
    return false;
}

bool TraceSharedLodKey(std::uint32_t key) {
    return SharedLodKeySelected(key) &&
           sharedLodLines.fetch_add(1, std::memory_order_relaxed) < 4096;
}

using LodBatch = void (*)(std::uint8_t*, unsigned, unsigned);
LodBatch originalLodBatch = nullptr;
thread_local std::uint64_t sharedLodBatchFrame = 0;

void ObserveLodBatch(std::uint8_t* group, unsigned from, unsigned to) {
    const auto previous = sharedLodBatchFrame;
    AcquireSRWLockShared(&sharedLodLock);
    sharedLodBatchFrame = IsSharedLodGroup(group) && SharedLodViewMatches() ? sharedLodCamera.frame : 0;
    ReleaseSRWLockShared(&sharedLodLock);
    originalLodBatch(group, from, to);
    sharedLodBatchFrame = previous;
}

void ObserveLodAdjust(const void* setting, const std::uint8_t* work, const std::uint8_t* persistent) {
    const auto* settings = static_cast<const std::uint8_t*>(setting);
    if (!sharedLodBatchFrame || !settings || !work || !persistent || !IsSharedLodGroup(reinterpret_cast<const std::uint8_t*>(reinterpret_cast<std::uintptr_t>(settings) - 0x44)) || settings[9] != 1 ||
        ReadLod<const std::uint8_t*>(work, 0xD0) != persistent) return;
    const auto owner = ReadLod<std::uintptr_t>(work, 0x40);
    const auto key = ReadLod<std::uint32_t>(work, 0x48);
    if (!key || !owner || (persistent[0xCB] & 1)) return;

    AcquireSRWLockExclusive(&sharedLodLock);
    if (sharedLodBatchFrame == sharedLodCamera.frame && SharedLodViewMatches()) {
        auto& entry = SharedLodEntryFor(persistent, settings, key);
        if (entry.persistent != persistent || entry.settings != settings || entry.owner != owner || entry.key != key)
            entry = {persistent, settings, owner, key, {}, {}, {}};
        auto& request = entry.requests[sharedLodCamera.view];
        if ((sharedLodHold || traceSharedLodHold) && SharedLodKeySelected(key) && request.frame != sharedLodCamera.frame)
            entry.preceding[sharedLodCamera.view] = request;
        request.frame = sharedLodCamera.frame;
        request.epoch = sharedLodCamera.epoch;
        std::memcpy(request.anchor, work + 0x10, sizeof(request.anchor));
        request.raw = ReadLod<float>(work, 0x4C);
        request.effective = ReadLod<float>(work, 0x68);
        std::memcpy(request.detail, work + 0x84, sizeof(request.detail));
        request.c8 = work[0xC8];
        request.cb = work[0xCB];
    }
    ReleaseSRWLockExclusive(&sharedLodLock);
}

// Only borrow an affirmative native visibility bit. The other view keeps its
// own raw witness, and both requests still go through the native quota allocator.
void PrepareSharedLodVisibility(const void* setting, std::uint8_t* work, std::uint32_t key) {
    if (!sharedLodVisibility || !sharedLodBatchFrame || !setting) return;
    if (sharedLodTraceKeys[0] && !SharedLodKeySelected(key)) return;  // no keys: every character
    const auto* settings = static_cast<const std::uint8_t*>(setting);
    if (!IsSharedLodGroup(reinterpret_cast<const std::uint8_t*>(reinterpret_cast<std::uintptr_t>(settings) - 0x44)) ||
        settings[9] != 1) return;
    const auto* persistent = ReadLod<const std::uint8_t*>(work, 0xD0);
    const auto owner = ReadLod<std::uintptr_t>(work, 0x40);
    if (!persistent || !owner || (persistent[0xCB] & 1) || (work[0xCB] & 1)) return;

    SharedLodEntry::Visibility local{}, other{};
    local.nativeMask = work[0xC8];
    std::memcpy(local.anchor, work + 0x10, sizeof(local.anchor));
    local.ms = GetTickCount64();
    float anchorDeltaSquared = 0;
    int view = -1;
    bool use = false;
    AcquireSRWLockExclusive(&sharedLodLock);
    if (sharedLodBatchFrame == sharedLodCamera.frame && SharedLodViewMatches() &&
        local.ms >= sharedLodCamera.ms && local.ms - sharedLodCamera.ms <= 150) {
        view = sharedLodCamera.view;
        local.frame = sharedLodCamera.frame;
        local.epoch = sharedLodCamera.epoch;
        auto& entry = SharedLodEntryFor(persistent, settings, key);
        if (entry.persistent != persistent || entry.settings != settings || entry.owner != owner || entry.key != key)
            entry = {persistent, settings, owner, key, {}, {}, {}};
        other = entry.visibility[1 - view];
        entry.visibility[view] = local;
        for (int i = 0; i < 3; ++i) {
            const float dx = local.anchor[i] - other.anchor[i];
            anchorDeltaSquared += dx * dx;
        }
        use = local.nativeMask == 0 && (other.nativeMask & 1) && other.frame &&
              local.frame - 1 == other.frame && other.epoch == local.epoch &&
              local.ms >= other.ms && local.ms - other.ms <= 150 &&
              anchorDeltaSquared <= 1.0f;
        if (use) work[0xC8] |= 1;
    }
    ReleaseSRWLockExclusive(&sharedLodLock);
    if (use && sharedLodVisibilityLines.fetch_add(1, std::memory_order_relaxed) < (sharedLodTraceKeys[0] ? 512u : 8u)) {
        SHVI_LOG("coop lod visibility: f=%llu view=P%d key=%08X persistent=%p work=%p mask=%02X other=%02X used=01",
                 static_cast<unsigned long long>(local.frame), view + 1, key, persistent, work,
                 local.nativeMask, other.nativeMask);
    }
}

using LodMaskRefresh = bool (*)(std::uint8_t*);
LodMaskRefresh originalLodMaskRefresh = nullptr;
std::atomic<unsigned> sharedLodMaskWrites{0};

bool TraceSharedLodMaskRefresh(std::uint8_t* persistent) {
    if (!persistent) return originalLodMaskRefresh(persistent);
    const auto key = ReadLod<std::uint32_t>(persistent, 0x48);
    const auto before = persistent[0xC8];
    const auto result = originalLodMaskRefresh(persistent);
    if (result && SharedLodKeySelected(key) &&
        sharedLodMaskWrites.fetch_add(1, std::memory_order_relaxed) < 2048) {
        const auto caller = reinterpret_cast<std::uintptr_t>(_ReturnAddress());
        SHVI_LOG("coop lod visibility source: ms=%llu tid=%lu caller=%llX key=%08X persistent=%p mask=%02X->%02X",
                 static_cast<unsigned long long>(GetTickCount64()), GetCurrentThreadId(),
                 static_cast<unsigned long long>(caller - imageBase), key, persistent, before, persistent[0xC8]);
    }
    return result;
}

using LodAllocate = void (*)(std::uint8_t*);
LodAllocate originalLodAllocate = nullptr;

void AllocateSharedLod(std::uint8_t* group) {
    if (!IsSharedLodGroup(group) || group[0x4D] != 1) {
        originalLodAllocate(group);
        return;
    }
    const auto count = ReadLod<unsigned>(group, 4);
    auto* entries = ReadLod<std::uint8_t*>(group, 8);
    if (!count || count > kLodMaxGroup || !entries) {
        originalLodAllocate(group);
        return;
    }

    SharedLodView token{};
    const auto* settings = group + 0x44;
    const auto now = GetTickCount64();
    AcquireSRWLockShared(&sharedLodLock);
    if (SharedLodViewMatches() && now - sharedLodCamera.ms <= 150) {
        token = sharedLodCamera;
        const auto otherToken = sharedLodLastView[1 - token.view];
        const bool pair = otherToken.frame && otherToken.frame < token.frame && otherToken.epoch == token.epoch &&
                          token.frame - otherToken.frame < token.period && now - otherToken.ms <= 150;
        for (unsigned i = 0; i < count; ++i) {
            auto* work = entries + i * kLodWorkStride;
            const auto* persistent = ReadLod<const std::uint8_t*>(work, 0xD0);
            if (!persistent || (persistent[0xCB] & 1) || !ReadLod<std::uintptr_t>(persistent, 0x40)) continue;
            const auto key = ReadLod<std::uint32_t>(work, 0x48);
            const auto& record = SharedLodEntryFor(persistent, settings, key);
            if (record.persistent != persistent || record.settings != settings || record.key != key ||
                record.owner != ReadLod<std::uintptr_t>(persistent, 0x40)) continue;
            const auto& local = record.requests[token.view];
            const auto& remote = record.requests[1 - token.view];
            if (local.frame != token.frame || local.epoch != token.epoch ||
                std::memcmp(work + 0x84, local.detail, sizeof(local.detail)) != 0 || work[0xC8] != local.c8) continue;
            const bool fresh = pair && remote.frame == otherToken.frame && remote.epoch == token.epoch;
            float anchorDelta = 0;
            for (int axis = 0; axis < 3; ++axis) {
                const auto dx = local.anchor[axis] - remote.anchor[axis];
                anchorDelta += dx * dx;
            }
            // Only a freshly evaluated native visible/detail request can improve the live candidate.
            // Special LODs, changed anchors, explicit entity overrides and dead owners stay native.
            const bool takeRemote = fresh && (remote.c8 & 1) && (remote.cb & 1) == 0 &&
                                    remote.detail[0] <= 4 && remote.detail[0] < local.detail[0] &&
                                    local.detail[0] <= 4 &&
                                    anchorDelta <= 9 && std::isfinite(remote.raw) && std::isfinite(remote.effective) &&
                                    ReadLod<std::uint16_t>(work, 0xC2) == 0 &&
                                    ((local.cb ^ remote.cb) & 0xA0) == 0;
            // The allocator must already count geometry for this record in this view.
            // Its visibility/override inputs remain native, including in the publication.
            const bool quotaGate = (local.c8 & 0xFB) || (local.cb & 2);
            if (TraceSharedLodKey(key)) {
                SHVI_LOG("coop lod request f=%llu view=P%d key=%08X persistent=%p batch=%zu local=%u c8=%02X "
                         "other=%u other_c8=%02X fresh=%u proposed=%u raw=%.2f effective=%.2f quota_gate=%u mode=%s",
                         static_cast<unsigned long long>(token.frame), token.view + 1, key,
                         static_cast<const void*>(persistent), static_cast<std::size_t>((reinterpret_cast<std::uintptr_t>(group) -
                         imageBase - kLodFirstGroup) / 0xE8), local.detail[0], local.c8, remote.detail[0],
                         remote.c8, static_cast<unsigned>(fresh), takeRemote ? remote.detail[0] : local.detail[0],
                         takeRemote ? remote.raw : local.raw, takeRemote ? remote.effective : local.effective,
                         static_cast<unsigned>(quotaGate), sharedLodHold ? "hold" : sharedLodMerge ? "merge" : "observe");
            }
            if ((sharedLodHold || traceSharedLodHold) && SharedLodKeySelected(key)) {
                const auto& prior = record.preceding[token.view];
                float shift = 0;
                for (int axis = 0; axis < 3; ++axis) {
                    const float delta = local.anchor[axis] - prior.anchor[axis];
                    shift += delta * delta;
                }
                // Compare native requests from the same view. A single downgrade
                // gets one revisit near the threshold. In particular, do not feed
                // the held request into the next observation or open the gate.
                const char* rejection = nullptr;
                if (!quotaGate) rejection = "quota";
                else if (token.period != 2 || token.frame < 3 || prior.frame != token.frame - 2)
                    rejection = "cadence";
                else if (prior.epoch != token.epoch) rejection = "epoch";
                else if (local.detail[0] > 4 || local.detail[0] != prior.detail[0] + 1)
                    rejection = "native_step";
                else if (prior.detail[2] != prior.detail[0]) rejection = "secondary";
                else if (!(local.c8 & prior.c8 & 1)) rejection = "visibility";
                else if ((local.cb ^ prior.cb) & 0xA3) rejection = "flags";
                else if (ReadLod<std::uint16_t>(work, 0xC2) != 0) rejection = "override";
                else if (!(shift <= 0.25f)) rejection = "anchor";
                else if (!(prior.raw > 0 && std::isfinite(local.raw) && std::isfinite(prior.raw) &&
                           std::abs(local.raw - prior.raw) <= 0.05f * prior.raw)) rejection = "raw";
                else if (!(local.effective >= prior.effective && std::isfinite(local.effective) &&
                           prior.effective > 0 && std::isfinite(prior.effective) &&
                           local.effective <= 1.05f * prior.effective)) rejection = "effective";

                if (traceSharedLodHold && local.detail[0] != prior.detail[0] &&
                    sharedLodHoldChecks.fetch_add(1, std::memory_order_relaxed) < 1024) {
                    int slot = -1;
                    const int ped = LocalPedOfKey(key, &slot);
                    SHVI_LOG("coop lod hold_check f=%llu prior=%llu view=P%d key=%08X ped=P%d slot=%d "
                             "mode=%s first=%s gate=%u lod=%u/%u c8=%02X/%02X epochs=%llu/%llu "
                             "raw=%.6g/%.6g effective=%.6g/%.6g shift2=%.6g",
                             static_cast<unsigned long long>(token.frame),
                             static_cast<unsigned long long>(prior.frame), token.view + 1, key, ped + 1, slot,
                             sharedLodHold ? "hold" : sharedLodMerge ? "merge" : "observe",
                             rejection ? rejection : "eligible", static_cast<unsigned>(quotaGate),
                             prior.detail[0], local.detail[0], prior.c8, local.c8,
                             static_cast<unsigned long long>(prior.epoch),
                             static_cast<unsigned long long>(local.epoch),
                             prior.raw, local.raw, prior.effective, local.effective, shift);
                }
                if (sharedLodHold && !rejection) {
                    work[0x84] = prior.detail[0];
                    work[0x86] = prior.detail[2];
                    if (TraceSharedLodKey(key))
                        SHVI_LOG("coop lod hold f=%llu view=P%d key=%08X native=%u submitted=%u",
                                 static_cast<unsigned long long>(token.frame), token.view + 1, key,
                                 local.detail[0], prior.detail[0]);
                }
            }
            if (!takeRemote || !quotaGate || !sharedLodMerge) continue;
            std::memcpy(work + 0x4C, &remote.raw, sizeof(remote.raw));
            std::memcpy(work + 0x68, &remote.effective, sizeof(remote.effective));
            // Keep the live previous level (+85) and the separate secondary
            // selection (+87/+88), which the allocator counts independently.
            work[0x84] = remote.detail[0];
            work[0x86] = remote.detail[2];
        }
    }
    ReleaseSRWLockShared(&sharedLodLock);
    originalLodAllocate(group);
    if (!token.frame || !sharedLodTraceKeys[0] || ReadLod<unsigned>(group, 4) != count ||
        ReadLod<std::uint8_t*>(group, 8) != entries) return;
    for (unsigned i = 0; i < count; ++i) {
        auto* work = entries + i * kLodWorkStride;
        const auto key = ReadLod<std::uint32_t>(work, 0x48);
        if (!TraceSharedLodKey(key)) continue;
        const auto* persistent = ReadLod<const std::uint8_t*>(work, 0xD0);
        if (!persistent || (persistent[0xCB] & 1) || !ReadLod<std::uintptr_t>(persistent, 0x40)) continue;
        SHVI_LOG("coop lod allocated f=%llu view=P%d key=%08X persistent=%p geom=%u secondary=%u tier=%u c8=%02X raw=%.2f",
                 static_cast<unsigned long long>(token.frame), token.view + 1, key,
                 static_cast<const void*>(persistent), persistent[0x84], persistent[0x87],
                 persistent[0x78], persistent[0xC8], ReadLod<float>(persistent, 0x4C));
    }
}
