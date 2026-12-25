#pragma once

#include "dreadnought/proto/OutputGeometryWire.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

/// @brief Bounded IPC framing, shared-memory transport, arenas, quotas, and tile damage.
namespace dreadnought::transport {

/// @brief Side length in pixels of one square damage alignment tile.
/// @satisfies REQ-DS-003-07
inline constexpr uint32_t kDamageTilePx = 64U;

/// @brief Maximum coalesced tile-aligned damage rectangles per frame submission.
/// @satisfies REQ-DS-003-07
inline constexpr size_t kMaxDamageRects = 32U;

/// @brief Axis-aligned damage rectangle in surface pixel coordinates.
/// @satisfies REQ-DS-003-07
struct DamageRect {
    /// @brief Left origin in pixels.
    uint32_t x { 0U };
    /// @brief Top origin in pixels.
    uint32_t y { 0U };
    /// @brief Width in pixels.
    uint32_t width { 0U };
    /// @brief Height in pixels.
    uint32_t height { 0U };
};

/// @brief Validate bounds and snap one rectangle outward to `64x64` pixel tile boundaries.
/// @param x Left pixel coordinate.
/// @param y Top pixel coordinate.
/// @param width Non-zero width in pixels.
/// @param height Non-zero height in pixels.
/// @param outSnapped Destination tile-aligned rectangle written on success.
/// @return True when coordinates stay within `proto::kMaxDimensionPx` without overflow.
/// @satisfies REQ-DS-003-07
[[nodiscard]] constexpr bool snapRectToTileGrid(
    uint32_t x, uint32_t y, uint32_t width, uint32_t height, DamageRect& outSnapped) noexcept
{
    if ((width == 0U) || (height == 0U)) {
        return false;
    }
    const uint64_t right  = static_cast<uint64_t>(x) + static_cast<uint64_t>(width);
    const uint64_t bottom = static_cast<uint64_t>(y) + static_cast<uint64_t>(height);
    const uint64_t maxDim = static_cast<uint64_t>(proto::kMaxDimensionPx);
    if ((right > maxDim) || (bottom > maxDim)) {
        return false;
    }
    const uint64_t tile     = static_cast<uint64_t>(kDamageTilePx);
    const uint64_t snapX    = (static_cast<uint64_t>(x) / tile) * tile;
    const uint64_t snapY    = (static_cast<uint64_t>(y) / tile) * tile;
    const uint64_t snapEndX = ((right + tile - 1ULL) / tile) * tile;
    const uint64_t snapEndY = ((bottom + tile - 1ULL) / tile) * tile;
    outSnapped.x            = static_cast<uint32_t>(snapX);
    outSnapped.y            = static_cast<uint32_t>(snapY);
    outSnapped.width        = static_cast<uint32_t>(snapEndX - snapX);
    outSnapped.height       = static_cast<uint32_t>(snapEndY - snapY);
    return true;
}

/// @brief Bounded accumulator coalescing surface updates into at most `32` tile-aligned rectangles.
/// @satisfies REQ-DS-003-07
class DamageAccumulator final {
public:
    /// @brief Construct an empty damage accumulator.
    constexpr DamageAccumulator() noexcept = default;

    /// @brief Snap one update rectangle to the tile grid and merge it into the active set.
    /// @param x Left pixel coordinate.
    /// @param y Top pixel coordinate.
    /// @param width Non-zero width in pixels.
    /// @param height Non-zero height in pixels.
    /// @return True when the rectangle passed validation and entered the active set.
    [[nodiscard]] constexpr bool recordRect(uint32_t x, uint32_t y, uint32_t width, uint32_t height) noexcept
    {
        DamageRect snapped { };
        if (!snapRectToTileGrid(x, y, width, height, snapped)) {
            return false;
        }
        for (size_t i = 0U; i < m_count; ++i) {
            if (rectsOverlapOrTouch(m_rects[i], snapped)) {
                m_rects[i] = boundingUnion(m_rects[i], snapped);
                return true;
            }
        }
        if (m_count < kMaxDamageRects) {
            m_rects[m_count] = snapped;
            ++m_count;
            return true;
        }
        const size_t bestIdx = findMinGrowthIndex(snapped);
        m_rects[bestIdx]     = boundingUnion(m_rects[bestIdx], snapped);
        return true;
    }

    /// @brief Remove all accumulated damage rectangles.
    constexpr void clear() noexcept
    {
        m_count = 0U;
    }

    /// @brief Return count of coalesced damage rectangles.
    /// @return Active rectangle count bounded by `kMaxDamageRects`.
    [[nodiscard]] constexpr size_t rectCount() const noexcept
    {
        return m_count;
    }

    /// @brief Read one coalesced rectangle by compact index.
    /// @param index Zero-based rectangle index below `rectCount()`.
    /// @param outRect Destination rectangle written on success.
    /// @return True when `index` refers to an active entry.
    [[nodiscard]] constexpr bool rectAt(size_t index, DamageRect& outRect) const noexcept
    {
        if (index >= m_count) {
            return false;
        }
        outRect = m_rects[index];
        return true;
    }

private:
    /// @brief Test if two rectangles overlap or share an edge.
    /// @param first First rectangle.
    /// @param second Second rectangle.
    /// @return True when the two bounding boxes intersect or touch.
    [[nodiscard]] static constexpr bool rectsOverlapOrTouch(const DamageRect& first, const DamageRect& second) noexcept
    {
        const uint64_t aRight  = static_cast<uint64_t>(first.x) + first.width;
        const uint64_t aBottom = static_cast<uint64_t>(first.y) + first.height;
        const uint64_t bRight  = static_cast<uint64_t>(second.x) + second.width;
        const uint64_t bBottom = static_cast<uint64_t>(second.y) + second.height;

        const bool xOverlap = (static_cast<uint64_t>(first.x) <= bRight) && (static_cast<uint64_t>(second.x) <= aRight);
        const bool yOverlap
            = (static_cast<uint64_t>(first.y) <= bBottom) && (static_cast<uint64_t>(second.y) <= aBottom);
        return xOverlap && yOverlap;
    }

    /// @brief Compute the axis-aligned bounding union of two rectangles.
    /// @param first First rectangle.
    /// @param second Second rectangle.
    /// @return Smallest rectangle containing both inputs.
    [[nodiscard]] static constexpr DamageRect boundingUnion(const DamageRect& first, const DamageRect& second) noexcept
    {
        const uint32_t minX   = (first.x < second.x) ? first.x : second.x;
        const uint32_t minY   = (first.y < second.y) ? first.y : second.y;
        const uint64_t aRight = static_cast<uint64_t>(first.x) + first.width;
        const uint64_t bRight = static_cast<uint64_t>(second.x) + second.width;
        const uint64_t aBot   = static_cast<uint64_t>(first.y) + first.height;
        const uint64_t bBot   = static_cast<uint64_t>(second.y) + second.height;
        const uint64_t maxX   = (aRight > bRight) ? aRight : bRight;
        const uint64_t maxY   = (aBot > bBot) ? aBot : bBot;
        return DamageRect {
            minX,
            minY,
            static_cast<uint32_t>(maxX - minX),
            static_cast<uint32_t>(maxY - minY),
        };
    }

    /// @brief Compute rectangle area using 64-bit unsigned arithmetic.
    /// @param rect Rectangle to measure.
    /// @return Area in square pixels.
    [[nodiscard]] static constexpr uint64_t rectArea(const DamageRect& rect) noexcept
    {
        return static_cast<uint64_t>(rect.width) * static_cast<uint64_t>(rect.height);
    }

    /// @brief Select the active slot with minimum bounding-union area growth.
    /// @param incoming Tile-aligned rectangle requiring insertion.
    /// @return Slot index below `kMaxDamageRects` (lowest index on tie).
    [[nodiscard]] constexpr size_t findMinGrowthIndex(const DamageRect& incoming) const noexcept
    {
        size_t bestIdx     = 0U;
        uint64_t bestDelta = rectArea(boundingUnion(m_rects[0], incoming)) - rectArea(m_rects[0]);
        for (size_t i = 1U; i < m_count; ++i) {
            const uint64_t delta = rectArea(boundingUnion(m_rects[i], incoming)) - rectArea(m_rects[i]);
            if (delta < bestDelta) {
                bestDelta = delta;
                bestIdx   = i;
            }
        }
        return bestIdx;
    }

    /// @brief Compact array storing active tile-aligned damage rectangles.
    std::array<DamageRect, kMaxDamageRects> m_rects { };
    /// @brief Active entry count inside `m_rects`.
    size_t m_count { 0U };
};

} // namespace dreadnought::transport
