#pragma once

#include "dreadnought/transport/SubRegionArena.hpp"

#include <cstddef>
#include <cstdint>
#include <span>

/// @brief Split-process window manager authority, layout, workspaces, placement, and `SSD` chrome.
namespace dreadnought::wm {

/// @brief Interactive control region inside server-side window decorations.
/// @satisfies REQ-DS-007-04
enum class SsdButtonKind : uint8_t {
    /// @brief Coordinates lie outside titlebar controls.
    None = 0U,
    /// @brief Close button terminating or requesting surface closure.
    Close = 1U,
    /// @brief Maximise toggle button.
    Maximise = 2U,
    /// @brief Minimise button.
    Minimise = 3U,
    /// @brief Titlebar drag bar moving or retiling the window.
    TitleDrag = 4U,
};

/// @brief Pixel geometry and colour palette defining uniform `SSD` chrome.
/// @satisfies REQ-DS-007-04
struct SsdChromeMetrics {
    /// @brief Titlebar height in pixels.
    uint32_t titleHeightPx { 28U };
    /// @brief Outer border thickness in pixels.
    uint32_t borderWidthPx { 2U };
    /// @brief Square side length of each titlebar button in pixels.
    uint32_t buttonSizePx { 20U };
    /// @brief Active focused titlebar `A8R8G8B8` fill colour.
    uint32_t activeTitleColour { 0xFF1E3A5FU };
    /// @brief Unfocused titlebar `A8R8G8B8` fill colour.
    uint32_t inactiveTitleColour { 0xFF334155U };
    /// @brief Outer border `A8R8G8B8` colour.
    uint32_t borderColour { 0xFF38BDF8U };
    /// @brief Close button `A8R8G8B8` accent colour.
    uint32_t closeColour { 0xFFEF4444U };
};

/// @brief Target pixel slice receiving rendered `SSD` chrome independently of client buffers.
/// @satisfies REQ-DS-007-04
struct SsdDecorationTarget {
    /// @brief Width of the decoration slice in pixels.
    uint32_t widthPx { 0U };
    /// @brief Height of the decoration slice in pixels.
    uint32_t heightPx { 0U };
    /// @brief True when the decorated window holds active focus.
    bool focused { false };
    /// @brief Arena slice descriptor reserving storage inside shared memory.
    transport::ArenaSlice slice { };
    /// @brief Mutable pixel buffer backed by `slice`.
    std::span<uint32_t> pixels { };
};

/// @brief Server-side decoration renderer staying responsive when clients freeze.
/// @satisfies REQ-DS-007-04
class SsdRenderer final {
public:
    /// @brief Reserve one aligned `SSD` titlebar slice inside `arena`.
    /// @param arena Shared sub-region arena backing decoration chrome.
    /// @param widthPx Non-zero titlebar width in pixels.
    /// @param metrics Chrome dimensions describing titlebar height.
    /// @param outSlice Destination allocated arena slice descriptor.
    /// @return True when byte size computation and arena allocation succeed.
    [[nodiscard]] static constexpr bool allocateChromeSlice(transport::SubRegionArena& arena, uint32_t widthPx,
        const SsdChromeMetrics& metrics, transport::ArenaSlice& outSlice) noexcept
    {
        if ((widthPx == 0U) || (metrics.titleHeightPx == 0U)) {
            outSlice = transport::ArenaSlice { };
            return false;
        }
        const uint64_t bytes = static_cast<uint64_t>(widthPx) * static_cast<uint64_t>(metrics.titleHeightPx) * 4ULL;
        if (bytes > static_cast<uint64_t>(transport::kMaxSharedRegionBytes)) {
            outSlice = transport::ArenaSlice { };
            return false;
        }
        return arena.allocateSlice(static_cast<uint32_t>(bytes), outSlice);
    }

    /// @brief Render titlebar fill, borders, and controls directly into `target`.
    /// @param target Decoration slice descriptor and pixel backing span.
    /// @param metrics Chrome sizing and palette metrics.
    /// @return True when decoration pixels rendered cleanly without client calls.
    [[nodiscard]] constexpr bool renderDecorationSlice(
        SsdDecorationTarget& target, const SsdChromeMetrics& metrics) noexcept
    {
        if ((!target.slice.active) || (target.widthPx == 0U) || (target.heightPx == 0U)) {
            return false;
        }
        const uint64_t neededPixels = static_cast<uint64_t>(target.widthPx) * static_cast<uint64_t>(target.heightPx);
        const uint64_t neededBytes  = neededPixels * 4ULL;
        const uint64_t sliceEnd
            = static_cast<uint64_t>(target.slice.byteOffset) + static_cast<uint64_t>(target.slice.byteLength);
        if ((static_cast<uint64_t>(target.pixels.size()) < neededPixels)
            || (static_cast<uint64_t>(target.slice.byteLength) < neededBytes)
            || (sliceEnd > static_cast<uint64_t>(transport::kMaxSharedRegionBytes))) {
            return false;
        }
        const uint32_t fillColour = target.focused ? metrics.activeTitleColour : metrics.inactiveTitleColour;
        drawChromeRows(target, metrics, fillColour);
        ++m_renderedSlices;
        return true;
    }

    /// @brief Classify a local pointer coordinate against titlebar buttons and drag bar.
    /// @param localX Horizontal pixel coordinate relative to the chrome slice.
    /// @param localY Vertical pixel coordinate relative to the chrome slice.
    /// @param widthPx Total titlebar width in pixels.
    /// @param metrics Chrome sizing metrics defining control bounds.
    /// @return Hit-tested `SsdButtonKind` action identifier.
    [[nodiscard]] static constexpr SsdButtonKind hitTestChrome(
        uint32_t localX, uint32_t localY, uint32_t widthPx, const SsdChromeMetrics& metrics) noexcept
    {
        if ((localX >= widthPx) || (localY >= metrics.titleHeightPx)) {
            return SsdButtonKind::None;
        }
        const uint64_t btn64 = static_cast<uint64_t>(metrics.buttonSizePx);
        const uint64_t w64   = static_cast<uint64_t>(widthPx);
        const uint64_t x64   = static_cast<uint64_t>(localX);
        if ((btn64 > 0ULL) && (w64 >= (btn64 * 3ULL))) {
            if (x64 >= (w64 - btn64)) {
                return SsdButtonKind::Close;
            } else if (x64 >= (w64 - (btn64 * 2ULL))) {
                return SsdButtonKind::Maximise;
            } else if (x64 >= (w64 - (btn64 * 3ULL))) {
                return SsdButtonKind::Minimise;
            } else {
                return SsdButtonKind::TitleDrag;
            }
        } else if ((btn64 > 0ULL) && (w64 >= btn64) && (x64 >= (w64 - btn64))) {
            return SsdButtonKind::Close;
        } else {
            return SsdButtonKind::TitleDrag;
        }
    }

    /// @brief Return cumulative count of rendered `SSD` chrome slices.
    /// @return Total completed decoration renders.
    [[nodiscard]] constexpr uint64_t renderedSlices() const noexcept
    {
        return m_renderedSlices;
    }

private:
    /// @brief Fill border, titlebar background, and distinct control button pixels.
    /// @param target Decoration target holding dimensions and pixel span.
    /// @param metrics Chrome sizing and colours.
    /// @param fillColour Active or inactive titlebar fill colour.
    static constexpr void drawChromeRows(
        SsdDecorationTarget& target, const SsdChromeMetrics& metrics, uint32_t fillColour) noexcept
    {
        const uint64_t border64 = static_cast<uint64_t>(metrics.borderWidthPx);
        const uint64_t height64 = static_cast<uint64_t>(target.heightPx);
        const uint64_t width64  = static_cast<uint64_t>(target.widthPx);
        for (uint32_t y = 0U; y < target.heightPx; ++y) {
            const uint64_t y64   = static_cast<uint64_t>(y);
            const bool isBorderY = (y64 < border64) || ((y64 + border64) >= height64);
            const size_t rowOff  = static_cast<size_t>(y) * static_cast<size_t>(target.widthPx);
            for (uint32_t x = 0U; x < target.widthPx; ++x) {
                const uint64_t x64        = static_cast<uint64_t>(x);
                const bool isBorderX      = (x64 < border64) || ((x64 + border64) >= width64);
                target.pixels[rowOff + x] = (isBorderY || isBorderX)
                    ? metrics.borderColour
                    : chooseInteriorColour(x, target.widthPx, metrics, fillColour);
            }
        }
    }

    /// @brief Select interior pixel colour for drag bar or right-aligned buttons.
    /// @param x Horizontal pixel coordinate inside the titlebar.
    /// @param widthPx Total titlebar width in pixels.
    /// @param metrics Chrome sizing and colour metrics.
    /// @param fillColour Active or inactive titlebar fill colour.
    /// @return Packed `A8R8G8B8` pixel colour.
    [[nodiscard]] static constexpr uint32_t chooseInteriorColour(
        uint32_t x, uint32_t widthPx, const SsdChromeMetrics& metrics, uint32_t fillColour) noexcept
    {
        const uint64_t btn64 = static_cast<uint64_t>(metrics.buttonSizePx);
        const uint64_t w64   = static_cast<uint64_t>(widthPx);
        const uint64_t x64   = static_cast<uint64_t>(x);
        if ((btn64 > 0ULL) && (w64 >= (btn64 * 3ULL))) {
            if (x64 >= (w64 - btn64)) {
                return metrics.closeColour;
            }
            if (x64 >= (w64 - (btn64 * 2ULL))) {
                return metrics.borderColour;
            }
            if (x64 >= (w64 - (btn64 * 3ULL))) {
                return (metrics.inactiveTitleColour ^ 0x00181818U) | 0xFF000000U;
            }
        } else if ((btn64 > 0ULL) && (w64 >= btn64) && (x64 >= (w64 - btn64))) {
            return metrics.closeColour;
        } else {
            return fillColour;
        }
        return fillColour;
    }

    /// @brief Cumulative count of rendered `SSD` chrome slices.
    uint64_t m_renderedSlices { 0ULL };
};

/// @brief Delegate one `SSD` chrome render call to `renderer`.
/// @param renderer Active server-side decoration renderer.
/// @param target Decoration target slice descriptor and pixel buffer.
/// @param metrics Chrome sizing and colour metrics.
/// @return True when rendered cleanly without client round trips.
/// @satisfies REQ-DS-007-04
[[nodiscard]] constexpr bool renderDecorationSlice(
    SsdRenderer& renderer, SsdDecorationTarget& target, const SsdChromeMetrics& metrics) noexcept
{
    return renderer.renderDecorationSlice(target, metrics);
}

} // namespace dreadnought::wm
