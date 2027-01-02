#pragma once

#include "dreadnought/proto/OutputGeometryWire.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

/// @brief Split-process window manager authority, layout, workspaces, placement, and `SSD` chrome.
namespace dreadnought::wm {

/// @brief Maximum tiled surfaces laid out inside one workspace tree.
/// @satisfies REQ-DS-007-01
inline constexpr size_t kMaxTiledSurfaces = 64U;

/// @brief Maximum floating surfaces tracked inside the ordered floating layer.
/// @satisfies REQ-DS-007-01
inline constexpr size_t kMaxFloatingSurfaces = 32U;

/// @brief Minimum pixel width or height enforced on each tiled leaf split.
/// @satisfies REQ-DS-007-01
inline constexpr uint32_t kMinTileExtentPx = 32U;

/// @brief Partition orientation applied when splitting remaining workspace area.
/// @satisfies REQ-DS-007-01
enum class SplitAxis : uint8_t {
    /// @brief Divide remaining area into left and right columns.
    Vertical = 0U,
    /// @brief Divide remaining area into top and bottom rows.
    Horizontal = 1U,
};

/// @brief Deterministic tiled leaf entry and computed output rectangle.
/// @satisfies REQ-DS-007-01
struct TileNode {
    /// @brief Non-zero tiled surface identifier.
    uint32_t surfaceId { 0U };
    /// @brief Split orientation used when carving this tile from remaining space.
    SplitAxis axis { SplitAxis::Vertical };
    /// @brief Split ratio in milli-units (`100..900`).
    uint32_t ratioMilli { 500U };
    /// @brief Computed logical bounds inside the workspace area.
    proto::PixelRect32 bounds { };
    /// @brief True when this slot contains an active tiled surface.
    bool active { false };
};

/// @brief Ordered floating window entry layered independently of tiled splits.
/// @satisfies REQ-DS-007-01
struct FloatingEntry {
    /// @brief Non-zero floating surface identifier.
    uint32_t surfaceId { 0U };
    /// @brief Logical bounds owned by this floating surface.
    proto::PixelRect32 bounds { };
    /// @brief Monotonic stacking order (`higher` draws on top).
    uint32_t zOrder { 0U };
    /// @brief True when this slot holds an active floating surface.
    bool active { false };
};

/// @brief Z-ordered floating window layer independent of deterministic tiling splits.
/// @satisfies REQ-DS-007-01
class FloatingLayer final {
public:
    /// @brief Insert or update one floating window entry at the top of the z-order.
    /// @param surfaceId Non-zero target surface identifier.
    /// @param bounds Non-empty logical bounds of the floating window.
    /// @return True when stored within `kMaxFloatingSurfaces`.
    [[nodiscard]] constexpr bool insertFloating(uint32_t surfaceId, const proto::PixelRect32& bounds) noexcept
    {
        if ((surfaceId == 0U) || (bounds.width == 0U) || (bounds.height == 0U)) {
            return false;
        }
        for (size_t i = 0U; i < m_count; ++i) {
            if (m_entries[i].surfaceId == surfaceId) {
                m_entries[i].bounds = bounds;
                return raiseToFront(surfaceId);
            }
        }
        if (m_count >= kMaxFloatingSurfaces) {
            return false;
        }
        ++m_nextZOrder;
        m_entries[m_count] = FloatingEntry { surfaceId, bounds, m_nextZOrder, true };
        ++m_count;
        return true;
    }

    /// @brief Promote one existing floating window to the front of the z-order stack.
    /// @param surfaceId Non-zero floating surface identifier.
    /// @return True when found and promoted to highest z-order.
    [[nodiscard]] constexpr bool raiseToFront(uint32_t surfaceId) noexcept
    {
        size_t found = kMaxFloatingSurfaces;
        for (size_t i = 0U; i < m_count; ++i) {
            if (m_entries[i].surfaceId == surfaceId) {
                found = i;
                break;
            }
        }
        if (found == kMaxFloatingSurfaces) {
            return false;
        }
        const FloatingEntry target = m_entries[found];
        for (size_t i = found; (i + 1U) < m_count; ++i) {
            m_entries[i] = m_entries[i + 1U];
        }
        ++m_nextZOrder;
        m_entries[m_count - 1U]        = target;
        m_entries[m_count - 1U].zOrder = m_nextZOrder;
        return true;
    }

    /// @brief Remove one floating window while preserving relative stacking order.
    /// @param surfaceId Non-zero floating surface identifier.
    /// @return True when found and removed.
    [[nodiscard]] constexpr bool removeFloating(uint32_t surfaceId) noexcept
    {
        size_t found = kMaxFloatingSurfaces;
        for (size_t i = 0U; i < m_count; ++i) {
            if (m_entries[i].surfaceId == surfaceId) {
                found = i;
                break;
            }
        }
        if (found == kMaxFloatingSurfaces) {
            return false;
        }
        for (size_t i = found; (i + 1U) < m_count; ++i) {
            m_entries[i] = m_entries[i + 1U];
        }
        --m_count;
        m_entries[m_count] = FloatingEntry { };
        return true;
    }

    /// @brief Return count of active floating surfaces.
    /// @return Active floating surface count bounded by `kMaxFloatingSurfaces`.
    [[nodiscard]] constexpr size_t count() const noexcept
    {
        return m_count;
    }

    /// @brief Read one floating entry ordered from bottom (`0`) to top (`count() - 1`).
    /// @param index Zero-based stacking index below `count()`.
    /// @param outEntry Destination record written on success.
    /// @return True when `index` refers to an active entry.
    [[nodiscard]] constexpr bool entryAt(size_t index, FloatingEntry& outEntry) const noexcept
    {
        if (index >= m_count) {
            outEntry = FloatingEntry { };
            return false;
        }
        outEntry = m_entries[index];
        return true;
    }

private:
    /// @brief Ordered array of floating surfaces from back to front.
    std::array<FloatingEntry, kMaxFloatingSurfaces> m_entries { };
    /// @brief Active floating entry count inside `m_entries`.
    size_t m_count { 0U };
    /// @brief Monotonic z-order generator incremented on insert or raise.
    uint32_t m_nextZOrder { 0U };
};

/// @brief Iterative binary-split tiling tree paired with an ordered floating layer.
/// @satisfies REQ-DS-007-01
class HybridWorkspaceTree final {
public:
    /// @brief Append one tiled surface with deterministic split orientation and ratio.
    /// @param surfaceId Non-zero unique tiled surface identifier.
    /// @param axis Split orientation (`Vertical` or `Horizontal`).
    /// @param ratioMilli Split fraction in `[100, 900]`.
    /// @return True when inserted cleanly within `kMaxTiledSurfaces`.
    [[nodiscard]] constexpr bool insertTiled(uint32_t surfaceId, SplitAxis axis, uint32_t ratioMilli) noexcept
    {
        if ((surfaceId == 0U) || (m_tiledCount >= kMaxTiledSurfaces)) {
            return false;
        }
        if ((axis != SplitAxis::Vertical) && (axis != SplitAxis::Horizontal)) {
            return false;
        }
        if ((ratioMilli < 100U) || (ratioMilli > 900U)) {
            return false;
        }
        for (size_t i = 0U; i < m_tiledCount; ++i) {
            if (m_tiled[i].surfaceId == surfaceId) {
                return false;
            }
        }
        m_tiled[m_tiledCount] = TileNode { surfaceId, axis, ratioMilli, proto::PixelRect32 { }, true };
        ++m_tiledCount;
        return true;
    }

    /// @brief Remove one tiled surface while compacting sibling order.
    /// @param surfaceId Non-zero tiled surface identifier.
    /// @return True when found and removed.
    [[nodiscard]] constexpr bool removeTiled(uint32_t surfaceId) noexcept
    {
        size_t found = kMaxTiledSurfaces;
        for (size_t i = 0U; i < m_tiledCount; ++i) {
            if (m_tiled[i].surfaceId == surfaceId) {
                found = i;
                break;
            }
        }
        if (found == kMaxTiledSurfaces) {
            return false;
        }
        for (size_t i = found; (i + 1U) < m_tiledCount; ++i) {
            m_tiled[i] = m_tiled[i + 1U];
        }
        --m_tiledCount;
        m_tiled[m_tiledCount] = TileNode { };
        return true;
    }

    /// @brief Iteratively partition `workspaceArea` across all active tiled surfaces.
    /// @param workspaceArea Target logical rectangle with positive dimensions.
    /// @return True when partitioning completed cleanly with zero recursion.
    [[nodiscard]] constexpr bool computeLayout(const proto::PixelRect32& workspaceArea) noexcept
    {
        if (!isValidWorkspaceArea(workspaceArea)) {
            return false;
        }
        if (m_tiledCount == 0U) {
            ++m_layoutVersion;
            return true;
        }
        std::array<PartitionWorkItem, kMaxTiledSurfaces> stack { };
        size_t stackTop = 1U;
        stack[0]        = PartitionWorkItem { 0U, m_tiledCount, workspaceArea, 0U };
        while (stackTop > 0U) {
            --stackTop;
            const PartitionWorkItem item = stack[stackTop];
            const size_t count           = item.end - item.begin;
            if (count == 1U) {
                m_tiled[item.begin].bounds = item.area;
                continue;
            }
            const size_t mid          = item.begin + (count / 2U);
            const SplitAxis axis      = chooseSplitAxis(item);
            const uint32_t ratioMilli = chooseSplitRatio(item, mid);
            proto::PixelRect32 firstBox { };
            proto::PixelRect32 secondBox { };
            splitRectangle(item.area, axis, ratioMilli, firstBox, secondBox);
            if (stackTop < kMaxTiledSurfaces) {
                stack[stackTop] = PartitionWorkItem { mid, item.end, secondBox, item.depth + 1U };
                ++stackTop;
            }
            if (stackTop < kMaxTiledSurfaces) {
                stack[stackTop] = PartitionWorkItem { item.begin, mid, firstBox, item.depth + 1U };
                ++stackTop;
            }
        }
        ++m_layoutVersion;
        return true;
    }

    /// @brief Read one tiled node and its computed bounds by index.
    /// @param index Zero-based index below `tiledCount()`.
    /// @param outNode Destination record written on success.
    /// @return True when `index` refers to an active tiled node.
    [[nodiscard]] constexpr bool tiledNodeAt(size_t index, TileNode& outNode) const noexcept
    {
        if (index >= m_tiledCount) {
            outNode = TileNode { };
            return false;
        }
        outNode = m_tiled[index];
        return true;
    }

    /// @brief Return count of active tiled surfaces.
    /// @return Tiled surface count bounded by `kMaxTiledSurfaces`.
    [[nodiscard]] constexpr size_t tiledCount() const noexcept
    {
        return m_tiledCount;
    }

    /// @brief Return mutable reference to the independent ordered floating layer.
    /// @return Reference to `m_floating`.
    [[nodiscard]] constexpr FloatingLayer& floatingLayer() noexcept
    {
        return m_floating;
    }

    /// @brief Return read-only reference to the independent ordered floating layer.
    /// @return Const reference to `m_floating`.
    [[nodiscard]] constexpr const FloatingLayer& floatingLayer() const noexcept
    {
        return m_floating;
    }

    /// @brief Return monotonic layout version counter.
    /// @return Count of completed `computeLayout` runs.
    [[nodiscard]] constexpr uint64_t layoutVersion() const noexcept
    {
        return m_layoutVersion;
    }

    /// @brief Compute integer split extent preserving non-zero leaf bounds when possible.
    /// @param total Remaining width or height to partition.
    /// @param ratioMilli Requested split ratio in `[100, 900]`.
    /// @return Integer pixel share strictly inside `[1, total - 1]` when `total >= 2`.
    [[nodiscard]] static constexpr uint32_t clampSplit(uint32_t total, uint32_t ratioMilli) noexcept
    {
        if (total <= 1U) {
            return total;
        }
        const uint64_t raw = (static_cast<uint64_t>(total) * static_cast<uint64_t>(ratioMilli)) / 1000ULL;
        uint32_t share     = (raw >= static_cast<uint64_t>(total)) ? (total - 1U) : static_cast<uint32_t>(raw);
        if (share == 0U) {
            share = 1U;
        }
        return share;
    }

private:
    /// @brief Iterative partition stack record for balanced binary layout splits.
    /// @satisfies REQ-DS-007-01
    struct PartitionWorkItem {
        /// @brief Inclusive start index inside `m_tiled`.
        size_t begin { 0U };
        /// @brief Exclusive end index inside `m_tiled`.
        size_t end { 0U };
        /// @brief Logical rectangle assigned to `[begin, end)`.
        proto::PixelRect32 area { };
        /// @brief Split depth controlling alternating partition axes.
        uint32_t depth { 0U };
    };

    /// @brief Choose vertical or horizontal split axis for a partition item.
    /// @param item Current work item covering `[begin, end)`.
    /// @return Chosen `SplitAxis` preserving balanced aspect ratios.
    [[nodiscard]] constexpr SplitAxis chooseSplitAxis(const PartitionWorkItem& item) const noexcept
    {
        if (m_tiledCount <= 3U) {
            return m_tiled[item.begin].axis;
        }
        const SplitAxis rootAxis = m_tiled[0].axis;
        if ((item.depth & 1U) == 0U) {
            return rootAxis;
        }
        return (rootAxis == SplitAxis::Vertical) ? SplitAxis::Horizontal : SplitAxis::Vertical;
    }

    /// @brief Choose split ratio matching node preference for pairs or balanced share for groups.
    /// @param item Current work item covering `[begin, end)`.
    /// @param mid Midpoint splitting `[begin, end)` into left and right halves.
    /// @return Ratio in milli-units inside `[100, 900]`.
    [[nodiscard]] constexpr uint32_t chooseSplitRatio(const PartitionWorkItem& item, size_t mid) const noexcept
    {
        const size_t count = item.end - item.begin;
        if (count == 2U) {
            return m_tiled[item.begin].ratioMilli;
        }
        const size_t leftCount = mid - item.begin;
        return static_cast<uint32_t>((leftCount * 1000U) / count);
    }

    /// @brief Split `area` along `axis` using `ratioMilli` into two disjoint rectangles.
    /// @param area Parent logical rectangle.
    /// @param axis Partition orientation.
    /// @param ratioMilli Split fraction in `[100, 900]`.
    /// @param firstBox Output left or top child rectangle.
    /// @param secondBox Output right or bottom child rectangle.
    static constexpr void splitRectangle(const proto::PixelRect32& area, SplitAxis axis, uint32_t ratioMilli,
        proto::PixelRect32& firstBox, proto::PixelRect32& secondBox) noexcept
    {
        if (axis == SplitAxis::Vertical) {
            const uint32_t splitW = clampSplit(area.width, ratioMilli);
            const int32_t nextX   = area.x + static_cast<int32_t>(splitW);
            firstBox              = proto::PixelRect32 { area.x, area.y, splitW, area.height };
            secondBox             = proto::PixelRect32 { nextX, area.y, area.width - splitW, area.height };
        } else {
            const uint32_t splitH = clampSplit(area.height, ratioMilli);
            const int32_t nextY   = area.y + static_cast<int32_t>(splitH);
            firstBox              = proto::PixelRect32 { area.x, area.y, area.width, splitH };
            secondBox             = proto::PixelRect32 { area.x, nextY, area.width, area.height - splitH };
        }
    }

    /// @brief Validate workspace extents and right/bottom signed-origin overflow bounds.
    /// @param area Candidate logical workspace rectangle.
    /// @return True when dimensions lie in `[32, 16384]` and edges fit in `int32_t`.
    [[nodiscard]] static constexpr bool isValidWorkspaceArea(const proto::PixelRect32& area) noexcept
    {
        const bool widthOk  = (area.width >= kMinTileExtentPx) && (area.width <= proto::kMaxDimensionPx);
        const bool heightOk = (area.height >= kMinTileExtentPx) && (area.height <= proto::kMaxDimensionPx);
        const bool rightOk  = (static_cast<int64_t>(area.x) + static_cast<int64_t>(area.width)) <= 2147483647LL;
        const bool bottomOk = (static_cast<int64_t>(area.y) + static_cast<int64_t>(area.height)) <= 2147483647LL;
        return widthOk && heightOk && rightOk && bottomOk;
    }

    /// @brief Compact ordered array storing active tiled surface leaves.
    std::array<TileNode, kMaxTiledSurfaces> m_tiled { };
    /// @brief Count of populated tiled entries inside `m_tiled`.
    size_t m_tiledCount { 0U };
    /// @brief Independent ordered floating window layer.
    FloatingLayer m_floating { };
    /// @brief Monotonic version incremented on every valid layout recompute.
    uint64_t m_layoutVersion { 0ULL };
};

/// @brief Delegate one deterministic workspace layout recompute to `tree`.
/// @param tree Target hybrid workspace tree.
/// @param workspaceArea Logical bounds to partition.
/// @return True when layout computation succeeded cleanly.
/// @satisfies REQ-DS-007-01
[[nodiscard]] constexpr bool computeLayout(HybridWorkspaceTree& tree, const proto::PixelRect32& workspaceArea) noexcept
{
    return tree.computeLayout(workspaceArea);
}

} // namespace dreadnought::wm
