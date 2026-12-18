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
thread_local DecorDiscoveryFrame decorDiscovery{};
thread_local unsigned decorDiscoveryLines = 0;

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

void BeginDecorDiscovery(std::uint64_t frame, int view) {
    decorDiscovery.frame = 0;
    if (!discoverDecorPlayers || !lodSelectInstalled || view < 0 ||
        frame % 64 >= 8 || decorDiscoveryLines >= kDiscoveryLineLimit) return;
    decorDiscovery = {};
    decorDiscovery.view = view;
    const auto p1 = playerPedGlobal ? ReadLod<std::uintptr_t>(
        reinterpret_cast<const std::uint8_t*>(playerPedGlobal), 0) : 0;
    decorDiscovery.valid[0] = ReadDecorPlayerPosition(p1, &decorDiscovery.center[0]);
    decorDiscovery.valid[1] = ReadDecorPlayerPosition(localPed[1].load(std::memory_order_relaxed),
                                                     &decorDiscovery.center[1]);
    if (decorDiscovery.valid[0] || decorDiscovery.valid[1]) decorDiscovery.frame = frame;
}

void ObserveDecorDiscovery(const std::uint8_t* state, std::uintptr_t entity, float distance,
                           float factor, int selected, std::uintptr_t caller) {
    constexpr std::uintptr_t kPrimaryCallReturn = 0x3D440BA;
    auto& frame = decorDiscovery;
    if (!frame.frame || frame.view != decorBuildThreadView || !state || !entity ||
        caller != imageBase + kPrimaryCallReturn) return;
    const auto* object = reinterpret_cast<const std::uint8_t*>(entity);
    const auto key = ReadLod<std::uint32_t>(object, gta6::ecs::object::kEntityId);
    const auto model = ReadLod<std::uintptr_t>(state, 0x298);
    if (!key || !model) return;
    const auto position = gta6::ecs::Decode(ReadLod<gta6::ecs::PackedPosition>(object, gta6::ecs::object::kPosition));
    const int applied = ReadLod<std::int32_t>(state, 0x4AC);
    const int bounded = ReadLod<std::int32_t>(state, 0x4B0);
    const int shown = ReadLod<std::int32_t>(state, 0x4B4);
    for (int p = 0; p < 2; ++p) {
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
        *pick = {key, entity, model, state, position, range2, distance, factor, DecorOriginView(),
                 selected, applied, bounded, shown};
    }
}

void EndDecorDiscovery() {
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

float StableDecorDistance(const std::uint8_t* state, std::uintptr_t taggedEntity, float distance,
                          float factor, std::uintptr_t caller) {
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

void BindDecorTrace(std::size_t size) {
    decorEcsCount = ReadDecorList("TWINPORT_DECOR_LOD_ECS", decorEcs, 8);
    decorSlotCount = ReadDecorList("TWINPORT_DECOR_MIP_SLOTS", decorSlots, 4);
    char useUnion[4]{};
    decorUnion = decorEcsCount &&
                 GetEnvironmentVariableA("TWINPORT_DECOR_LOD_UNION", useUnion, sizeof(useUnion)) == 1 &&
                 useUnion[0] == '1';
    char discovery[16]{};
    discoverDecorPlayers = GetEnvironmentVariableA("TWINPORT_DECOR_LOD_DISCOVER", discovery, sizeof(discovery)) == 7 &&
                           std::strcmp(discovery, "players") == 0;
    if (!decorEcsCount && !decorSlotCount && !discoverDecorPlayers) return;

    constexpr std::uint8_t select[]{0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54};
    if ((decorEcsCount || discoverDecorPlayers) && !lodSelectInstalled) {
        lodSelectInstalled = HookAt(kLodSelectRva, select, sizeof(select), reinterpret_cast<void*>(&TraceLodSelect),
                                    reinterpret_cast<void**>(&originalLodSelect), "decor geometry");
    }
    constexpr std::uint8_t add[]{0x41, 0x57, 0x41, 0x56, 0x41, 0x55};
    if (decorSlotCount && size >= kDecorMipSlotsRva + sizeof(void*)) {
        if (!HookAt(kDecorMipAddRva, add, sizeof(add), reinterpret_cast<void*>(&TraceDecorMip),
                    reinterpret_cast<void**>(&originalDecorMipAdd), "decor mip requests")) originalDecorMipAdd = nullptr;
    }
    if (discoverDecorPlayers)
        SHVI_LOG("coop decor: player discovery installed=%u radius=%.0f budget=%u",
                 static_cast<unsigned>(lodSelectInstalled), kDecorRadius, kDiscoveryLineLimit);
    SHVI_LOG("coop decor: geometry=%u mip=%u (use runner mip diagnostics if the mip hook is already taken)",
             lodSelectInstalled ? decorEcsCount : 0, originalDecorMipAdd ? decorSlotCount : 0);
}

