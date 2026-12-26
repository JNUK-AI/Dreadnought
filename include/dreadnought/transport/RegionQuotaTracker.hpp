#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

/// @brief Bounded IPC framing, shared-memory transport, arenas, quotas, and tile damage.
namespace dreadnought::transport {

/// @brief Total shared-memory regions provided by the `VictoriOS` kernel pool.
/// @satisfies REQ-DS-003-06
inline constexpr uint32_t kSystemRegionPool = 64U;

/// @brief Maximum shared-memory regions allocated to the display stack.
/// @satisfies REQ-DS-003-06
inline constexpr uint32_t kMaxDisplayRegions = 48U;

/// @brief System regions reserved for `VFS`, `POSIX`, and network services.
/// @satisfies REQ-DS-003-06
inline constexpr uint32_t kReservedSystemRegions = kSystemRegionPool - kMaxDisplayRegions;

/// @brief Default per-client shared-region allocation quota.
/// @satisfies REQ-DS-003-06
inline constexpr uint32_t kDefaultClientQuota = 8U;

/// @brief Maximum concurrent clients tracked by `RegionQuotaTracker`.
/// @satisfies REQ-DS-003-06
inline constexpr size_t kMaxTrackedClients = 32U;

/// @brief Explicit quota decision returned by `RegionQuotaTracker`.
/// @satisfies REQ-DS-003-06
enum class QuotaDecision : uint8_t {
    /// @brief Allocation or update succeeded within global and per-client bounds.
    Granted = 0U,
    /// @brief Input badge, count, or quota violated domain bounds.
    InvalidArguments = 1U,
    /// @brief Request exceeded the caller per-client region quota.
    ClientQuotaExceeded = 2U,
    /// @brief Request exceeded the `48`-region global display cap.
    DisplayCapExceeded = 3U,
    /// @brief Tracked client table reached `kMaxTrackedClients`.
    ClientTableFull = 4U,
    /// @brief Release exceeded the client allocation or named an unknown client.
    UnknownAllocation = 5U,
};

/// @brief Tracker enforcing the `48`-region display cap and per-client region quotas.
/// @satisfies REQ-DS-003-06
class RegionQuotaTracker final {
public:
    /// @brief Construct an empty quota tracker.
    constexpr RegionQuotaTracker() noexcept = default;

    /// @brief Override the shared-region quota for one client badge.
    /// @param clientBadge Non-zero client badge identifier.
    /// @param quota Limit in `[1, kMaxDisplayRegions]`.
    /// @return `QuotaDecision::Granted` on success, or an explicit rejection code.
    [[nodiscard]] constexpr QuotaDecision setClientQuota(uint64_t clientBadge, uint32_t quota) noexcept
    {
        if ((clientBadge == 0ULL) || (quota == 0U) || (quota > kMaxDisplayRegions)) {
            return QuotaDecision::InvalidArguments;
        }
        size_t idx = findClientSlot(clientBadge);
        if (idx >= kMaxTrackedClients) {
            idx = allocateClientSlot(clientBadge);
            if (idx >= kMaxTrackedClients) {
                return QuotaDecision::ClientTableFull;
            }
        }
        if (quota < m_clients[idx].allocated) {
            return QuotaDecision::ClientQuotaExceeded;
        }
        m_clients[idx].quota = quota;
        return QuotaDecision::Granted;
    }

    /// @brief Reserve `count` shared-memory regions for `clientBadge`.
    /// @param clientBadge Non-zero client badge identifier.
    /// @param count Non-zero region count to allocate.
    /// @return `QuotaDecision::Granted` on success, or an explicit rejection code.
    [[nodiscard]] constexpr QuotaDecision acquireRegions(uint64_t clientBadge, uint32_t count) noexcept
    {
        if ((clientBadge == 0ULL) || (count == 0U)) {
            return QuotaDecision::InvalidArguments;
        }
        size_t idx = findClientSlot(clientBadge);
        if (idx >= kMaxTrackedClients) {
            idx = allocateClientSlot(clientBadge);
            if (idx >= kMaxTrackedClients) {
                return QuotaDecision::ClientTableFull;
            }
        }
        const uint64_t nextClient = static_cast<uint64_t>(m_clients[idx].allocated) + count;
        if (nextClient > static_cast<uint64_t>(m_clients[idx].quota)) {
            return QuotaDecision::ClientQuotaExceeded;
        }
        const uint64_t nextTotal = static_cast<uint64_t>(m_totalAllocated) + count;
        if (nextTotal > static_cast<uint64_t>(kMaxDisplayRegions)) {
            return QuotaDecision::DisplayCapExceeded;
        }
        m_clients[idx].allocated = static_cast<uint32_t>(nextClient);
        m_totalAllocated         = static_cast<uint32_t>(nextTotal);
        return QuotaDecision::Granted;
    }

    /// @brief Release `count` shared-memory regions previously reserved by `clientBadge`.
    /// @param clientBadge Non-zero client badge identifier.
    /// @param count Non-zero region count to release.
    /// @return `QuotaDecision::Granted` on success, or an explicit rejection code.
    [[nodiscard]] constexpr QuotaDecision releaseRegions(uint64_t clientBadge, uint32_t count) noexcept
    {
        if ((clientBadge == 0ULL) || (count == 0U)) {
            return QuotaDecision::InvalidArguments;
        }
        const size_t idx = findClientSlot(clientBadge);
        if ((idx >= kMaxTrackedClients) || (count > m_clients[idx].allocated)) {
            return QuotaDecision::UnknownAllocation;
        }
        m_clients[idx].allocated -= count;
        m_totalAllocated -= count;
        if ((m_clients[idx].allocated == 0U) && (m_clients[idx].quota == kDefaultClientQuota)) {
            m_clients[idx] = ClientQuotaRecord { };
        }
        return QuotaDecision::Granted;
    }

    /// @brief Return total display regions allocated across all clients.
    /// @return Allocated region count bounded by `kMaxDisplayRegions`.
    [[nodiscard]] constexpr uint32_t totalAllocated() const noexcept
    {
        return m_totalAllocated;
    }

    /// @brief Return remaining display regions available before hitting the `48`-region cap.
    /// @return Free display region count.
    [[nodiscard]] constexpr uint32_t availableDisplayRegions() const noexcept
    {
        return kMaxDisplayRegions - m_totalAllocated;
    }

    /// @brief Return allocated region count for one client badge.
    /// @param clientBadge Client badge identifier to inspect.
    /// @return Allocated region count (`0` when untracked).
    [[nodiscard]] constexpr uint32_t clientAllocated(uint64_t clientBadge) const noexcept
    {
        const size_t idx = findClientSlot(clientBadge);
        return (idx < kMaxTrackedClients) ? m_clients[idx].allocated : 0U;
    }

    /// @brief Return effective region quota for one client badge.
    /// @param clientBadge Client badge identifier to inspect.
    /// @return Configured quota or `kDefaultClientQuota` when untracked.
    [[nodiscard]] constexpr uint32_t clientQuota(uint64_t clientBadge) const noexcept
    {
        const size_t idx = findClientSlot(clientBadge);
        return (idx < kMaxTrackedClients) ? m_clients[idx].quota : kDefaultClientQuota;
    }

private:
    /// @brief Internal accounting record for one tracked client badge.
    /// @satisfies REQ-DS-003-06
    struct ClientQuotaRecord {
        /// @brief Authenticated client badge identifier.
        uint64_t badge { 0ULL };
        /// @brief Active region count charged to this client.
        uint32_t allocated { 0U };
        /// @brief Maximum regions permitted for this client.
        uint32_t quota { kDefaultClientQuota };
        /// @brief True when this slot holds an active client record.
        bool active { false };
    };

    /// @brief Locate the slot index for `clientBadge`, or `kMaxTrackedClients`.
    /// @param clientBadge Badge identifier to search.
    /// @return Slot index or `kMaxTrackedClients`.
    [[nodiscard]] constexpr size_t findClientSlot(uint64_t clientBadge) const noexcept
    {
        for (size_t i = 0U; i < kMaxTrackedClients; ++i) {
            if ((m_clients[i].active) && (m_clients[i].badge == clientBadge)) {
                return i;
            }
        }
        return kMaxTrackedClients;
    }

    /// @brief Claim the first unoccupied client slot with default quota.
    /// @param clientBadge Non-zero client badge identifier.
    /// @return Allocated slot index, or `kMaxTrackedClients` when full.
    [[nodiscard]] constexpr size_t allocateClientSlot(uint64_t clientBadge) noexcept
    {
        for (size_t i = 0U; i < kMaxTrackedClients; ++i) {
            if (!m_clients[i].active) {
                m_clients[i] = ClientQuotaRecord { clientBadge, 0U, kDefaultClientQuota, true };
                return i;
            }
        }
        return kMaxTrackedClients;
    }

    /// @brief Fixed table tracking per-client region quotas and usage.
    std::array<ClientQuotaRecord, kMaxTrackedClients> m_clients { };
    /// @brief Aggregate allocated display regions across all tracked clients.
    uint32_t m_totalAllocated { 0U };
};

} // namespace dreadnought::transport
