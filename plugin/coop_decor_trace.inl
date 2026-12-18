// Optional Beta 4 decor diagnostics. Geometry and texture counters use separate native identities.
std::uint32_t decorEcs[8]{};
std::uint32_t decorSlots[8]{};
unsigned decorEcsCount = 0, decorSlotCount = 0;
std::atomic<unsigned> decorGeometryLines{0}, decorMipLines{0};
bool decorUnion = false;
std::atomic<unsigned> decorUnionLines{0};

struct DecorDistanceSample {
    std::uint64_t frame, ms;
    std::uintptr_t taggedEntity;
    const std::uint8_t* state;
    std::uintptr_t model;
    gta6::ecs::PackedPosition anchor;
    float distance, factor;
};

// Only the frame builder supplies a usable view tag. Keep the samples there.
thread_local DecorDistanceSample decorDistances[8][2]{};

int DecorOriginView() {
    float live[3]{};
    std::memcpy(live, reinterpret_cast<const void*>(imageBase + kLodOriginRva), sizeof(live));
    AcquireSRWLockShared(&lodCameraLock);
    bool match[2]{};
    for (int i = 0; i < 2; ++i) {
        float distance = 0;
        for (int j = 0; j < 3; ++j) {
            const float dx = live[j] - lodCamera[i][j];
            distance += dx * dx;
        }
        match[i] = lodCameraFrame[i] && lodLatestFrame - lodCameraFrame[i] <= 2 && distance < 0.25f;
    }
    ReleaseSRWLockShared(&lodCameraLock);
    return match[0] == match[1] ? 0 : (match[0] ? 1 : 2);
}

constexpr unsigned kDiscoveryLineLimit = 8192;
constexpr unsigned kDecorPerBand = 4;
constexpr float kDecorRadius = 50;

struct DecorCandidate {
    std::uint32_t key;
    std::uintptr_t entity, model;
    const void* state;
    gta6::ecs::Vec3 position;
    float range2, distance, factor;
    int origin, selected, applied, bounded, shown;
};
struct DecorDiscoveryFrame {
    std::uint64_t frame;
    int view;
    bool valid[2];
    gta6::ecs::Vec3 center[2];
    DecorCandidate candidates[2][3][kDecorPerBand];
};
// The selector runs on worker threads, not on the frame builder (D-05 run: 0 lines with a thread_local frame).
// One shared frame, opened by the builder and flushed when the next one starts, so late worker calls still count.
DecorDiscoveryFrame decorDiscovery{};
SRWLOCK decorDiscoveryLock = SRWLOCK_INIT;
std::atomic<bool> decorDiscoveryOpen{false};
unsigned decorDiscoveryLines = 0;
std::atomic<std::uint32_t> decorCalls{0}, decorPrimary{0}, decorInFrame{0}, decorBuilder{0};
std::atomic<std::uint32_t> decorCallers[8]{};

// The script may remove P2 between frames. Copy the packed position without
// keeping or dereferencing the game pointer after the snapshot.
bool ReadDecorPlayerPosition(std::uintptr_t ped, gta6::ecs::Vec3* position) {
    if (!ped) return false;
    __try {
        *position = gta6::ecs::Decode(ReadLod<gta6::ecs::PackedPosition>(
            reinterpret_cast<const std::uint8_t*>(ped), gta6::ecs::object::kPosition));
        return std::isfinite(position->x) && std::isfinite(position->y) && std::isfinite(position->z);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void FlushDecorDiscovery();

void BeginDecorDiscovery(std::uint64_t frame, int view) {
    AcquireSRWLockExclusive(&decorDiscoveryLock);
    FlushDecorDiscovery();
    if (discoverDecorPlayers && lodSelectInstalled && view >= 0 && frame % 64 < 8 &&
        decorDiscoveryLines < kDiscoveryLineLimit) {
        decorDiscovery = {};
        decorDiscovery.view = view;
        const auto p1 = playerPedGlobal ? ReadLod<std::uintptr_t>(
            reinterpret_cast<const std::uint8_t*>(playerPedGlobal), 0) : 0;
        decorDiscovery.valid[0] = ReadDecorPlayerPosition(p1, &decorDiscovery.center[0]);
        decorDiscovery.valid[1] = ReadDecorPlayerPosition(localPed[1].load(std::memory_order_relaxed),
                                                         &decorDiscovery.center[1]);
        if (decorDiscovery.valid[0] || decorDiscovery.valid[1]) decorDiscovery.frame = frame;
    }
    decorDiscoveryOpen.store(decorDiscovery.frame != 0, std::memory_order_release);
    ReleaseSRWLockExclusive(&decorDiscoveryLock);
    static ULONGLONG next = 0;
    const auto now = GetTickCount64();
    if (now >= next) {
        next = now + 10000;
        char callers[160]{};
        int used = 0;
        for (auto& c : decorCallers) {
            const auto rva = c.load(std::memory_order_relaxed);
            if (rva && used < 150) used += std::snprintf(callers + used, sizeof(callers) - used, " %X", rva);
        }
        SHVI_LOG("coop decor: discovery select calls=%u primary=%u in_frame=%u builder_thread=%u lines=%u callers%s",
                 decorCalls.load(), decorPrimary.load(), decorInFrame.load(), decorBuilder.load(),
                 decorDiscoveryLines, callers);
    }
}

void ObserveDecorDiscovery(const std::uint8_t* state, std::uintptr_t entity, float distance,
                           float factor, int selected, std::uintptr_t caller) {
    constexpr std::uintptr_t kPrimaryCallReturn = 0x3D440BA;
    decorCalls.fetch_add(1, std::memory_order_relaxed);
    const auto rva = static_cast<std::uint32_t>(caller - imageBase);
    for (auto& c : decorCallers) {
        auto seen = c.load(std::memory_order_relaxed);
        if (seen == rva) break;
        if (!seen && c.compare_exchange_strong(seen, rva)) break;
        if (seen == rva) break;
    }
    if (decorBuildThreadView >= 0) decorBuilder.fetch_add(1, std::memory_order_relaxed);
    if (caller != imageBase + kPrimaryCallReturn) return;
    decorPrimary.fetch_add(1, std::memory_order_relaxed);
    if (!decorDiscoveryOpen.load(std::memory_order_acquire) || !state || !entity) return;
    const auto* object = reinterpret_cast<const std::uint8_t*>(entity);
    const auto key = ReadLod<std::uint32_t>(object, gta6::ecs::object::kEntityId);
    const auto model = ReadLod<std::uintptr_t>(state, 0x298);
    if (!key || !model) return;
    const auto position = gta6::ecs::Decode(ReadLod<gta6::ecs::PackedPosition>(object, gta6::ecs::object::kPosition));
    const int applied = ReadLod<std::int32_t>(state, 0x4AC);
    const int bounded = ReadLod<std::int32_t>(state, 0x4B0);
    const int shown = ReadLod<std::int32_t>(state, 0x4B4);
    const int origin = DecorOriginView();
    AcquireSRWLockExclusive(&decorDiscoveryLock);
    auto& frame = decorDiscovery;
    if (frame.frame) decorInFrame.fetch_add(1, std::memory_order_relaxed);
    for (int p = 0; frame.frame && p < 2; ++p) {
        if (!frame.valid[p]) continue;
        const auto& center = frame.center[p];
        const float dx = position.x - center.x, dy = position.y - center.y, dz = position.z - center.z;
        const float range2 = dx * dx + dy * dy + dz * dz;
        if (!(range2 <= kDecorRadius * kDecorRadius)) continue;
        const unsigned band = range2 <= 100 ? 0 : range2 <= 625 ? 1 : 2;
        auto& candidates = frame.candidates[p][band];
        auto* pick = &candidates[0];
        for (auto& sample : candidates) {
            if (sample.key == key && sample.entity == entity && sample.state == state && sample.model == model) {
                pick = &sample;
                break;
            }
            if (!sample.key || (pick->key && sample.range2 > pick->range2)) pick = &sample;
        }
        const bool same = pick->key == key && pick->entity == entity && pick->state == state && pick->model == model;
        if (pick->key && !same && pick->range2 <= range2) continue;
        *pick = {key, entity, model, state, position, range2, distance, factor, origin,
                 selected, applied, bounded, shown};
    }
    ReleaseSRWLockExclusive(&decorDiscoveryLock);
}

void EndDecorDiscovery() {}  // flushed by the next BeginDecorDiscovery: worker calls may land after the build

// Under decorDiscoveryLock.
void FlushDecorDiscovery() {
    const auto& frame = decorDiscovery;
    if (!frame.frame) return;
    for (int p = 0; p < 2; ++p) {
        for (const auto& band : frame.candidates[p]) {
            for (const auto& hit : band) {
                if (!hit.key || decorDiscoveryLines >= kDiscoveryLineLimit) continue;
                ++decorDiscoveryLines;
                SHVI_LOG("coop decor discover frame=%llu center=P%d view=P%d origin=P%d "
                         "ecs=%08X entity=%p data=%p model=%p "
                         "xyz=%.3f,%.3f,%.3f player=%.3f,%.3f,%.3f range=%.2f "
                         "dist=%.4g factor=%.4g selected=%d state=%d/%d/%d",
                         static_cast<unsigned long long>(frame.frame), p + 1, frame.view + 1, hit.origin,
                         hit.key, reinterpret_cast<const void*>(hit.entity), hit.state,
                         reinterpret_cast<const void*>(hit.model), hit.position.x, hit.position.y, hit.position.z,
                         frame.center[p].x, frame.center[p].y, frame.center[p].z, std::sqrt(hit.range2),
                         hit.distance, hit.factor, hit.selected, hit.applied, hit.bounded, hit.shown);
            }
        }
    }
    decorDiscovery.frame = 0;
    if (decorDiscoveryLines == kDiscoveryLineLimit) SHVI_LOG("coop decor: discovery line limit reached");
}

// D-05: one LOD distance for both views (default; TWINPORT_LOD_UNION=0 turns it off). The level state of an object (+0x4AC applied,
// +0x4B0 bounded, +0x4B4 shown) is shared by the two views: when each view selects from its own camera, an
// object 22 m from P1 and 90 m from P2 is asked for level 1 then 3 on alternate frames and never settles
// (decor-A: shown 3 for P1 at 22 m). The selector gets the nearer of the two views' distances instead.
// The calls come from worker threads, so the view is the live LOD origin's, not the builder's.
bool lodUnionAll = false;
struct LodUnionSlot {
    const std::uint8_t* state;
    std::uintptr_t entity, model;
    float distance[2];
    std::uint64_t ms[2];
};
constexpr unsigned kUnionStripes = 64, kUnionPerStripe = 256, kUnionProbe = 16;
LodUnionSlot lodUnionSlots[kUnionStripes][kUnionPerStripe]{};
SRWLOCK lodUnionLocks[kUnionStripes]{};
std::atomic<std::uint32_t> lodUnionCalls{0}, lodUnionApplied{0}, lodUnionEvicted{0}, lodUnionNoView{0},
    lodUnionReset{0}, lodUnionStale{0}, lodUnionFarther{0}, lodUnionPredictive{0};

float UnionLodDistance(const std::uint8_t* state, std::uintptr_t entity, float distance) {
    const int view = DecorOriginView() - 1;
    if (view < 0) {
        lodUnionNoView.fetch_add(1, std::memory_order_relaxed);
        return distance;
    }
    const auto model = ReadLod<std::uintptr_t>(state, 0x298);
    if (!model) return distance;
    const auto now = GetTickCount64();
    const auto h = (reinterpret_cast<std::uintptr_t>(state) >> 4) * 0x9E3779B97F4A7C15ull;
    const unsigned stripe = static_cast<unsigned>(h >> 58), home = static_cast<unsigned>(h >> 32) % kUnionPerStripe;
    float result = distance;
    AcquireSRWLockExclusive(&lodUnionLocks[stripe]);
    LodUnionSlot* slot = nullptr;
    LodUnionSlot* oldest = nullptr;
    for (unsigned i = 0; i < kUnionProbe && !slot; ++i) {
        auto& s = lodUnionSlots[stripe][(home + i) % kUnionPerStripe];
        if (s.state == state) slot = &s;
        else if (!oldest || std::max(s.ms[0], s.ms[1]) < std::max(oldest->ms[0], oldest->ms[1])) oldest = &s;
    }
    if (!slot || slot->entity != entity || slot->model != model) {
        if (!slot) {
            slot = oldest;
            if (slot->state) lodUnionEvicted.fetch_add(1, std::memory_order_relaxed);
        }
        if (slot->state == state) lodUnionReset.fetch_add(1, std::memory_order_relaxed);
        *slot = {state, entity, model, {distance, distance}, {0, 0}};
    }
    slot->distance[view] = distance;
    slot->ms[view] = now;
    const float peer = slot->distance[1 - view];
    const auto age = now - slot->ms[1 - view];
    if (age > 150) lodUnionStale.fetch_add(1, std::memory_order_relaxed);
    else if (peer < distance) result = peer;
    else lodUnionFarther.fetch_add(1, std::memory_order_relaxed);
    ReleaseSRWLockExclusive(&lodUnionLocks[stripe]);
    const auto calls = lodUnionCalls.fetch_add(1, std::memory_order_relaxed) + 1;
    if (result != distance) lodUnionApplied.fetch_add(1, std::memory_order_relaxed);
    static std::atomic<std::uint64_t> next{0};
    auto due = next.load(std::memory_order_relaxed);
    if (now >= due && next.compare_exchange_strong(due, now + 10000))
        SHVI_LOG("coop lod union: calls=%u nearer_view_used=%u peer_farther=%u peer_stale=%u no_view=%u reset=%u "
                 "evicted=%u predictive=%u", calls, lodUnionApplied.load(), lodUnionFarther.load(), lodUnionStale.load(),
                 lodUnionNoView.load(), lodUnionReset.load(), lodUnionEvicted.load(), lodUnionPredictive.load());
    return result;
}

float StableDecorDistance(const std::uint8_t* state, std::uintptr_t taggedEntity, float distance,
                          float factor, std::uintptr_t caller) {
    if (lodUnionAll) {
        if (!state || caller != imageBase + 0x3D440BA || !std::isfinite(distance) || distance < 0 ||
            !std::isfinite(factor) || factor <= 0) return distance;
        // shortcut: the predictive branch (+0x4DC > 0) also gets the nearer distance; D-05 measures how often.
        if (!(ReadLod<float>(state, 0x4DC) <= 0)) lodUnionPredictive.fetch_add(1, std::memory_order_relaxed);
        const auto entity = taggedEntity & ~std::uintptr_t{0xF};
        return entity ? UnionLodDistance(state, entity, distance) : distance;
    }
    // Primary selector call and the ordinary threshold branch. The refinement
    // call and the predictive branch consume additional native state.
    constexpr std::uintptr_t kPrimaryCallReturn = 0x3D440BA;
    const int view = decorBuildThreadView;
    if (!decorUnion || !state || view < 0 || caller != imageBase + kPrimaryCallReturn ||
        !std::isfinite(distance) || distance < 0 || !std::isfinite(factor) || factor <= 0 ||
        !(ReadLod<float>(state, 0x4DC) <= 0)) return distance;
    const auto* entity = reinterpret_cast<const std::uint8_t*>(taggedEntity & ~std::uintptr_t{0xF});
    if (!entity) return distance;
    const auto key = ReadLod<std::uint32_t>(entity, 0x9C);
    unsigned index = 0;
    while (index < decorEcsCount && decorEcs[index] != key) ++index;
    if (index == decorEcsCount || DecorOriginView() != view + 1) return distance;
    const auto frame = latestBuiltFrame.load(std::memory_order_relaxed);
    const auto model = ReadLod<std::uintptr_t>(state, 0x298);
    if (!model || !frame) return distance;
    const auto anchor = ReadLod<gta6::ecs::PackedPosition>(entity, gta6::ecs::object::kPosition);
    const auto now = GetTickCount64();
    const auto peer = decorDistances[index][1 - view];
    decorDistances[index][view] = {frame, now, taggedEntity, state, model, anchor, distance, factor};
    if (peer.frame != frame - 1 || now - peer.ms > 150 || peer.taggedEntity != taggedEntity ||
        peer.state != state || peer.model != model || peer.factor != factor ||
        std::memcmp(&peer.anchor, &anchor, sizeof(anchor)) || peer.distance >= distance) return distance;
    if (decorUnionLines.fetch_add(1, std::memory_order_relaxed) < 1024)
        SHVI_LOG("coop decor union f=%llu view=P%d ecs=%08X native=%.2f input=%.2f",
                 static_cast<unsigned long long>(frame), view + 1, key, distance, peer.distance);
    return peer.distance;
}

void LogDecorGeometry(const std::uint8_t* state, std::uintptr_t entity, float distance, int selected) {
    if (!decorEcsCount || !state || !entity || decorGeometryLines.load(std::memory_order_relaxed) >= 4096) return;
    std::uint32_t id = 0;
    std::memcpy(&id, reinterpret_cast<const void*>(entity + 0x9C), sizeof(id));
    unsigned i = 0;
    while (i < decorEcsCount && decorEcs[i] != id) ++i;
    if (i == decorEcsCount || decorGeometryLines.fetch_add(1, std::memory_order_relaxed) >= 4096) return;

    std::int32_t applied = 0, bounded = 0, shown = 0;
    std::memcpy(&applied, state + 0x4AC, sizeof(applied));
    std::memcpy(&bounded, state + 0x4B0, sizeof(bounded));
    std::memcpy(&shown, state + 0x4B4, sizeof(shown));
    SHVI_LOG("coop decor geometry ms=%llu frame=%llu ecs=%08X entity=%p build_thread_view=P%d "
             "origin_view=P%d dist=%.2f selected=%d state=%d/%d/%d",
             static_cast<unsigned long long>(GetTickCount64()),
             static_cast<unsigned long long>(latestBuiltFrame.load(std::memory_order_relaxed)),
             id, reinterpret_cast<const void*>(entity), decorBuildThreadView + 1, DecorOriginView(),
             distance, selected, applied, bounded, shown);
}

constexpr std::uintptr_t kDecorMipAddRva = 0xFCFB0;
constexpr std::uintptr_t kDecorMipSlotsRva = 0x9C3E108;
using DecorMipAdd = std::uint64_t (*)(std::uint64_t, const std::uint8_t*, std::uint64_t, std::uint64_t);
DecorMipAdd originalDecorMipAdd = nullptr;

std::uint64_t TraceDecorMip(std::uint64_t job, const std::uint8_t* info, std::uint64_t target, std::uint64_t priority) {
    if (!info || decorMipLines.load(std::memory_order_relaxed) >= 4096)
        return originalDecorMipAdd(job, info, target, priority);
    std::uint16_t index = 0;
    std::memcpy(&index, info + 6, sizeof(index));
    unsigned i = 0;
    while (i < decorSlotCount && decorSlots[i] != index) ++i;
    if (i == decorSlotCount || decorMipLines.fetch_add(1, std::memory_order_relaxed) >= 4096)
        return originalDecorMipAdd(job, info, target, priority);

    const auto* slots = *reinterpret_cast<const std::uint8_t* const*>(imageBase + kDecorMipSlotsRva);
    const auto* slot = slots ? slots + 16 * index : nullptr;
    const void* texture = nullptr;
    unsigned queued = 255, resident = 255;
    if (slot) {
        std::memcpy(&texture, slot, sizeof(texture));
        queued = slot[13];
        resident = slot[14];
    }
    const auto outcome = originalDecorMipAdd(job, info, target, priority);
    SHVI_LOG("coop decor mip ms=%llu frame=%llu slot=%04X tex=%p requested=%u last_queued=%u "
             "resident_at_request=%u outcome=%llu",
             static_cast<unsigned long long>(GetTickCount64()),
             static_cast<unsigned long long>(latestBuiltFrame.load(std::memory_order_relaxed)),
             static_cast<unsigned>(index), texture, static_cast<unsigned>(target & 0xFF),
             queued, resident, static_cast<unsigned long long>(outcome));
    return outcome;
}

unsigned ReadDecorList(const char* variable, std::uint32_t (&values)[8], std::size_t digits) {
    char text[80]{};
    const auto length = GetEnvironmentVariableA(variable, text, sizeof(text));
    if (!length || length >= sizeof(text)) return 0;
    const char* at = text;
    unsigned count = 0;
    while (count < 8 && std::strspn(at, "0123456789abcdefABCDEF") == digits) {
        char* next = nullptr;
        values[count++] = std::strtoul(at, &next, 16);
        if (!*next) return count;
        if (*next != ',') return 0;
        at = next + 1;
    }
    return 0;
}

// Read-only diagnostic around the native update that encloses both selector calls.
constexpr std::uintptr_t kDecorUpdateRva = 0x3D43BD0;
constexpr unsigned kDecorUpdateLinesPerKey = 512;
using DecorUpdate = void (*)(std::uint8_t*);
DecorUpdate originalDecorUpdate = nullptr;
std::uint32_t decorUpdateKeys[8]{};
unsigned decorUpdateCount = 0;
std::atomic<unsigned> decorUpdateLines[8]{};

struct DecorSelectorSample {
    unsigned calls = 0;
    float distance = 0, effective = 0, factor = 0, delta = 0, rate = 0;
    int origin = 0, level = -1;
};

struct DecorUpdateSample {
    const std::uint8_t* state;
    std::uintptr_t entity;
    DecorSelectorSample primary, refinement;
};

// Only correlate the nested calls from this native invocation and its object.
thread_local DecorUpdateSample* decorUpdateSample = nullptr;

void ObserveDecorUpdateSelection(const std::uint8_t* state, std::uintptr_t entity, std::uintptr_t caller,
                                 float distance, float effective, float factor, int level) {
    auto* sample = decorUpdateSample;
    if (!sample || sample->state != state || sample->entity != entity) return;
    const auto rva = caller - imageBase;
    if (rva != 0x3D440BA && rva != 0x3D44505) return;
    auto& hit = rva == 0x3D440BA ? sample->primary : sample->refinement;
    hit = {hit.calls + 1, distance, effective, factor, ReadLod<float>(state, 0x4DC),
           ReadLod<float>(state, 0x4E0), DecorOriginView(), level};
}

struct DecorUpdateLevels {
    std::int32_t applied, bounded, shown;
};

DecorUpdateLevels ReadDecorUpdateLevels(const std::uint8_t* state) {
    return {ReadLod<std::int32_t>(state, 0x4AC), ReadLod<std::int32_t>(state, 0x4B0),
            ReadLod<std::int32_t>(state, 0x4B4)};
}

std::uint32_t ReadDecorUpdateKey(std::uintptr_t entity) {
    __try {
        return ReadLod<std::uint32_t>(reinterpret_cast<const std::uint8_t*>(entity), gta6::ecs::object::kEntityId);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

void TraceDecorUpdate(std::uint8_t* state) {
    const auto frame = latestBuiltFrame.load(std::memory_order_relaxed);
    if (!state || !frame || frame % 64 >= 8) return originalDecorUpdate(state);
    // This path first refreshes the state before dereferencing state+8.
    if (state[0x4EC] == 1) return originalDecorUpdate(state);
    const auto entity = ReadLod<std::uintptr_t>(state, 8) & ~std::uintptr_t{0xF};
    if (!entity) return originalDecorUpdate(state);
    const auto key = ReadDecorUpdateKey(entity);
    unsigned index = 0;
    while (index < decorUpdateCount && decorUpdateKeys[index] != key) ++index;
    if (index == decorUpdateCount || decorUpdateLines[index].load(std::memory_order_relaxed) >= kDecorUpdateLinesPerKey)
        return originalDecorUpdate(state);

    const int origin = DecorOriginView();
    const auto model = ReadLod<std::uintptr_t>(state, 0x298);
    const auto before = ReadDecorUpdateLevels(state);
    const auto previousDistance = ReadLod<float>(state, 0x4D8);
    DecorUpdateSample sample{state, entity, {}, {}};
    auto* prior = decorUpdateSample;
    decorUpdateSample = &sample;
    originalDecorUpdate(state);
    decorUpdateSample = prior;

    const auto frameAfter = latestBuiltFrame.load(std::memory_order_relaxed);
    const int originAfter = DecorOriginView();
    const bool same = (ReadLod<std::uintptr_t>(state, 8) & ~std::uintptr_t{0xF}) == entity &&
                      ReadLod<std::uintptr_t>(state, 0x298) == model;
    const auto after = same ? ReadDecorUpdateLevels(state) : DecorUpdateLevels{};
    if (decorUpdateLines[index].fetch_add(1, std::memory_order_relaxed) >= kDecorUpdateLinesPerKey) return;
    const auto& p = sample.primary;
    const auto& r = sample.refinement;
    SHVI_LOG("coop decor update ms=%llu frame=%llu/%llu origin=P%d/P%d tid=%lu ecs=%08X entity=%p data=%p model=%p "
             "same=%u before=%d/%d/%d after=%d/%d/%d previous=%.9g "
             "primary=%u,P%d,%.9g,%.9g,%.9g,%.9g,%.9g,%d refinement=%u,P%d,%.9g,%.9g,%.9g,%.9g,%.9g,%d",
             static_cast<unsigned long long>(GetTickCount64()), static_cast<unsigned long long>(frame),
             static_cast<unsigned long long>(frameAfter), origin, originAfter, GetCurrentThreadId(), key,
             reinterpret_cast<const void*>(entity), static_cast<const void*>(state), reinterpret_cast<const void*>(model),
             same ? 1u : 0u, before.applied, before.bounded, before.shown, after.applied, after.bounded, after.shown,
             previousDistance, p.calls, p.origin, p.distance, p.effective, p.factor, p.delta, p.rate, p.level,
             r.calls, r.origin, r.distance, r.effective, r.factor, r.delta, r.rate, r.level);
}

void BindDecorTrace(std::size_t size) {
    decorEcsCount = ReadDecorList("TWINPORT_DECOR_LOD_ECS", decorEcs, 8);
    decorUpdateCount = ReadDecorList("TWINPORT_DECOR_LOD_UPDATE_ECS", decorUpdateKeys, 8);
    decorSlotCount = ReadDecorList("TWINPORT_DECOR_MIP_SLOTS", decorSlots, 4);
    char useUnion[4]{};
    decorUnion = decorEcsCount &&
                 GetEnvironmentVariableA("TWINPORT_DECOR_LOD_UNION", useUnion, sizeof(useUnion)) == 1 &&
                 useUnion[0] == '1';
    char discovery[16]{};
    discoverDecorPlayers = GetEnvironmentVariableA("TWINPORT_DECOR_LOD_DISCOVER", discovery, sizeof(discovery)) == 7 &&
                           std::strcmp(discovery, "players") == 0;
    char unionAll[4]{};
    lodUnionAll = !(GetEnvironmentVariableA("TWINPORT_LOD_UNION", unionAll, sizeof(unionAll)) == 1 && unionAll[0] == '0');  // on by default, =0 turns it off
    if (!decorEcsCount && !decorSlotCount && !discoverDecorPlayers && !lodUnionAll && !decorUpdateCount) return;

    constexpr std::uint8_t select[]{0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54};
    if ((decorEcsCount || discoverDecorPlayers || lodUnionAll || decorUpdateCount) && !lodSelectInstalled) {
        lodSelectInstalled = HookAt(kLodSelectRva, select, sizeof(select), reinterpret_cast<void*>(&TraceLodSelect),
                                    reinterpret_cast<void**>(&originalLodSelect), "decor geometry");
    }
    if (decorUpdateCount) {
        constexpr std::uint8_t update[]{0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53,
                                        0x48, 0x81, 0xEC, 0x68, 0x06, 0x00, 0x00};
        const bool installed = lodSelectInstalled && size >= kDecorUpdateRva + sizeof(update) &&
            HookAt(kDecorUpdateRva, update, sizeof(update), reinterpret_cast<void*>(&TraceDecorUpdate),
                   reinterpret_cast<void**>(&originalDecorUpdate), "decor update trace");
        if (!installed) originalDecorUpdate = nullptr;
        SHVI_LOG("coop decor: update trace installed=%u keys=%u budget_per_key=%u", installed ? 1u : 0u,
                 decorUpdateCount, kDecorUpdateLinesPerKey);
    }
    constexpr std::uint8_t add[]{0x41, 0x57, 0x41, 0x56, 0x41, 0x55};
    if (decorSlotCount && size >= kDecorMipSlotsRva + sizeof(void*)) {
        if (!HookAt(kDecorMipAddRva, add, sizeof(add), reinterpret_cast<void*>(&TraceDecorMip),
                    reinterpret_cast<void**>(&originalDecorMipAdd), "decor mip requests")) originalDecorMipAdd = nullptr;
    }
    if (lodUnionAll) SHVI_LOG("coop lod union: one distance for both views installed=%u", lodSelectInstalled ? 1u : 0u);
    if (discoverDecorPlayers)
        SHVI_LOG("coop decor: player discovery installed=%u radius=%.0f budget=%u",
                 static_cast<unsigned>(lodSelectInstalled), kDecorRadius, kDiscoveryLineLimit);
    SHVI_LOG("coop decor: geometry=%u mip=%u (use runner mip diagnostics if the mip hook is already taken)",
             lodSelectInstalled ? decorEcsCount : 0, originalDecorMipAdd ? decorSlotCount : 0);
}

