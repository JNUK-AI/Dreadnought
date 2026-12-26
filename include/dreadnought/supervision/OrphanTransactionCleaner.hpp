#pragma once

#include "dreadnought/isolation/InputFocusRouter.hpp"
#include "dreadnought/supervision/SessionSurvivalTable.hpp"
#include "dreadnought/wm/ConfigureNegotiator.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

/// @brief Badge-authenticated service supervision, session survival, snapshots, and calibration retention.
namespace dreadnought::supervision {

/// @brief Summary emitted after cancelling orphan resize proposals and re-anchoring focus.
/// @satisfies REQ-DS-008-03
struct CleanupSummary {
    /// @brief Count of unacknowledged resize proposals cancelled cleanly.
    uint32_t cancelledProposals { 0U };
    /// @brief Focused surface identifier active before reconciliation.
    uint32_t priorFocusSurfaceId { 0U };
    /// @brief Valid live surface identifier holding focus after cleanup, or `0`.
    uint32_t resolvedFocusSurfaceId { 0U };
    /// @brief Count of pressed keys released during focus re-anchoring.
    uint32_t releasedKeyCount { 0U };
    /// @brief True when focus transitioned away from an invalid or dead surface.
    bool focusChanged { false };
};

/// @brief Cancels orphaned resize proposals and keeps focus anchored on valid surfaces.
/// @satisfies REQ-DS-008-03
class OrphanTransactionCleaner final {
public:
    /// @brief Select a valid focus target from `liveSurfaceIds` without dangling references.
    /// @param currentFocusId Prior focused surface identifier before reconciliation.
    /// @param liveSurfaceIds Active surviving client surface identifiers.
    /// @return `currentFocusId` when live, else first non-zero live ID, else `0`.
    [[nodiscard]] static constexpr uint32_t selectFallbackFocus(
        uint32_t currentFocusId, std::span<const uint32_t> liveSurfaceIds) noexcept
    {
        uint32_t firstLive = 0U;
        for (size_t i = 0U; i < liveSurfaceIds.size(); ++i) {
            const uint32_t candidate = liveSurfaceIds[i];
            if (candidate == 0U) {
                continue;
            }
            if (firstLive == 0U) {
                firstLive = candidate;
            }
            if (candidate == currentFocusId) {
                return currentFocusId;
            }
        }
        return firstLive;
    }

    /// @brief Cancel unacknowledged proposals and re-anchor focus onto a live surface.
    /// @param negotiator Configure negotiator tracking pending resize serials.
    /// @param focusRouter Exclusive raw input focus router.
    /// @param survivalTable Table holding active surviving client surfaces.
    /// @return Summary recording cancelled proposals and resolved focus target.
    [[nodiscard]] constexpr CleanupSummary reconcileAfterWmExit(wm::ConfigureNegotiator& negotiator,
        isolation::InputFocusRouter& focusRouter, const SessionSurvivalTable& survivalTable) noexcept
    {
        const uint32_t cancelled = negotiator.cancelAllPendingProposals();
        std::array<uint32_t, kMaxSurvivingSurfaces> liveIds { };
        const size_t liveCount = survivalTable.activeCount();
        for (size_t i = 0U; i < liveCount; ++i) {
            SurvivingSurfaceRecord record { };
            if (survivalTable.recordAt(i, record)) {
                liveIds[i] = record.surfaceId;
            }
        }
        const uint32_t priorFocus = focusRouter.focusedSurface();
        const uint32_t nextFocus
            = selectFallbackFocus(priorFocus, std::span<const uint32_t>(liveIds.data(), liveCount));
        uint32_t releasedKeys = 0U;
        const bool changed    = (nextFocus != priorFocus);
        if (changed) {
            const isolation::KeyReleaseBatch released = focusRouter.setFocusedSurface(nextFocus);
            releasedKeys                              = static_cast<uint32_t>(released.count);
        }
        ++m_cleanupRuns;
        m_totalCancelledProposals += cancelled;
        return CleanupSummary { cancelled, priorFocus, nextFocus, releasedKeys, changed };
    }

    /// @brief Return cumulative count of reconciliation passes executed.
    /// @return Reconciliation run counter.
    [[nodiscard]] constexpr uint64_t cleanupRuns() const noexcept
    {
        return m_cleanupRuns;
    }

    /// @brief Return cumulative count of orphan resize proposals cancelled.
    /// @return Cancelled proposal counter.
    [[nodiscard]] constexpr uint64_t totalCancelledProposals() const noexcept
    {
        return m_totalCancelledProposals;
    }

private:
    /// @brief Total executed `reconcileAfterWmExit` reconciliation passes.
    uint64_t m_cleanupRuns { 0ULL };
    /// @brief Total unacknowledged resize proposals cancelled across restarts.
    uint64_t m_totalCancelledProposals { 0ULL };
};

/// @brief Delegate orphan proposal cleanup and focus reconciliation to `cleaner`.
/// @param cleaner Active orphan transaction cleaner instance.
/// @param negotiator Configure negotiator tracking pending resize serials.
/// @param focusRouter Exclusive raw input focus router.
/// @param survivalTable Table holding active surviving client surfaces.
/// @return Summary recording cancelled proposals and resolved focus target.
/// @satisfies REQ-DS-008-03
[[nodiscard]] constexpr CleanupSummary reconcileAfterWmExit(OrphanTransactionCleaner& cleaner,
    wm::ConfigureNegotiator& negotiator, isolation::InputFocusRouter& focusRouter,
    const SessionSurvivalTable& survivalTable) noexcept
{
    return cleaner.reconcileAfterWmExit(negotiator, focusRouter, survivalTable);
}

} // namespace dreadnought::supervision
