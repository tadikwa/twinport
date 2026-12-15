#pragma once
// TwinPort second view: one row of the runner's picture to 32-bit BGRA for GDI.
#include <cstdint>
#include <cstring>

namespace twinport_view {

// DXGI formats the scene plane is seen in.
enum : std::uint32_t {
    kR16G16B16A16Float = 10,
    kR10G10B10A2Unorm = 24,
    kR8G8B8A8Unorm = 28,
    kR8G8B8A8UnormSrgb = 29,
    kB8G8R8A8Unorm = 87,
    kB8G8R8A8UnormSrgb = 91,
};

inline float half_to_float(std::uint16_t h) {
    const std::uint32_t sign = (h & 0x8000u) << 16;
    const std::uint32_t exponent = (h >> 10) & 0x1Fu;
    const std::uint32_t mantissa = h & 0x3FFu;
    std::uint32_t bits;
    if (exponent == 0) {
        if (mantissa == 0) return sign ? -0.0f : 0.0f;
        return (sign ? -1.0f : 1.0f) * static_cast<float>(mantissa) / 16777216.0f;  // 2^-24
    }
    bits = exponent == 31 ? sign | 0x7F800000u | (mantissa << 13)
                          : sign | ((exponent + 112u) << 23) | (mantissa << 13);
    float value;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

inline std::uint8_t unit_to_byte(float v) {
    if (!(v > 0.0f)) return 0;
    if (v >= 1.0f) return 255;
    return static_cast<std::uint8_t>(v * 255.0f + 0.5f);
}

// False for a format it does not know.
inline bool to_bgra(std::uint32_t format, const std::uint8_t* src, std::uint8_t* dst, std::uint32_t width) {
    switch (format) {
    case kB8G8R8A8Unorm:
    case kB8G8R8A8UnormSrgb:
        std::memcpy(dst, src, std::size_t{width} * 4);
        return true;
    case kR8G8B8A8Unorm:
    case kR8G8B8A8UnormSrgb:
        for (std::uint32_t x = 0; x < width; ++x) {
            dst[4 * x + 0] = src[4 * x + 2];
            dst[4 * x + 1] = src[4 * x + 1];
            dst[4 * x + 2] = src[4 * x + 0];
            dst[4 * x + 3] = 255;
        }
        return true;
    case kR10G10B10A2Unorm:
        for (std::uint32_t x = 0; x < width; ++x) {
            std::uint32_t p;
            std::memcpy(&p, src + 4 * x, 4);
            dst[4 * x + 0] = static_cast<std::uint8_t>(((p >> 20) & 0x3FFu) >> 2);
            dst[4 * x + 1] = static_cast<std::uint8_t>(((p >> 10) & 0x3FFu) >> 2);
            dst[4 * x + 2] = static_cast<std::uint8_t>((p & 0x3FFu) >> 2);
            dst[4 * x + 3] = 255;
        }
        return true;
    case kR16G16B16A16Float:
        // shortcut: linear values clamped to 0..1, no tone map or sRGB curve; fine to see the view.
        for (std::uint32_t x = 0; x < width; ++x) {
            std::uint16_t h[4];
            std::memcpy(h, src + 8 * x, 8);
            dst[4 * x + 0] = unit_to_byte(half_to_float(h[2]));
            dst[4 * x + 1] = unit_to_byte(half_to_float(h[1]));
            dst[4 * x + 2] = unit_to_byte(half_to_float(h[0]));
            dst[4 * x + 3] = 255;
        }
        return true;
    default:
        return false;
    }
}

}  // namespace twinport_view
