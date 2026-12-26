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
    static constexpr std::array<uint32_t, 65U> kEotfKnots { { 0U, 79U, 159U, 240U, 338U, 456U, 595U, 756U, 940U, 1148U,
        1381U, 1639U, 1923U, 2234U, 2572U, 2939U, 3334U, 3759U, 4214U, 4699U, 5215U, 5763U, 6344U, 6957U, 7603U, 8283U,
        8997U, 9746U, 10530U, 11350U, 12206U, 13098U, 14027U, 14994U, 15998U, 17041U, 18122U, 19242U, 20401U, 21600U,
        22840U, 24119U, 25440U, 26802U, 28206U, 29651U, 31139U, 32670U, 34243U, 35860U, 37521U, 39226U, 40975U, 42768U,
        44607U, 46491U, 48420U, 50396U, 52417U, 54486U, 56601U, 58763U, 60972U, 63230U, 65535U } };

    if (code16 >= kLinearChannelMax) {
        return kLinearChannelMax;
    }
    const uint32_t value = static_cast<uint32_t>(code16);
    const size_t index   = static_cast<size_t>(value >> 10U);
    const uint32_t frac  = value & 0x03FFU;
    const uint32_t low   = kEotfKnots[index];
    const uint32_t high  = kEotfKnots[index + 1U];
    return static_cast<uint16_t>(low + (((high - low) * frac) >> 10U));
}

/// @brief Convert one `16`-bit linear-light intensity into `sRGB` (`OETF`).
/// @param linear16 Input linear intensity in `[0, 65535]`.
/// @return Piecewise-linear `IEC 61966-2-1` `sRGB` code value in `[0, 65535]`.
/// @satisfies REQ-DS-001-05
[[nodiscard]] constexpr uint16_t linear16ToSrgb16(uint16_t linear16) noexcept
{
    static constexpr std::array<uint32_t, 65U> kToeKnots { { 0U, 827U, 1654U, 2481U, 3255U, 3923U, 4518U, 5056U, 5552U,
        6012U, 6444U, 6851U, 7237U, 7605U, 7956U, 8294U, 8618U, 8930U, 9233U, 9525U, 9809U, 10084U, 10352U, 10613U,
        10867U, 11116U, 11358U, 11595U, 11827U, 12055U, 12277U, 12496U, 12710U, 12921U, 13128U, 13331U, 13531U, 13728U,
        13921U, 14112U, 14300U, 14485U, 14668U, 14848U, 15025U, 15201U, 15374U, 15544U, 15713U, 15880U, 16044U, 16207U,
        16368U, 16527U, 16685U, 16840U, 16995U, 17147U, 17298U, 17447U, 17595U, 17742U, 17887U, 18031U, 18173U } };
    static constexpr std::array<uint32_t, 65U> kMainKnots { { 0U, 8618U, 12710U, 15713U, 18173U, 20295U, 22181U, 23892U,
        25465U, 26927U, 28298U, 29590U, 30815U, 31983U, 33099U, 34169U, 35199U, 36191U, 37151U, 38079U, 38980U, 39854U,
        40705U, 41533U, 42341U, 43129U, 43899U, 44652U, 45388U, 46110U, 46817U, 47511U, 48192U, 48860U, 49517U, 50162U,
        50797U, 51422U, 52036U, 52642U, 53238U, 53826U, 54406U, 54977U, 55541U, 56098U, 56647U, 57189U, 57725U, 58254U,
        58777U, 59294U, 59805U, 60310U, 60810U, 61304U, 61793U, 62277U, 62757U, 63231U, 63701U, 64166U, 64626U, 65083U,
        65535U } };

    if (linear16 >= kLinearChannelMax) {
        return kLinearChannelMax;
    }
    const uint32_t value = static_cast<uint32_t>(linear16);
    if (value < 4096U) {
        const size_t index  = static_cast<size_t>(value >> 6U);
        const uint32_t frac = value & 0x3FU;
        const uint32_t low  = kToeKnots[index];
        const uint32_t high = kToeKnots[index + 1U];
        return static_cast<uint16_t>(low + (((high - low) * frac) >> 6U));
    }
    const size_t index  = static_cast<size_t>(value >> 10U);
    const uint32_t frac = value & 0x03FFU;
    const uint32_t low  = kMainKnots[index];
    const uint32_t high = kMainKnots[index + 1U];
    return static_cast<uint16_t>(low + (((high - low) * frac) >> 10U));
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
    const uint64_t da    = static_cast<uint64_t>(dst.a);
    const uint64_t invSa = static_cast<uint64_t>(kLinearChannelMax - src.a);
    LinearRgba result { };
    if (dst.a == kLinearChannelMax) {
        result.r = scaleLinear16((static_cast<uint64_t>(src.r) * sa) + (static_cast<uint64_t>(dst.r) * invSa));
        result.g = scaleLinear16((static_cast<uint64_t>(src.g) * sa) + (static_cast<uint64_t>(dst.g) * invSa));
        result.b = scaleLinear16((static_cast<uint64_t>(src.b) * sa) + (static_cast<uint64_t>(dst.b) * invSa));
        result.a = kLinearChannelMax;
        return result;
    }
    const uint64_t dstTerm  = static_cast<uint64_t>(scaleLinear16(da * invSa));
    const uint64_t alphaOut = sa + dstTerm;
    if (alphaOut == 0ULL) {
        return result;
    }
    const uint64_t halfA = alphaOut / 2ULL;
    const uint64_t rNum  = (static_cast<uint64_t>(src.r) * sa) + (static_cast<uint64_t>(dst.r) * dstTerm) + halfA;
    const uint64_t gNum  = (static_cast<uint64_t>(src.g) * sa) + (static_cast<uint64_t>(dst.g) * dstTerm) + halfA;
    const uint64_t bNum  = (static_cast<uint64_t>(src.b) * sa) + (static_cast<uint64_t>(dst.b) * dstTerm) + halfA;
    const uint64_t rOut  = rNum / alphaOut;
    const uint64_t gOut  = gNum / alphaOut;
    const uint64_t bOut  = bNum / alphaOut;
    const uint64_t maxC  = static_cast<uint64_t>(kLinearChannelMax);
    result.r             = static_cast<uint16_t>((rOut > maxC) ? maxC : rOut);
    result.g             = static_cast<uint16_t>((gOut > maxC) ? maxC : gOut);
    result.b             = static_cast<uint16_t>((bOut > maxC) ? maxC : bOut);
    result.a             = static_cast<uint16_t>((alphaOut > maxC) ? maxC : alphaOut);
    return result;
}

} // namespace dreadnought::colour
