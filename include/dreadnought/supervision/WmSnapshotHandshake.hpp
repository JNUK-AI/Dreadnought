#pragma once

#include "dreadnought/proto/OutputGeometryWire.hpp"
#include "dreadnought/supervision/SessionSurvivalTable.hpp"
#include "dreadnought/wm/OutputLayoutGraph.hpp"
#include "dreadnought/wm/WmSessionAuthority.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

/// @brief Badge-authenticated service supervision, session survival, snapshots, and calibration retention.
namespace dreadnought::supervision {

/// @brief State machine phase governing replacement window manager snapshot handshakes.
/// @satisfies REQ-DS-008-04
enum class HandshakePhase : uint8_t {
    /// @brief No sealed snapshot awaits replacement adoption.
    Idle = 0U,
    /// @brief Atomic snapshot sealed and awaiting authenticated adoption commit.
    SnapshotSealed = 1U,
    /// @brief Replacement window manager adopted the active sealed snapshot.
    Adopted = 2U,
};

/// @brief Compact surface summary transferred inside an atomic replacement snapshot.
/// @satisfies REQ-DS-008-04
struct SnapshotSurfaceEntry {
    /// @brief Non-zero client surface identifier.
    uint32_t surfaceId { 0U };
    /// @brief Output identifier presenting this surface.
    uint32_t outputId { 0U };
    /// @brief Workspace identifier owning this surface.
    uint32_t workspaceId { 1U };
    /// @brief Last-latched logical window bounds.
    proto::PixelRect32 latchedBounds { };
    /// @brief Last-latched configure serial paired with `latchedBounds`.
    uint64_t latchedSerial { 0ULL };
};

/// @brief Atomic topology and surface inventory sealed for replacement `WM` adoption.
/// @satisfies REQ-DS-008-04
struct SessionSnapshot {
    /// @brief Strictly increasing snapshot version identifying this handoff.
    uint64_t snapshotVersion { 0ULL };
    /// @brief Session capability generation tag held by the authenticated `WM`.
    uint64_t sessionGeneration { 0ULL };
    /// @brief Active monitor placements copied atomically from `OutputLayoutGraph`.
    std::array<wm::OutputPlacement, wm::kMaxLayoutOutputs> outputs { };
    /// @brief Valid monitor count in `outputs`.
    size_t outputCount { 0U };
    /// @brief Active surviving surface summaries copied from `SessionSurvivalTable`.
    std::array<SnapshotSurfaceEntry, kMaxSurvivingSurfaces> surfaces { };
    /// @brief Valid surface count in `surfaces`.
    size_t surfaceCount { 0U };
    /// @brief Current valid focused surface identifier, or `0`.
    uint32_t focusedSurfaceId { 0U };
    /// @brief True once the complete snapshot sealed atomically.
    bool sealed { false };
};

/// @brief Caller credentials and focus context supplied when sealing a snapshot.
/// @satisfies REQ-DS-008-04
struct SnapshotAuthContext {
    /// @brief Authenticated badge identifier of the replacement window manager.
    uint64_t callerBadge { 0ULL };
    /// @brief Active capability generation tag of the attached session.
    uint64_t sessionGeneration { 0ULL };
    /// @brief Currently valid focused surface identifier to convey.
    uint32_t focusedSurfaceId { 0U };
};

/// @brief Read-only pointers bundling live topology and surface state for snapshot capture.
/// @satisfies REQ-DS-008-04
struct SnapshotWorldView {
    /// @brief Non-null pointer to the active contiguous monitor layout graph.
    const wm::OutputLayoutGraph* layoutGraph { nullptr };
    /// @brief Non-null pointer to the live client session survival table.
    const SessionSurvivalTable* survivalTable { nullptr };
};

/// @brief Coordinator sealing and committing atomic snapshots for replacement `WM` sessions.
/// @satisfies REQ-DS-008-04
class WmSnapshotHandshake final {
public:
    /// @brief Seal one atomic topology and surface snapshot for an authenticated `WM`.
    /// @param authority Active window manager session authority.
    /// @param auth Caller badge, generation tag, and current focus identifier.
    /// @param worldView Non-null pointers to live layout graph and survival table.
    /// @param outSnapshot Destination sealed snapshot written atomically on success.
    /// @return True when authentication succeeded and the full snapshot sealed.
    [[nodiscard]] constexpr bool beginSnapshot(const wm::WmSessionAuthority& authority, const SnapshotAuthContext& auth,
        const SnapshotWorldView& worldView, SessionSnapshot& outSnapshot) noexcept
    {
        outSnapshot = SessionSnapshot { };
        if ((!authority.isAuthorisedSession(auth.callerBadge, auth.sessionGeneration))
            || (worldView.layoutGraph == nullptr) || (worldView.survivalTable == nullptr)) {
            ++m_rejectedCount;
            return false;
        }
        ++m_pendingVersion;
        outSnapshot.snapshotVersion   = m_pendingVersion;
        outSnapshot.sessionGeneration = auth.sessionGeneration;
        outSnapshot.focusedSurfaceId  = auth.focusedSurfaceId;
        copyWorldEntries(*worldView.layoutGraph, *worldView.survivalTable, outSnapshot);
        outSnapshot.sealed  = true;
        m_pendingGeneration = auth.sessionGeneration;
        m_phase             = HandshakePhase::SnapshotSealed;
        return true;
    }

    /// @brief Commit adoption of the active sealed snapshot by the authenticated `WM`.
    /// @param authority Active window manager session authority.
    /// @param callerBadge Authenticated badge identifier of the adopting `WM`.
    /// @param sessionGeneration Active capability generation tag.
    /// @param snapshotVersion Sealed snapshot version echoed by the adopting `WM`.
    /// @return True when session, generation, and sealed version all match.
    [[nodiscard]] constexpr bool commitAdoption(const wm::WmSessionAuthority& authority, uint64_t callerBadge,
        uint64_t sessionGeneration, uint64_t snapshotVersion) noexcept
    {
        const bool authOk  = authority.isAuthorisedSession(callerBadge, sessionGeneration);
        const bool stateOk = (m_phase == HandshakePhase::SnapshotSealed) && (sessionGeneration == m_pendingGeneration)
            && (snapshotVersion == m_pendingVersion) && (snapshotVersion > m_adoptedVersion);
        if ((!authOk) || (!stateOk)) {
            ++m_rejectedCount;
            return false;
        }
        m_adoptedVersion = snapshotVersion;
        m_phase          = HandshakePhase::Adopted;
        ++m_adoptionCount;
        return true;
    }

    /// @brief Reset handshake phase back to `Idle` when the active `WM` disconnects.
    constexpr void resetOnWmDisconnect() noexcept
    {
        m_phase             = HandshakePhase::Idle;
        m_pendingGeneration = 0ULL;
    }

    /// @brief Return current handshake lifecycle phase.
    /// @return Current `HandshakePhase` value.
    [[nodiscard]] constexpr HandshakePhase phase() const noexcept
    {
        return m_phase;
    }

    /// @brief Return latest adopted snapshot version watermark.
    /// @return Adopted version counter, or zero before first adoption.
    [[nodiscard]] constexpr uint64_t adoptedVersion() const noexcept
    {
        return m_adoptedVersion;
    }

    /// @brief Return cumulative count of successful snapshot adoptions.
    /// @return Adoption counter.
    [[nodiscard]] constexpr uint64_t adoptionCount() const noexcept
    {
        return m_adoptionCount;
    }

    /// @brief Return cumulative count of rejected snapshot or adoption requests.
    /// @return Rejected operation counter.
    [[nodiscard]] constexpr uint64_t rejectedCount() const noexcept
    {
        return m_rejectedCount;
    }

private:
    /// @brief Copy all active monitor placements and surviving surface entries into `snapshot`.
    /// @param layoutGraph Active contiguous monitor layout graph.
    /// @param survivalTable Live client session survival table.
    /// @param snapshot Destination snapshot being sealed.
    static constexpr void copyWorldEntries(const wm::OutputLayoutGraph& layoutGraph,
        const SessionSurvivalTable& survivalTable, SessionSnapshot& snapshot) noexcept
    {
        const size_t outCount = layoutGraph.outputCount();
        for (size_t i = 0U; i < outCount; ++i) {
            wm::OutputPlacement placement { };
            if (layoutGraph.outputAt(i, placement)) {
                snapshot.outputs[snapshot.outputCount] = placement;
                ++snapshot.outputCount;
            }
        }
        const size_t surfCount = survivalTable.activeCount();
        for (size_t i = 0U; i < surfCount; ++i) {
            SurvivingSurfaceRecord record { };
            if (survivalTable.recordAt(i, record)) {
                snapshot.surfaces[snapshot.surfaceCount] = SnapshotSurfaceEntry {
                    record.surfaceId,
                    record.outputId,
                    record.workspaceId,
                    record.lastLatchedBounds,
                    record.lastLatchedSerial,
                };
                ++snapshot.surfaceCount;
            }
        }
    }

    /// @brief Current handshake lifecycle state.
    HandshakePhase m_phase { HandshakePhase::Idle };
    /// @brief Highest sealed snapshot version allocated so far.
    uint64_t m_pendingVersion { 0ULL };
    /// @brief Session generation bound to the active sealed snapshot.
    uint64_t m_pendingGeneration { 0ULL };
    /// @brief Highest snapshot version adopted cleanly.
    uint64_t m_adoptedVersion { 0ULL };
    /// @brief Cumulative count of successful adoption commits.
    uint64_t m_adoptionCount { 0ULL };
    /// @brief Cumulative count of rejected handshake operations.
    uint64_t m_rejectedCount { 0ULL };
};

/// @brief Delegate atomic snapshot sealing to `handshake`.
/// @param handshake Active snapshot handshake coordinator.
/// @param authority Active window manager session authority.
/// @param auth Caller badge, generation tag, and current focus identifier.
/// @param worldView Non-null pointers to live layout graph and survival table.
/// @param outSnapshot Destination sealed snapshot written atomically on success.
/// @return True when authentication succeeded and the full snapshot sealed.
/// @satisfies REQ-DS-008-04
[[nodiscard]] constexpr bool beginSnapshot(WmSnapshotHandshake& handshake, const wm::WmSessionAuthority& authority,
    const SnapshotAuthContext& auth, const SnapshotWorldView& worldView, SessionSnapshot& outSnapshot) noexcept
{
    return handshake.beginSnapshot(authority, auth, worldView, outSnapshot);
}

/// @brief Delegate replacement snapshot adoption commit to `handshake`.
/// @param handshake Active snapshot handshake coordinator.
/// @param authority Active window manager session authority.
/// @param callerBadge Authenticated badge identifier of the adopting `WM`.
/// @param sessionGeneration Active capability generation tag.
/// @param snapshotVersion Sealed snapshot version echoed by the adopting `WM`.
/// @return True when session, generation, and sealed version all match.
/// @satisfies REQ-DS-008-04
[[nodiscard]] constexpr bool commitAdoption(WmSnapshotHandshake& handshake, const wm::WmSessionAuthority& authority,
    uint64_t callerBadge, uint64_t sessionGeneration, uint64_t snapshotVersion) noexcept
{
    return handshake.commitAdoption(authority, callerBadge, sessionGeneration, snapshotVersion);
}

} // namespace dreadnought::supervision
