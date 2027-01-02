#pragma once

#include "dreadnought/proto/OutputGeometryWire.hpp"
#include "dreadnought/wm/OutputLayoutGraph.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

/// @brief Split-process window manager authority, layout, workspaces, placement, and `SSD` chrome.
namespace dreadnought::wm {

/// @brief Maximum surfaces tracked for hot-unplug monitor evacuation.
/// @satisfies REQ-DS-006-05
inline constexpr size_t kMaxEvacuatedSurfaces = 64U;

/// @brief Ownership record placing one surface onto a monitor and workspace.
/// @satisfies REQ-DS-006-05
struct TrackedWindowPlacement {
    /// @brief Non-zero client surface identifier.
    uint32_t surfaceId { 0U };
    /// @brief Active output identifier, or zero when parked headless.
    uint32_t outputId { 0U };
    /// @brief Workspace identifier owning this surface.
    uint32_t workspaceId { 1U };
    /// @brief Surface bounds inside global desktop coordinates.
    proto::PixelRect32 bounds { };
    /// @brief True when parked because zero active monitors remained.
    bool parkedHeadless { false };
    /// @brief True when this slot tracks a live surface.
    bool active { false };
};

/// @brief Summary emitted after evacuating one disconnected monitor.
/// @satisfies REQ-DS-006-05
struct EvacuationReport {
    /// @brief Identifier of the disconnected monitor removed.
    uint32_t removedOutputId { 0U };
    /// @brief Surviving monitor receiving evacuated windows, or zero when headless.
    uint32_t targetOutputId { 0U };
    /// @brief Count of surfaces migrated onto `targetOutputId`.
    uint32_t migratedCount { 0U };
    /// @brief Count of surfaces parked into the headless survival bucket.
    uint32_t parkedCount { 0U };
    /// @brief True when evacuation left zero windows stranded on the dead output.
    bool zeroStranded { true };
};

/// @brief Migrates workspaces and surfaces cleanly onto surviving monitors on disconnect.
/// @satisfies REQ-DS-006-05
class OutputEvacuation final {
public:
    /// @brief Insert or update one tracked surface placement.
    /// @param placement Surface identifier, output, workspace, and logical bounds.
    /// @return True when stored cleanly within `kMaxEvacuatedSurfaces`.
    [[nodiscard]] constexpr bool trackSurface(const TrackedWindowPlacement& placement) noexcept
    {
        if ((placement.surfaceId == 0U) || (!isValidBounds(placement.bounds))) {
            return false;
        }
        size_t freeSlot = kMaxEvacuatedSurfaces;
        for (size_t i = 0U; i < kMaxEvacuatedSurfaces; ++i) {
            if ((m_surfaces[i].active) && (m_surfaces[i].surfaceId == placement.surfaceId)) {
                m_surfaces[i]        = placement;
                m_surfaces[i].active = true;
                return true;
            }
            if ((!m_surfaces[i].active) && (freeSlot == kMaxEvacuatedSurfaces)) {
                freeSlot = i;
            }
        }
        if (freeSlot == kMaxEvacuatedSurfaces) {
            return false;
        }
        m_surfaces[freeSlot]        = placement;
        m_surfaces[freeSlot].active = true;
        ++m_activeCount;
        return true;
    }

    /// @brief Remove one destroyed surface from evacuation tracking.
    /// @param surfaceId Non-zero target surface identifier.
    /// @return True when removed cleanly.
    [[nodiscard]] constexpr bool removeSurface(uint32_t surfaceId) noexcept
    {
        for (size_t i = 0U; i < kMaxEvacuatedSurfaces; ++i) {
            if ((m_surfaces[i].active) && (m_surfaces[i].surfaceId == surfaceId)) {
                m_surfaces[i] = TrackedWindowPlacement { };
                --m_activeCount;
                return true;
            }
        }
        return false;
    }

    /// @brief Query tracked placement record for one surface identifier.
    /// @param surfaceId Non-zero target surface identifier.
    /// @param outPlacement Destination record written on success.
    /// @return True when `surfaceId` exists inside the table.
    [[nodiscard]] constexpr bool querySurface(uint32_t surfaceId, TrackedWindowPlacement& outPlacement) const noexcept
    {
        for (size_t i = 0U; i < kMaxEvacuatedSurfaces; ++i) {
            if ((m_surfaces[i].active) && (m_surfaces[i].surfaceId == surfaceId)) {
                outPlacement = m_surfaces[i];
                return true;
            }
        }
        outPlacement = TrackedWindowPlacement { };
        return false;
    }

    /// @brief Migrate every surface bound to `removedOutputId` onto a survivor or headless bucket.
    /// @param removedOutputId Identifier of the disconnected monitor.
    /// @param layout Active coordinate graph containing candidate surviving monitors.
    /// @param outReport Destination summary populated with migrated and parked counts.
    /// @return True when `removedOutputId` is non-zero and evacuation completes.
    [[nodiscard]] constexpr bool evacuateDisconnectedOutput(
        uint32_t removedOutputId, const OutputLayoutGraph& layout, EvacuationReport& outReport) noexcept
    {
        outReport = EvacuationReport { };
        if (removedOutputId == 0U) {
            outReport.zeroStranded = false;
            return false;
        }
        outReport.removedOutputId = removedOutputId;
        OutputPlacement survivor { };
        const bool hasSurvivor   = layout.primarySurvivorExcluding(removedOutputId, survivor);
        outReport.targetOutputId = hasSurvivor ? survivor.outputId : 0U;
        for (size_t i = 0U; i < kMaxEvacuatedSurfaces; ++i) {
            if ((!m_surfaces[i].active) || (m_surfaces[i].outputId != removedOutputId)) {
                continue;
            }
            if (hasSurvivor) {
                m_surfaces[i].outputId       = survivor.outputId;
                m_surfaces[i].parkedHeadless = false;
                m_surfaces[i].bounds         = clampBoundsToOutput(m_surfaces[i].bounds, survivor.logicalBounds);
                ++outReport.migratedCount;
            } else {
                m_surfaces[i].outputId       = 0U;
                m_surfaces[i].parkedHeadless = true;
                ++outReport.parkedCount;
            }
        }
        outReport.zeroStranded = true;
        return true;
    }

    /// @brief Restore all headless-parked surfaces onto one newly connected monitor.
    /// @param target Target monitor placement receiving parked surfaces.
    /// @return Count of surfaces restored from headless parking.
    [[nodiscard]] constexpr uint32_t restoreParkedToOutput(const OutputPlacement& target) noexcept
    {
        if ((target.outputId == 0U) || (!isValidBounds(target.logicalBounds))) {
            return 0U;
        }
        uint32_t restored = 0U;
        for (size_t i = 0U; i < kMaxEvacuatedSurfaces; ++i) {
            if ((m_surfaces[i].active) && (m_surfaces[i].parkedHeadless)) {
                m_surfaces[i].outputId       = target.outputId;
                m_surfaces[i].parkedHeadless = false;
                m_surfaces[i].bounds         = clampBoundsToOutput(m_surfaces[i].bounds, target.logicalBounds);
                ++restored;
            }
        }
        return restored;
    }

    /// @brief Return count of active tracked surfaces.
    /// @return Tracked surface count bounded by `kMaxEvacuatedSurfaces`.
    [[nodiscard]] constexpr uint32_t activeSurfaceCount() const noexcept
    {
        return m_activeCount;
    }

private:
    /// @brief Validate non-empty rectangle extents and signed `32`-bit right/bottom edges.
    /// @param bounds Candidate rectangle to check.
    /// @return True when dimensions fit `kMaxDimensionPx` and edges fit in `int32_t`.
    [[nodiscard]] static constexpr bool isValidBounds(const proto::PixelRect32& bounds) noexcept
    {
        const bool dimsOk = (bounds.width > 0U) && (bounds.height > 0U) && (bounds.width <= proto::kMaxDimensionPx)
            && (bounds.height <= proto::kMaxDimensionPx);
        const int64_t edge = 2147483647LL;
        const bool edgeOk  = ((static_cast<int64_t>(bounds.x) + static_cast<int64_t>(bounds.width)) <= edge)
            && ((static_cast<int64_t>(bounds.y) + static_cast<int64_t>(bounds.height)) <= edge);
        return dimsOk && edgeOk;
    }

    /// @brief Clamp one surface rectangle inside `outputBounds`.
    /// @param surface Candidate surface bounds.
    /// @param outputBounds Surviving target output bounds.
    /// @return Clamped rectangle fitting strictly inside `outputBounds`.
    [[nodiscard]] static constexpr proto::PixelRect32 clampBoundsToOutput(
        const proto::PixelRect32& surface, const proto::PixelRect32& outputBounds) noexcept
    {
        const uint32_t width  = (surface.width <= outputBounds.width) ? surface.width : outputBounds.width;
        const uint32_t height = (surface.height <= outputBounds.height) ? surface.height : outputBounds.height;
        const int64_t minX    = static_cast<int64_t>(outputBounds.x);
        const int64_t minY    = static_cast<int64_t>(outputBounds.y);
        const int64_t maxX    = minX + static_cast<int64_t>(outputBounds.width - width);
        const int64_t maxY    = minY + static_cast<int64_t>(outputBounds.height - height);
        const int64_t rawX    = static_cast<int64_t>(surface.x);
        const int64_t rawY    = static_cast<int64_t>(surface.y);
        int64_t clampedX      = rawX;
        int64_t clampedY      = rawY;
        if (clampedX < minX) {
            clampedX = minX;
        } else if (clampedX > maxX) {
            clampedX = maxX;
        } else {
            static_cast<void>(clampedX);
        }
        if (clampedY < minY) {
            clampedY = minY;
        } else if (clampedY > maxY) {
            clampedY = maxY;
        } else {
            static_cast<void>(clampedY);
        }
        return proto::PixelRect32 { static_cast<int32_t>(clampedX), static_cast<int32_t>(clampedY), width, height };
    }

    /// @brief Fixed array storing tracked surface placements.
    std::array<TrackedWindowPlacement, kMaxEvacuatedSurfaces> m_surfaces { };
    /// @brief Active tracked surface count.
    uint32_t m_activeCount { 0U };
};

/// @brief Delegate one disconnected monitor evacuation to `evacuator`.
/// @param evacuator Active evacuation coordinator.
/// @param removedOutputId Identifier of the disconnected monitor.
/// @param layout Active coordinate graph holding surviving monitors.
/// @param outReport Destination summary populated on completion.
/// @return True when evacuation finished with zero stranded surfaces.
/// @satisfies REQ-DS-006-05
[[nodiscard]] constexpr bool evacuateDisconnectedOutput(OutputEvacuation& evacuator, uint32_t removedOutputId,
    const OutputLayoutGraph& layout, EvacuationReport& outReport) noexcept
{
    return evacuator.evacuateDisconnectedOutput(removedOutputId, layout, outReport);
}

} // namespace dreadnought::wm
