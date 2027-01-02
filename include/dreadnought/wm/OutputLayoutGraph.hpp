#pragma once

#include "dreadnought/proto/OutputGeometryWire.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

/// @brief Split-process window manager authority, layout, workspaces, placement, and `SSD` chrome.
namespace dreadnought::wm {

/// @brief Maximum connected monitors arranged inside one desktop coordinate graph.
/// @satisfies REQ-DS-006-04
inline constexpr size_t kMaxLayoutOutputs = 8U;

/// @brief Placement of one active monitor inside the shared logical desktop space.
/// @satisfies REQ-DS-006-04
struct OutputPlacement {
    /// @brief Non-zero stable display output identifier.
    uint32_t outputId { 0U };
    /// @brief Monitor logical rectangle in desktop coordinates.
    proto::PixelRect32 logicalBounds { };
    /// @brief Milli-scale `HiDPI` density factor (`1000..4000`).
    uint32_t scaleMilli { proto::kMinScaleMilli };
};

/// @brief Return true when one monitor placement carries valid ID, scale, and dimensions.
/// @param placement Candidate monitor placement to validate.
/// @return True when ID, scale, width, and height satisfy protocol limits.
/// @satisfies REQ-DS-006-04
[[nodiscard]] constexpr bool isPlacementValid(const OutputPlacement& placement) noexcept
{
    const bool dimsOk = (placement.logicalBounds.width >= proto::kMinDimensionPx)
        && (placement.logicalBounds.height >= proto::kMinDimensionPx)
        && (placement.logicalBounds.width <= proto::kMaxDimensionPx)
        && (placement.logicalBounds.height <= proto::kMaxDimensionPx);
    const int64_t maxEdge = 2147483647LL;
    const bool edgesOk
        = ((static_cast<int64_t>(placement.logicalBounds.x) + static_cast<int64_t>(placement.logicalBounds.width))
              <= maxEdge)
        && ((static_cast<int64_t>(placement.logicalBounds.y) + static_cast<int64_t>(placement.logicalBounds.height))
            <= maxEdge);
    return (placement.outputId != 0U) && proto::isValidScaleMilli(placement.scaleMilli) && dimsOk && edgesOk;
}

/// @brief Return true when two monitor rectangles overlap with positive area.
/// @param first First monitor bounds rectangle.
/// @param second Second monitor bounds rectangle.
/// @return True when interior overlap exists along both axes.
/// @satisfies REQ-DS-006-04
[[nodiscard]] constexpr bool doPlacementsOverlap(
    const proto::PixelRect32& first, const proto::PixelRect32& second) noexcept
{
    const int64_t firstRight   = static_cast<int64_t>(first.x) + static_cast<int64_t>(first.width);
    const int64_t firstBottom  = static_cast<int64_t>(first.y) + static_cast<int64_t>(first.height);
    const int64_t secondRight  = static_cast<int64_t>(second.x) + static_cast<int64_t>(second.width);
    const int64_t secondBottom = static_cast<int64_t>(second.y) + static_cast<int64_t>(second.height);
    return (static_cast<int64_t>(first.x) < secondRight) && (static_cast<int64_t>(second.x) < firstRight)
        && (static_cast<int64_t>(first.y) < secondBottom) && (static_cast<int64_t>(second.y) < firstBottom);
}

/// @brief Return true when two monitor rectangles share a positive-length boundary edge.
/// @param current First monitor bounds rectangle.
/// @param neighbour Second monitor bounds rectangle.
/// @return True when vertical or horizontal adjacency exists beyond a single corner.
/// @satisfies REQ-DS-006-04
[[nodiscard]] constexpr bool doPlacementsShareEdge(
    const proto::PixelRect32& current, const proto::PixelRect32& neighbour) noexcept
{
    const int64_t curRight  = static_cast<int64_t>(current.x) + static_cast<int64_t>(current.width);
    const int64_t curBottom = static_cast<int64_t>(current.y) + static_cast<int64_t>(current.height);
    const int64_t nbrRight  = static_cast<int64_t>(neighbour.x) + static_cast<int64_t>(neighbour.width);
    const int64_t nbrBottom = static_cast<int64_t>(neighbour.y) + static_cast<int64_t>(neighbour.height);
    const bool touchesVert
        = (curRight == static_cast<int64_t>(neighbour.x)) || (nbrRight == static_cast<int64_t>(current.x));
    const bool overlapsVert
        = (static_cast<int64_t>(current.y) < nbrBottom) && (static_cast<int64_t>(neighbour.y) < curBottom);
    const bool touchesHorz
        = (curBottom == static_cast<int64_t>(neighbour.y)) || (nbrBottom == static_cast<int64_t>(current.y));
    const bool overlapsHorz
        = (static_cast<int64_t>(current.x) < nbrRight) && (static_cast<int64_t>(neighbour.x) < curRight);
    return (touchesVert && overlapsVert) || (touchesHorz && overlapsHorz);
}

/// @brief Validate per-entry fields, identifier uniqueness, and pairwise non-overlap.
/// @param outputs Non-empty bounded span of active monitor placements.
/// @return True when every entry is valid, unique, and non-overlapping.
/// @satisfies REQ-DS-006-04
[[nodiscard]] constexpr bool validatePlacementsDisjoint(std::span<const OutputPlacement> outputs) noexcept
{
    for (size_t i = 0U; i < outputs.size(); ++i) {
        if (!isPlacementValid(outputs[i])) {
            return false;
        }
        for (size_t j = i + 1U; j < outputs.size(); ++j) {
            if ((outputs[i].outputId == outputs[j].outputId)
                || doPlacementsOverlap(outputs[i].logicalBounds, outputs[j].logicalBounds)) {
                return false;
            }
        }
    }
    return true;
}

/// @brief Verify via `BFS` that all monitors form one edge-connected component.
/// @param outputs Non-empty bounded span of active monitor placements.
/// @return True when every monitor is reachable from index `0` across shared edges.
/// @satisfies REQ-DS-006-04
[[nodiscard]] constexpr bool isLayoutGraphConnected(std::span<const OutputPlacement> outputs) noexcept
{
    std::array<bool, kMaxLayoutOutputs> visited { };
    std::array<size_t, kMaxLayoutOutputs> queue { };
    size_t head = 0U;
    size_t tail = 1U;
    visited[0]  = true;
    queue[0]    = 0U;
    while (head < tail) {
        const proto::PixelRect32& current = outputs[queue[head]].logicalBounds;
        ++head;
        for (size_t nxt = 0U; nxt < outputs.size(); ++nxt) {
            if ((!visited[nxt]) && doPlacementsShareEdge(current, outputs[nxt].logicalBounds)) {
                visited[nxt] = true;
                queue[tail]  = nxt;
                ++tail;
            }
        }
    }
    return tail == outputs.size();
}

/// @brief Validate uniqueness, non-overlap, and positive-edge connectivity of `outputs`.
/// @param outputs Candidate span of active monitor placements (`1..8`).
/// @return True when monitors form one contiguous non-overlapping desktop graph.
/// @satisfies REQ-DS-006-04
[[nodiscard]] constexpr bool validateContiguousLayout(std::span<const OutputPlacement> outputs) noexcept
{
    if ((outputs.empty()) || (outputs.size() > kMaxLayoutOutputs)) {
        return false;
    }
    if (!validatePlacementsDisjoint(outputs)) {
        return false;
    }
    return isLayoutGraphConnected(outputs);
}

/// @brief Validated contiguous multi-monitor desktop coordinate graph manager.
/// @satisfies REQ-DS-006-04
class OutputLayoutGraph final {
public:
    /// @brief Validate and atomically install a new contiguous monitor layout.
    /// @param outputs Candidate span of active monitor placements.
    /// @return True when accepted; prior valid layout stays intact on failure.
    [[nodiscard]] constexpr bool applyLayout(std::span<const OutputPlacement> outputs) noexcept
    {
        if (!validateContiguousLayout(outputs)) {
            return false;
        }
        for (size_t i = 0U; i < kMaxLayoutOutputs; ++i) {
            if (i < outputs.size()) {
                m_outputs[i] = outputs[i];
            } else {
                m_outputs[i] = OutputPlacement { };
            }
        }
        m_count = outputs.size();
        ++m_revision;
        return true;
    }

    /// @brief Look up one monitor placement by output identifier.
    /// @param outputId Non-zero identifier to search.
    /// @param outPlacement Destination record written on success.
    /// @return True when `outputId` exists inside the active layout graph.
    [[nodiscard]] constexpr bool findOutput(uint32_t outputId, OutputPlacement& outPlacement) const noexcept
    {
        for (size_t i = 0U; i < m_count; ++i) {
            if (m_outputs[i].outputId == outputId) {
                outPlacement = m_outputs[i];
                return true;
            }
        }
        outPlacement = OutputPlacement { };
        return false;
    }

    /// @brief Select the first surviving monitor excluding `removedOutputId`.
    /// @param removedOutputId Disconnected monitor identifier to exclude.
    /// @param outSurvivor Destination record populated when a survivor exists.
    /// @return True when at least one active surviving monitor remains.
    [[nodiscard]] constexpr bool primarySurvivorExcluding(
        uint32_t removedOutputId, OutputPlacement& outSurvivor) const noexcept
    {
        for (size_t i = 0U; i < m_count; ++i) {
            if (m_outputs[i].outputId != removedOutputId) {
                outSurvivor = m_outputs[i];
                return true;
            }
        }
        outSurvivor = OutputPlacement { };
        return false;
    }

    /// @brief Read one active monitor placement by compact index.
    /// @param index Zero-based index below `outputCount()`.
    /// @param outPlacement Destination record written on success.
    /// @return True when `index` refers to an active monitor.
    [[nodiscard]] constexpr bool outputAt(size_t index, OutputPlacement& outPlacement) const noexcept
    {
        if (index >= m_count) {
            outPlacement = OutputPlacement { };
            return false;
        }
        outPlacement = m_outputs[index];
        return true;
    }

    /// @brief Return count of active monitors in the desktop coordinate graph.
    /// @return Monitor count bounded by `kMaxLayoutOutputs`.
    [[nodiscard]] constexpr size_t outputCount() const noexcept
    {
        return m_count;
    }

    /// @brief Return monotonic layout graph revision counter.
    /// @return Accepted layout install count.
    [[nodiscard]] constexpr uint64_t revision() const noexcept
    {
        return m_revision;
    }

private:
    /// @brief Active contiguous monitor placements.
    std::array<OutputPlacement, kMaxLayoutOutputs> m_outputs { };
    /// @brief Number of populated monitor placements in `m_outputs`.
    size_t m_count { 0U };
    /// @brief Monotonic revision incremented on each valid `applyLayout`.
    uint64_t m_revision { 0ULL };
};

} // namespace dreadnought::wm
