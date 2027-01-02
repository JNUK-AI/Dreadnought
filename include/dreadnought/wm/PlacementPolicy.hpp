#pragma once

#include "dreadnought/proto/OutputGeometryWire.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

/// @brief Split-process window manager authority, layout, workspaces, placement, and `SSD` chrome.
namespace dreadnought::wm {

/// @brief Maximum saved deterministic placements retained across sessions.
/// @satisfies REQ-DS-007-03
inline constexpr size_t kMaxSavedPlacements = 32U;

/// @brief Decision returned when resolving initial surface placement geometry.
/// @satisfies REQ-DS-007-03
enum class PlacementOutcome : uint8_t {
    /// @brief Restored saved deterministic bounds clamped to target output.
    RestoredSaved = 0U,
    /// @brief Assigned deterministic centred geometry inside target output.
    DefaultCentred = 1U,
    /// @brief Accepted privileged window manager explicit global placement.
    AcceptedWmGlobal = 2U,
    /// @brief Denied unprivileged client global coordinate self-placement.
    DeniedClientGlobalRequest = 3U,
    /// @brief Rejected malformed surface or output geometry inputs.
    RejectedInvalidRequest = 4U,
};

/// @brief Saved deterministic placement keyed by numeric application class identifier.
/// @satisfies REQ-DS-007-03
struct SavedPlacement {
    /// @brief Non-zero stable application identifier key.
    uint64_t appKey { 0ULL };
    /// @brief Preferred workspace identifier.
    uint32_t workspaceId { 1U };
    /// @brief Saved logical bounds clamped during restore.
    proto::PixelRect32 bounds { };
    /// @brief True when this table slot holds a saved placement.
    bool active { false };
};

/// @brief Placement request describing caller privilege and optional coordinate hints.
/// @satisfies REQ-DS-007-03
struct PlacementRequest {
    /// @brief Non-zero stable application identifier key.
    uint64_t appKey { 0ULL };
    /// @brief Requested output logical bounds containing the window.
    proto::PixelRect32 outputBounds { };
    /// @brief Preferred surface width in pixels.
    uint32_t preferredWidthPx { 0U };
    /// @brief Preferred surface height in pixels.
    uint32_t preferredHeightPx { 0U };
    /// @brief True when request specifies explicit global `(x, y)` coordinates.
    bool requestsGlobalCoords { false };
    /// @brief True when request originates from the authenticated `wm` process.
    bool callerHasWmPrivilege { false };
    /// @brief Requested explicit global rectangle when `requestsGlobalCoords` is true.
    proto::PixelRect32 requestedGlobalBounds { };
};

/// @brief Resolved initial placement bounds and outcome status.
/// @satisfies REQ-DS-007-03
struct ResolvedPlacement {
    /// @brief Outcome code explaining how `bounds` was selected.
    PlacementOutcome outcome { PlacementOutcome::RejectedInvalidRequest };
    /// @brief Target workspace identifier for initial placement.
    uint32_t workspaceId { 1U };
    /// @brief Resolved logical window bounds clamped to output geometry.
    proto::PixelRect32 bounds { };
};

/// @brief Policy rejecting unprivileged global warps while restoring saved placements.
/// @satisfies REQ-DS-007-03
class PlacementPolicy final {
public:
    /// @brief Save or update one deterministic workspace placement entry.
    /// @param appKey Non-zero application key identifying the entry.
    /// @param workspaceId Non-zero target workspace identifier.
    /// @param bounds Non-empty logical bounds to save.
    /// @return True when stored within `kMaxSavedPlacements`.
    [[nodiscard]] constexpr bool recordSavedPlacement(
        uint64_t appKey, uint32_t workspaceId, const proto::PixelRect32& bounds) noexcept
    {
        if ((appKey == 0ULL) || (workspaceId == 0U) || (!isValidRect(bounds))) {
            return false;
        }
        size_t freeSlot = kMaxSavedPlacements;
        for (size_t i = 0U; i < kMaxSavedPlacements; ++i) {
            if ((m_saved[i].active) && (m_saved[i].appKey == appKey)) {
                m_saved[i] = SavedPlacement { appKey, workspaceId, bounds, true };
                return true;
            }
            if ((!m_saved[i].active) && (freeSlot == kMaxSavedPlacements)) {
                freeSlot = i;
            }
        }
        if (freeSlot == kMaxSavedPlacements) {
            return false;
        }
        m_saved[freeSlot] = SavedPlacement { appKey, workspaceId, bounds, true };
        ++m_savedCount;
        return true;
    }

    /// @brief Remove one saved placement entry keyed by `appKey`.
    /// @param appKey Non-zero application key to remove.
    /// @return True when found and removed.
    [[nodiscard]] constexpr bool removeSavedPlacement(uint64_t appKey) noexcept
    {
        for (size_t i = 0U; i < kMaxSavedPlacements; ++i) {
            if ((m_saved[i].active) && (m_saved[i].appKey == appKey)) {
                m_saved[i] = SavedPlacement { };
                --m_savedCount;
                return true;
            }
        }
        return false;
    }

    /// @brief Resolve initial window geometry while denying unprivileged global warps.
    /// @param request Caller privilege, preferred dimensions, and optional global coords.
    /// @return Resolved placement record and outcome code.
    [[nodiscard]] constexpr ResolvedPlacement resolveInitialGeometry(const PlacementRequest& request) noexcept
    {
        const bool prefOk = (request.preferredWidthPx > 0U) && (request.preferredHeightPx > 0U)
            && (request.preferredWidthPx <= proto::kMaxDimensionPx)
            && (request.preferredHeightPx <= proto::kMaxDimensionPx);
        if ((!isValidRect(request.outputBounds)) || (!prefOk)) {
            return ResolvedPlacement { PlacementOutcome::RejectedInvalidRequest, 0U, proto::PixelRect32 { } };
        }
        if (request.requestsGlobalCoords) {
            if (!request.callerHasWmPrivilege) {
                ++m_deniedGlobalRequests;
                return ResolvedPlacement { PlacementOutcome::DeniedClientGlobalRequest, 0U, proto::PixelRect32 { } };
            }
            if (!isValidRect(request.requestedGlobalBounds)) {
                return ResolvedPlacement { PlacementOutcome::RejectedInvalidRequest, 0U, proto::PixelRect32 { } };
            }
            return ResolvedPlacement {
                PlacementOutcome::AcceptedWmGlobal,
                1U,
                clampToOutput(request.requestedGlobalBounds, request.outputBounds),
            };
        }
        for (size_t i = 0U; i < kMaxSavedPlacements; ++i) {
            if ((m_saved[i].active) && (m_saved[i].appKey == request.appKey)) {
                ++m_restoredCount;
                return ResolvedPlacement {
                    PlacementOutcome::RestoredSaved,
                    m_saved[i].workspaceId,
                    clampToOutput(m_saved[i].bounds, request.outputBounds),
                };
            }
        }
        return ResolvedPlacement {
            PlacementOutcome::DefaultCentred,
            1U,
            centreInsideOutput(request.preferredWidthPx, request.preferredHeightPx, request.outputBounds),
        };
    }

    /// @brief Return cumulative count of denied unprivileged global placement attempts.
    /// @return Denied global request counter.
    [[nodiscard]] constexpr uint64_t deniedGlobalRequests() const noexcept
    {
        return m_deniedGlobalRequests;
    }

    /// @brief Return cumulative count of restored saved placements.
    /// @return Restored placement counter.
    [[nodiscard]] constexpr uint64_t restoredCount() const noexcept
    {
        return m_restoredCount;
    }

    /// @brief Return active count of saved deterministic placements.
    /// @return Saved entry count bounded by `kMaxSavedPlacements`.
    [[nodiscard]] constexpr uint32_t savedCount() const noexcept
    {
        return m_savedCount;
    }

private:
    /// @brief Validate non-empty rectangle extents and signed `32`-bit right/bottom edges.
    /// @param rect Candidate rectangle to check.
    /// @return True when dimensions fit `kMaxDimensionPx` and edges fit in `int32_t`.
    [[nodiscard]] static constexpr bool isValidRect(const proto::PixelRect32& rect) noexcept
    {
        const bool dimsOk = (rect.width > 0U) && (rect.height > 0U) && (rect.width <= proto::kMaxDimensionPx)
            && (rect.height <= proto::kMaxDimensionPx);
        const int64_t edge = 2147483647LL;
        const bool edgeOk  = ((static_cast<int64_t>(rect.x) + static_cast<int64_t>(rect.width)) <= edge)
            && ((static_cast<int64_t>(rect.y) + static_cast<int64_t>(rect.height)) <= edge);
        return dimsOk && edgeOk;
    }

    /// @brief Clamp `rect` strictly inside `output`.
    /// @param rect Candidate window rectangle.
    /// @param output Target output rectangle.
    /// @return Clamped rectangle fitting inside `output`.
    [[nodiscard]] static constexpr proto::PixelRect32 clampToOutput(
        const proto::PixelRect32& rect, const proto::PixelRect32& output) noexcept
    {
        const uint32_t w   = (rect.width <= output.width) ? rect.width : output.width;
        const uint32_t h   = (rect.height <= output.height) ? rect.height : output.height;
        const int64_t minX = static_cast<int64_t>(output.x);
        const int64_t minY = static_cast<int64_t>(output.y);
        const int64_t maxX = minX + static_cast<int64_t>(output.width - w);
        const int64_t maxY = minY + static_cast<int64_t>(output.height - h);
        int64_t x          = static_cast<int64_t>(rect.x);
        int64_t y          = static_cast<int64_t>(rect.y);
        if (x < minX) {
            x = minX;
        } else if (x > maxX) {
            x = maxX;
        } else {
            static_cast<void>(x);
        }
        if (y < minY) {
            y = minY;
        } else if (y > maxY) {
            y = maxY;
        } else {
            static_cast<void>(y);
        }
        return proto::PixelRect32 { static_cast<int32_t>(x), static_cast<int32_t>(y), w, h };
    }

    /// @brief Centre preferred dimensions deterministically inside `output`.
    /// @param prefW Preferred width in pixels.
    /// @param prefH Preferred height in pixels.
    /// @param output Target output rectangle.
    /// @return Centred rectangle clamped inside `output`.
    [[nodiscard]] static constexpr proto::PixelRect32 centreInsideOutput(
        uint32_t prefW, uint32_t prefH, const proto::PixelRect32& output) noexcept
    {
        const uint32_t w = (prefW <= output.width) ? prefW : output.width;
        const uint32_t h = (prefH <= output.height) ? prefH : output.height;
        const int64_t x  = static_cast<int64_t>(output.x) + static_cast<int64_t>((output.width - w) / 2U);
        const int64_t y  = static_cast<int64_t>(output.y) + static_cast<int64_t>((output.height - h) / 2U);
        return proto::PixelRect32 { static_cast<int32_t>(x), static_cast<int32_t>(y), w, h };
    }

    /// @brief Fixed table storing saved deterministic placements.
    std::array<SavedPlacement, kMaxSavedPlacements> m_saved { };
    /// @brief Active saved entry count.
    uint32_t m_savedCount { 0U };
    /// @brief Cumulative denied unprivileged global requests.
    uint64_t m_deniedGlobalRequests { 0ULL };
    /// @brief Cumulative restored saved placements.
    uint64_t m_restoredCount { 0ULL };
};

/// @brief Delegate one placement resolution call to `policy`.
/// @param policy Active placement policy instance.
/// @param request Caller privilege, dimensions, and optional global coords.
/// @return Resolved placement record and status code.
/// @satisfies REQ-DS-007-03
[[nodiscard]] constexpr ResolvedPlacement resolveInitialGeometry(
    PlacementPolicy& policy, const PlacementRequest& request) noexcept
{
    return policy.resolveInitialGeometry(request);
}

} // namespace dreadnought::wm
