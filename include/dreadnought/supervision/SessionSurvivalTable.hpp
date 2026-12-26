#pragma once

#include "dreadnought/isolation/CapabilityDescriptor.hpp"
#include "dreadnought/isolation/SurfaceRegistry.hpp"
#include "dreadnought/proto/OutputGeometryWire.hpp"
#include "dreadnought/wm/WmSessionAuthority.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

/// @brief Badge-authenticated service supervision, session survival, snapshots, and calibration retention.
namespace dreadnought::supervision {

/// @brief Maximum client surfaces preserved across window manager disconnects.
/// @satisfies REQ-DS-008-02
inline constexpr size_t kMaxSurvivingSurfaces = isolation::kMaxSurfaces;

/// @brief Client surface state retained across window manager restarts.
/// @satisfies REQ-DS-008-02
struct SurvivingSurfaceRecord {
    /// @brief Non-zero stable client surface identifier.
    uint32_t surfaceId { 0U };
    /// @brief Valid client capability descriptor referencing this surface.
    isolation::CapabilityDescriptor capability { };
    /// @brief Backing shared-memory region identifier.
    uint32_t sharedRegionId { 0U };
    /// @brief Active front swapchain buffer identifier.
    uint32_t frontBufferId { 0U };
    /// @brief Last-latched logical rectangle preserved during restarts.
    proto::PixelRect32 lastLatchedBounds { };
    /// @brief Last-latched configure serial paired with `lastLatchedBounds`.
    uint64_t lastLatchedSerial { 0ULL };
    /// @brief Output identifier currently presenting this surface.
    uint32_t outputId { 0U };
    /// @brief Workspace identifier owning this surface.
    uint32_t workspaceId { 1U };
    /// @brief True after surviving at least one window manager disconnect.
    bool survivedWmExit { false };
    /// @brief True when this slot tracks an active live client surface.
    bool active { false };
};

/// @brief Summary emitted when preserving client state after a window manager exit.
/// @satisfies REQ-DS-008-02
struct WmDisconnectSummary {
    /// @brief Count of active client surfaces preserved untouched.
    uint32_t preservedSurfaceCount { 0U };
    /// @brief Monotonic window manager disconnect epoch counter.
    uint64_t disconnectEpoch { 0ULL };
    /// @brief True when an attached window manager session detached cleanly.
    bool wmDetachedCleanly { false };
};

/// @brief Table preserving client capabilities, buffers, and geometry on `WM` exit.
/// @satisfies REQ-DS-008-02
class SessionSurvivalTable final {
public:
    /// @brief Insert or update one live client surface survival record.
    /// @param record Valid surface identifier, capability, region, buffer, and bounds.
    /// @return True when stored within `kMaxSurvivingSurfaces`.
    [[nodiscard]] constexpr bool recordClientSurface(const SurvivingSurfaceRecord& record) noexcept
    {
        if (!isRecordValid(record)) {
            return false;
        }
        for (size_t i = 0U; i < m_count; ++i) {
            if (m_records[i].surfaceId == record.surfaceId) {
                if (m_records[i].capability.ownerBadge != record.capability.ownerBadge) {
                    return false;
                }
                m_records[i]        = record;
                m_records[i].active = true;
                return true;
            }
        }
        if (m_count >= kMaxSurvivingSurfaces) {
            return false;
        }
        m_records[m_count]        = record;
        m_records[m_count].active = true;
        ++m_count;
        return true;
    }

    /// @brief Update the last-latched geometry and front buffer of an active surface.
    /// @param surfaceId Non-zero target surface identifier.
    /// @param latchedSerial Non-zero configure serial committed with `bounds`.
    /// @param bounds Non-empty latched logical rectangle.
    /// @param frontBufferId Non-zero swapchain front buffer identifier.
    /// @return True when the active record updated cleanly.
    [[nodiscard]] constexpr bool updateLatchedGeometry(
        uint32_t surfaceId, uint64_t latchedSerial, const proto::PixelRect32& bounds, uint32_t frontBufferId) noexcept
    {
        if ((surfaceId == 0U) || (latchedSerial == 0ULL) || (frontBufferId == 0U) || (bounds.width == 0U)
            || (bounds.height == 0U)) {
            return false;
        }
        for (size_t i = 0U; i < m_count; ++i) {
            if (m_records[i].surfaceId == surfaceId) {
                m_records[i].lastLatchedSerial = latchedSerial;
                m_records[i].lastLatchedBounds = bounds;
                m_records[i].frontBufferId     = frontBufferId;
                return true;
            }
        }
        return false;
    }

    /// @brief Remove one destroyed client surface while compacting active entries.
    /// @param surfaceId Non-zero target surface identifier.
    /// @return True when found and removed.
    [[nodiscard]] constexpr bool removeClientSurface(uint32_t surfaceId) noexcept
    {
        size_t found = kMaxSurvivingSurfaces;
        for (size_t i = 0U; i < m_count; ++i) {
            if (m_records[i].surfaceId == surfaceId) {
                found = i;
                break;
            }
        }
        if (found == kMaxSurvivingSurfaces) {
            return false;
        }
        for (size_t i = found; (i + 1U) < m_count; ++i) {
            m_records[i] = m_records[i + 1U];
        }
        --m_count;
        m_records[m_count] = SurvivingSurfaceRecord { };
        return true;
    }

    /// @brief Detach an exited window manager while preserving all active client state.
    /// @param authority Active window manager session authority.
    /// @return Summary recording detached state, disconnect epoch, and preserved count.
    [[nodiscard]] constexpr WmDisconnectSummary preserveOnWmDisconnect(wm::WmSessionAuthority& authority) noexcept
    {
        const bool detached = authority.forceDisconnectOnExit();
        if (detached) {
            ++m_disconnectEpoch;
        }
        for (size_t i = 0U; i < m_count; ++i) {
            m_records[i].survivedWmExit = true;
        }
        return WmDisconnectSummary { static_cast<uint32_t>(m_count), m_disconnectEpoch, detached };
    }

    /// @brief Look up one live surface survival record by identifier.
    /// @param surfaceId Non-zero target surface identifier.
    /// @param outRecord Destination record written on success.
    /// @return True when `surfaceId` exists inside the active table.
    [[nodiscard]] constexpr bool findSurface(uint32_t surfaceId, SurvivingSurfaceRecord& outRecord) const noexcept
    {
        for (size_t i = 0U; i < m_count; ++i) {
            if (m_records[i].surfaceId == surfaceId) {
                outRecord = m_records[i];
                return true;
            }
        }
        outRecord = SurvivingSurfaceRecord { };
        return false;
    }

    /// @brief Read one active survival record by compact index.
    /// @param index Zero-based index below `activeCount()`.
    /// @param outRecord Destination record written on success.
    /// @return True when `index` refers to an active entry.
    [[nodiscard]] constexpr bool recordAt(size_t index, SurvivingSurfaceRecord& outRecord) const noexcept
    {
        if (index >= m_count) {
            outRecord = SurvivingSurfaceRecord { };
            return false;
        }
        outRecord = m_records[index];
        return true;
    }

    /// @brief Return count of active preserved client surfaces.
    /// @return Active surface count bounded by `kMaxSurvivingSurfaces`.
    [[nodiscard]] constexpr size_t activeCount() const noexcept
    {
        return m_count;
    }

    /// @brief Return cumulative count of window manager disconnect epochs observed.
    /// @return Disconnect epoch counter.
    [[nodiscard]] constexpr uint64_t disconnectEpoch() const noexcept
    {
        return m_disconnectEpoch;
    }

private:
    /// @brief Validate identifiers, capability integrity, and non-empty bounds.
    /// @param record Candidate survival entry to check.
    /// @return True when all required identifiers and geometry fields are valid.
    [[nodiscard]] static constexpr bool isRecordValid(const SurvivingSurfaceRecord& record) noexcept
    {
        const bool idsOk = (record.surfaceId != 0U) && (record.sharedRegionId != 0U) && (record.frontBufferId != 0U)
            && (record.outputId != 0U);
        const bool geomOk = (record.lastLatchedBounds.width > 0U) && (record.lastLatchedBounds.height > 0U);
        const bool capOk
            = isolation::validateDescriptor(record.capability, record.capability.ownerBadge, isolation::kRightRead);
        return idsOk && geomOk && capOk;
    }

    /// @brief Compact fixed array storing live client surface records.
    std::array<SurvivingSurfaceRecord, kMaxSurvivingSurfaces> m_records { };
    /// @brief Number of populated entries in `m_records`.
    size_t m_count { 0U };
    /// @brief Monotonic counter incremented on every `preserveOnWmDisconnect`.
    uint64_t m_disconnectEpoch { 0ULL };
};

/// @brief Delegate window manager disconnect preservation to `table`.
/// @param table Active client session survival table.
/// @param authority Active window manager session authority.
/// @return Summary recording preserved surface count and disconnect epoch.
/// @satisfies REQ-DS-008-02
[[nodiscard]] constexpr WmDisconnectSummary preserveOnWmDisconnect(
    SessionSurvivalTable& table, wm::WmSessionAuthority& authority) noexcept
{
    return table.preserveOnWmDisconnect(authority);
}

} // namespace dreadnought::supervision
