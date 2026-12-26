#pragma once

#include <cstddef>
#include <cstdint>

/// @brief Protocol schema anchors and generated wire bindings.
namespace dreadnought::proto {

/// @brief Minimum supported output width or height in pixels.
inline constexpr uint32_t kMinDimensionPx = 64U;

/// @brief Maximum supported output width or height in pixels.
inline constexpr uint32_t kMaxDimensionPx = 16384U;

/// @brief Minimum supported output refresh rate in hertz.
inline constexpr uint32_t kMinRefreshHz = 24U;

/// @brief Maximum supported output refresh rate in hertz.
inline constexpr uint32_t kMaxRefreshHz = 480U;

/// @brief Minimum supported milli-scale `HiDPI` density factor (`1.0x`).
inline constexpr uint32_t kMinScaleMilli = 1000U;

/// @brief Maximum supported milli-scale `HiDPI` density factor (`4.0x`).
inline constexpr uint32_t kMaxScaleMilli = 4000U;

/// @brief Fixed wire byte size of `OutputModeWire`.
inline constexpr size_t kOutputModeWireBytes = 24U;

/// @brief Bytes per pixel for supported `32`-bit scanout modes.
inline constexpr uint64_t kBytesPerPixel32 = 4ULL;

/// @brief Upper bound on single-output framebuffer byte size (`1073741824 B`).
inline constexpr uint64_t kMaxOutputFrameBytes = 1073741824ULL;

/// @brief Wire rectangle using `32`-bit signed origin and unsigned extents.
/// @satisfies REQ-DS-004-05
struct PixelRect32 {
    /// @brief Left coordinate in logical or physical desktop pixels.
    int32_t x { 0 };
    /// @brief Top coordinate in logical or physical desktop pixels.
    int32_t y { 0 };
    /// @brief Rectangle width in pixels.
    uint32_t width { 0U };
    /// @brief Rectangle height in pixels.
    uint32_t height { 0U };
};

/// @brief Fixed-size wire descriptor for one connected display output mode.
/// @satisfies REQ-DS-004-05
struct OutputModeWire {
    /// @brief Stable non-zero identifier for the display output.
    uint32_t outputId { 0U };
    /// @brief Active horizontal resolution in pixels.
    uint32_t widthPx { 0U };
    /// @brief Active vertical resolution in pixels.
    uint32_t heightPx { 0U };
    /// @brief Scanline byte stride (aligned to `4 B` pixels).
    uint32_t strideBytes { 0U };
    /// @brief Vertical refresh rate in hertz.
    uint32_t refreshHz { 0U };
    /// @brief Density scale factor in milli-units (`1000` equals `1.0x`).
    uint32_t scaleMilli { kMinScaleMilli };
};

static_assert(sizeof(OutputModeWire) == 24U, "OutputModeWire must be 24 B");

/// @brief Return true when scaleMilli falls within the supported milli-scale range.
/// @satisfies REQ-DS-004-05
/// @param scaleMilli Candidate milli-scale density factor.
/// @return True when scaleMilli lies in `[kMinScaleMilli, kMaxScaleMilli]`.
[[nodiscard]] constexpr bool isValidScaleMilli(uint32_t scaleMilli) noexcept
{
    return (scaleMilli >= kMinScaleMilli) && (scaleMilli <= kMaxScaleMilli);
}

/// @brief Validate dimensions, alignment, stride, refresh rate, and scale factor.
/// @satisfies REQ-DS-004-05
/// @param mode Output mode wire descriptor to check.
/// @return True when all fields remain valid and frame byte maths stays overflow-free.
[[nodiscard]] constexpr bool validateOutputMode(const OutputModeWire& mode) noexcept
{
    if (mode.outputId == 0U) {
        return false;
    }
    const bool widthOk  = (mode.widthPx >= kMinDimensionPx) && (mode.widthPx <= kMaxDimensionPx);
    const bool heightOk = (mode.heightPx >= kMinDimensionPx) && (mode.heightPx <= kMaxDimensionPx);
    if ((!widthOk) || (!heightOk)) {
        return false;
    }
    const uint64_t minStride  = static_cast<uint64_t>(mode.widthPx) * kBytesPerPixel32;
    const bool strideAligned  = (mode.strideBytes % 4U) == 0U;
    const uint64_t frameBytes = static_cast<uint64_t>(mode.strideBytes) * static_cast<uint64_t>(mode.heightPx);
    if ((!strideAligned) || (static_cast<uint64_t>(mode.strideBytes) < minStride)
        || (frameBytes > kMaxOutputFrameBytes)) {
        return false;
    }
    const bool refreshOk = (mode.refreshHz >= kMinRefreshHz) && (mode.refreshHz <= kMaxRefreshHz);
    return refreshOk && isValidScaleMilli(mode.scaleMilli);
}

} // namespace dreadnought::proto
