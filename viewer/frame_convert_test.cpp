// Checks the second view's pixel conversion.
#include <cstdint>
#include <cstdio>

#include "frame_convert.h"

// Release builds drop assert(): this check stays.
#define CHECK(x) do { if (!(x)) { std::printf("failed: %s (line %d)\n", #x, __LINE__); return 1; } } while (0)

int main() {
    using namespace twinport_view;
    std::uint8_t out[8]{};

    const std::uint8_t rgba[8]{10, 20, 30, 40, 50, 60, 70, 80};
    CHECK(to_bgra(kR8G8B8A8Unorm, rgba, out, 2));
    CHECK(out[0] == 30 && out[1] == 20 && out[2] == 10 && out[3] == 255);
    CHECK(out[4] == 70 && out[5] == 60 && out[6] == 50);

    // R = 1023, G = 512, B = 0, A = 3.
    const std::uint32_t packed = 1023u | (512u << 10) | (0u << 20) | (3u << 30);
    std::uint8_t ten[4];
    std::memcpy(ten, &packed, 4);
    CHECK(to_bgra(kR10G10B10A2Unorm, ten, out, 1));
    CHECK(out[0] == 0 && out[1] == 128 && out[2] == 255);

    // Half floats: 1.0 (0x3C00), 0.5 (0x3800), 2.0 (0x4000, clamped), -1.0 (0xBC00).
    const std::uint16_t half[4]{0x3800, 0x3C00, 0x4000, 0xBC00};
    CHECK(to_bgra(kR16G16B16A16Float, reinterpret_cast<const std::uint8_t*>(half), out, 1));
    CHECK(out[2] == 128 && out[1] == 255 && out[0] == 255);
    CHECK(half_to_float(0xBC00) == -1.0f);

    CHECK(!to_bgra(2, rgba, out, 1));
    std::puts("frame_convert: ok");
    return 0;
}
