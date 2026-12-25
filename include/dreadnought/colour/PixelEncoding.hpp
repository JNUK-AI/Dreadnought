#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

/// @brief Colour spaces, legacy `sRGB` fallback, linear-light blending, and tile calibration.
namespace dreadnought::colour {

/// @brief Maximum fixed-point linear light value (`1.0`).
/// @satisfies REQ-DS-001-05
inline constexpr uint16_t kLinearChannelMax = 65535U;

/// @brief Packed `32`-bit pixel encoding supported by the colour pipeline.
/// @satisfies REQ-DS-001-05
enum class PixelEncodingKind : uint8_t {
    /// @brief Invalid or unsupported pixel format.
    Invalid = 0U,
    /// @brief Packed `8`-bit alpha, red, green, and blue channels.
    A8R8G8B8 = 1U,
    /// @brief Packed `2`-bit alpha and `10`-bit colour channels.
    A2R10G10B10 = 2U,
};

/// @brief Four-channel `16`-bit fixed-point linear-light pixel representation.
/// @satisfies REQ-DS-001-05
struct LinearRgba {
    /// @brief Linear red intensity in `[0, 65535]`.
    uint16_t r { 0U };
    /// @brief Linear green intensity in `[0, 65535]`.
    uint16_t g { 0U };
    /// @brief Linear blue intensity in `[0, 65535]`.
    uint16_t b { 0U };
    /// @brief Linear alpha coverage in `[0, 65535]`.
    uint16_t a { 0U };
};

/// @brief Divide a `32`-bit fixed-point product by `65535` with clamping.
/// @param product Non-negative product of two `16`-bit fixed-point channels.
/// @return Clamped `16`-bit quotient in `[0, 65535]`.
/// @satisfies REQ-DS-001-05
[[nodiscard]] constexpr uint16_t scaleLinear16(uint64_t product) noexcept
{
    const uint64_t rounded  = product + 0x8000ULL;
    const uint64_t quotient = (rounded + (rounded >> 16U)) >> 16U;
    if (quotient > static_cast<uint64_t>(kLinearChannelMax)) {
        return kLinearChannelMax;
    }
    return static_cast<uint16_t>(quotient);
}

/// @brief Convert one `16`-bit `sRGB` code value into linear light (`EOTF`).
/// @param code16 Input `sRGB` channel scaled to `[0, 65535]`.
/// @return Piecewise-linear `IEC 61966-2-1` linear intensity in `[0, 65535]`.
/// @satisfies REQ-DS-001-05
[[nodiscard]] constexpr uint16_t srgb16ToLinear16(uint16_t code16) noexcept
{
    static constexpr std::array<uint32_t, 17U> kEotfKnots { {
        0U,
        338U,
        940U,
        1923U,
        3334U,
        5216U,
        7603U,
        10531U,
        14028U,
        18122U,
        22840U,
        28207U,
        34245U,
        40976U,
        48422U,
        56603U,
        65535U,
    } };

    if (code16 >= kLinearChannelMax) {
        return kLinearChannelMax;
    }
    const uint32_t value = static_cast<uint32_t>(code16);
    const size_t index   = static_cast<size_t>(value >> 12U);
    const uint32_t frac  = value & 0x0FFFU;
    const uint32_t low   = kEotfKnots[index];
    const uint32_t high  = kEotfKnots[index + 1U];
    return static_cast<uint16_t>(low + (((high - low) * frac) >> 12U));
}

/// @brief Convert one `16`-bit linear-light intensity into `sRGB` (`OETF`).
/// @param linear16 Input linear intensity in `[0, 65535]`.
/// @return Piecewise-linear `IEC 61966-2-1` `sRGB` code value in `[0, 65535]`.
/// @satisfies REQ-DS-001-05
[[nodiscard]] constexpr uint16_t linear16ToSrgb16(uint16_t linear16) noexcept
{
    static constexpr std::array<uint32_t, 17U> kToeKnots { { 0U, 3255U, 5552U, 7237U, 8618U, 9809U, 10867U, 11827U,
        12710U, 13531U, 14300U, 15025U, 15713U, 16368U, 16995U, 17595U, 18173U } };
    static constexpr std::array<uint32_t, 17U> kMainKnots { { 0U, 18173U, 25465U, 30816U, 35199U, 38980U, 42341U,
        45389U, 48192U, 50797U, 53239U, 55542U, 57725U, 59805U, 61794U, 63701U, 65535U } };

    if (linear16 >= kLinearChannelMax) {
        return kLinearChannelMax;
    }
    const uint32_t value = static_cast<uint32_t>(linear16);
    if (value < 4096U) {
        const size_t index  = static_cast<size_t>(value >> 8U);
        const uint32_t frac = value & 0xFFU;
        const uint32_t low  = kToeKnots[index];
        const uint32_t high = kToeKnots[index + 1U];
        return static_cast<uint16_t>(low + (((high - low) * frac) >> 8U));
    }
    const size_t index  = static_cast<size_t>(value >> 12U);
    const uint32_t frac = value & 0x0FFFU;
    const uint32_t low  = kMainKnots[index];
    const uint32_t high = kMainKnots[index + 1U];
    return static_cast<uint16_t>(low + (((high - low) * frac) >> 12U));
}

/// @brief Decode one packed `32`-bit pixel into `16`-bit linear-light channels.
/// @param packedPixel Input `A8R8G8B8` or `A2R10G10B10` pixel word.
/// @param kind Encoding format describing channel bit positions.
/// @param outLinear Destination linear pixel populated on success.
/// @return True when `kind` identifies a supported pixel encoding.
/// @satisfies REQ-DS-001-05
[[nodiscard]] constexpr bool decodeToLinear(
    uint32_t packedPixel, PixelEncodingKind kind, LinearRgba& outLinear) noexcept
{
    if (kind == PixelEncodingKind::A8R8G8B8) {
        const uint32_t a8 = (packedPixel >> 24U) & 0xFFU;
        const uint32_t r8 = (packedPixel >> 16U) & 0xFFU;
        const uint32_t g8 = (packedPixel >> 8U) & 0xFFU;
        const uint32_t b8 = packedPixel & 0xFFU;
        outLinear.r       = srgb16ToLinear16(static_cast<uint16_t>(r8 * 257U));
        outLinear.g       = srgb16ToLinear16(static_cast<uint16_t>(g8 * 257U));
        outLinear.b       = srgb16ToLinear16(static_cast<uint16_t>(b8 * 257U));
        outLinear.a       = static_cast<uint16_t>(a8 * 257U);
        return true;
    } else if (kind == PixelEncodingKind::A2R10G10B10) {
        const uint32_t a2  = (packedPixel >> 30U) & 0x03U;
        const uint32_t r10 = (packedPixel >> 20U) & 0x03FFU;
        const uint32_t g10 = (packedPixel >> 10U) & 0x03FFU;
        const uint32_t b10 = packedPixel & 0x03FFU;
        outLinear.r        = srgb16ToLinear16(static_cast<uint16_t>((r10 << 6U) | (r10 >> 4U)));
        outLinear.g        = srgb16ToLinear16(static_cast<uint16_t>((g10 << 6U) | (g10 >> 4U)));
        outLinear.b        = srgb16ToLinear16(static_cast<uint16_t>((b10 << 6U) | (b10 >> 4U)));
        outLinear.a        = static_cast<uint16_t>(a2 * 21845U);
        return true;
    } else {
        outLinear = LinearRgba { };
        return false;
    }
}

/// @brief Encode one `16`-bit linear-light pixel into a packed `32`-bit word.
/// @param linear Input linear pixel with channels in `[0, 65535]`.
/// @param kind Target encoding format for packing.
/// @param outPacked Destination packed pixel word populated on success.
/// @return True when `kind` identifies a supported pixel encoding.
/// @satisfies REQ-DS-001-05
[[nodiscard]] constexpr bool encodeFromLinear(
    const LinearRgba& linear, PixelEncodingKind kind, uint32_t& outPacked) noexcept
{
    const uint32_t sr = static_cast<uint32_t>(linear16ToSrgb16(linear.r));
    const uint32_t sg = static_cast<uint32_t>(linear16ToSrgb16(linear.g));
    const uint32_t sb = static_cast<uint32_t>(linear16ToSrgb16(linear.b));
    const uint32_t sa = static_cast<uint32_t>(linear.a);
    if (kind == PixelEncodingKind::A8R8G8B8) {
        const uint32_t a8 = ((sa * 255U) + 32895U) >> 16U;
        const uint32_t r8 = ((sr * 255U) + 32895U) >> 16U;
        const uint32_t g8 = ((sg * 255U) + 32895U) >> 16U;
        const uint32_t b8 = ((sb * 255U) + 32895U) >> 16U;
        outPacked         = (a8 << 24U) | (r8 << 16U) | (g8 << 8U) | b8;
        return true;
    } else if (kind == PixelEncodingKind::A2R10G10B10) {
        const uint32_t a2  = ((sa * 3U) + 32767U) >> 16U;
        const uint32_t r10 = ((sr * 1023U) + 32800U) >> 16U;
        const uint32_t g10 = ((sg * 1023U) + 32800U) >> 16U;
        const uint32_t b10 = ((sb * 1023U) + 32800U) >> 16U;
        outPacked          = (a2 << 30U) | (r10 << 20U) | (g10 << 10U) | b10;
        return true;
    } else {
        outPacked = 0U;
        return false;
    }
}

/// @brief Blend source over destination in `16`-bit straight-alpha linear light.
/// @param src Foreground linear pixel.
/// @param dst Background linear pixel.
/// @return Composited linear pixel clamped to `[0, 65535]`.
/// @satisfies REQ-DS-001-05
[[nodiscard]] constexpr LinearRgba blendLinearOver(const LinearRgba& src, const LinearRgba& dst) noexcept
{
    const uint64_t sa    = static_cast<uint64_t>(src.a);
    const uint64_t invSa = static_cast<uint64_t>(kLinearChannelMax - src.a);
    LinearRgba result { };
    result.r = scaleLinear16((static_cast<uint64_t>(src.r) * sa) + (static_cast<uint64_t>(dst.r) * invSa));
    result.g = scaleLinear16((static_cast<uint64_t>(src.g) * sa) + (static_cast<uint64_t>(dst.g) * invSa));
    result.b = scaleLinear16((static_cast<uint64_t>(src.b) * sa) + (static_cast<uint64_t>(dst.b) * invSa));
    result.a = static_cast<uint16_t>(sa + static_cast<uint64_t>(scaleLinear16(static_cast<uint64_t>(dst.a) * invSa)));
    return result;
}

} // namespace dreadnought::colour
