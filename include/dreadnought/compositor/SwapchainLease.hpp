#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

/// @brief Tear-free swapchain leases, off-screen composition, `VBlank` flips, and multi-output clipping.
namespace dreadnought::compositor {

/// @brief Maximum swapchain buffers tracked concurrently by `SwapchainLeaseTable`.
/// @satisfies REQ-DS-005-01
inline constexpr size_t kMaxSwapchainBuffers = 32U;

/// @brief Exclusive ownership state for one swapchain pixel buffer.
/// @satisfies REQ-DS-005-01
enum class LeaseState : uint8_t {
    /// @brief Buffer slot holds no registered swapchain entry.
    Unregistered = 0U,
    /// @brief Client owns write access before frame submission.
    ClientWritable = 1U,
    /// @brief Compositor holds read-only lock during blending and calibration.
    CompositorLocked = 2U,
    /// @brief Scanout hardware reads this buffer until `VBlank` retirement.
    ScanoutLocked = 3U,
};

/// @brief Outcome returned by swapchain lease queries and transitions.
/// @satisfies REQ-DS-005-01
enum class LeaseResult : uint8_t {
    /// @brief Requested lease transition succeeded cleanly.
    Ok = 0U,
    /// @brief Buffer identifier was zero or unregistered.
    InvalidBuffer = 1U,
    /// @brief Submission rejected because compositor holds an active lock.
    LockedForComposition = 2U,
    /// @brief Submission rejected because scanout holds an active lock.
    LockedForScanout = 3U,
    /// @brief Transition violated the swapchain lease state machine.
    InvalidTransition = 4U,
    /// @brief Swapchain lease table reached `kMaxSwapchainBuffers`.
    CapacityExhausted = 5U,
};

/// @brief Lease record tracking one registered swapchain buffer.
/// @satisfies REQ-DS-005-01
struct BufferLeaseEntry {
    /// @brief Non-zero swapchain buffer identifier.
    uint32_t bufferId { 0U };
    /// @brief Active exclusive lease state for this buffer.
    LeaseState state { LeaseState::Unregistered };
    /// @brief Monotonic frame sequence bound to the active lease.
    uint64_t frameSequence { 0ULL };
    /// @brief Last `VBlank` sequence that retired this buffer.
    uint64_t lastRetiredVBlank { 0ULL };
    /// @brief True when this table slot contains a live registration.
    bool active { false };
};

/// @brief Table enforcing exclusive buffer leasing across client, compositor, and scanout.
/// @satisfies REQ-DS-005-01
class SwapchainLeaseTable final {
public:
    /// @brief Register one swapchain buffer initially writable by its client.
    /// @param bufferId Non-zero buffer identifier to register.
    /// @return `LeaseResult::Ok` on success, or an explicit rejection code.
    [[nodiscard]] constexpr LeaseResult registerBuffer(uint32_t bufferId) noexcept
    {
        if (bufferId == 0U) {
            return LeaseResult::InvalidBuffer;
        }
        size_t freeSlot = kMaxSwapchainBuffers;
        for (size_t i = 0U; i < kMaxSwapchainBuffers; ++i) {
            if ((m_entries[i].active) && (m_entries[i].bufferId == bufferId)) {
                return LeaseResult::InvalidTransition;
            }
            if ((!m_entries[i].active) && (freeSlot == kMaxSwapchainBuffers)) {
                freeSlot = i;
            }
        }
        if (freeSlot == kMaxSwapchainBuffers) {
            return LeaseResult::CapacityExhausted;
        }
        m_entries[freeSlot] = BufferLeaseEntry { bufferId, LeaseState::ClientWritable, 0ULL, 0ULL, true };
        ++m_activeBufferCount;
        return LeaseResult::Ok;
    }

    /// @brief Remove one idle client-writable buffer registration from the table.
    /// @param bufferId Non-zero buffer identifier to remove.
    /// @return `LeaseResult::Ok` when idle and removed, or a lock rejection code.
    [[nodiscard]] constexpr LeaseResult unregisterBuffer(uint32_t bufferId) noexcept
    {
        const size_t idx = findSlot(bufferId);
        if (idx == kMaxSwapchainBuffers) {
            return LeaseResult::InvalidBuffer;
        }
        if (m_entries[idx].state == LeaseState::CompositorLocked) {
            ++m_rejectedSubmissions;
            return LeaseResult::LockedForComposition;
        } else if (m_entries[idx].state == LeaseState::ScanoutLocked) {
            ++m_rejectedSubmissions;
            return LeaseResult::LockedForScanout;
        } else {
            m_entries[idx] = BufferLeaseEntry { };
            --m_activeBufferCount;
            return LeaseResult::Ok;
        }
    }

    /// @brief Lock a client-writable buffer for off-screen composition and calibration.
    /// @param bufferId Non-zero registered buffer identifier.
    /// @param frameSequence Non-zero frame sequence assigned to this lease.
    /// @return `LeaseResult::Ok` when locked, or a rejection when already in use.
    [[nodiscard]] constexpr LeaseResult acquireForComposite(uint32_t bufferId, uint64_t frameSequence) noexcept
    {
        const size_t idx = findSlot(bufferId);
        if ((idx == kMaxSwapchainBuffers) || (frameSequence == 0ULL)) {
            return LeaseResult::InvalidBuffer;
        }
        if (m_entries[idx].state == LeaseState::CompositorLocked) {
            ++m_rejectedSubmissions;
            return LeaseResult::LockedForComposition;
        } else if (m_entries[idx].state == LeaseState::ScanoutLocked) {
            ++m_rejectedSubmissions;
            return LeaseResult::LockedForScanout;
        } else if (m_entries[idx].state == LeaseState::ClientWritable) {
            m_entries[idx].state         = LeaseState::CompositorLocked;
            m_entries[idx].frameSequence = frameSequence;
            return LeaseResult::Ok;
        } else {
            return LeaseResult::InvalidTransition;
        }
    }

    /// @brief Promote a compositor-locked buffer to active scanout at `VBlank`.
    /// @param bufferId Non-zero registered buffer identifier.
    /// @return `LeaseResult::Ok` when promoted to `ScanoutLocked`.
    [[nodiscard]] constexpr LeaseResult promoteToScanout(uint32_t bufferId) noexcept
    {
        const size_t idx = findSlot(bufferId);
        if (idx == kMaxSwapchainBuffers) {
            return LeaseResult::InvalidBuffer;
        }
        if (m_entries[idx].state != LeaseState::CompositorLocked) {
            return LeaseResult::InvalidTransition;
        }
        m_entries[idx].state = LeaseState::ScanoutLocked;
        return LeaseResult::Ok;
    }

    /// @brief Release a scanout-locked buffer back to client control after `VBlank`.
    /// @param bufferId Non-zero registered buffer identifier.
    /// @param vblankSequence Non-zero vertical-blanking sequence retiring this buffer.
    /// @return `LeaseResult::Ok` when returned to `ClientWritable`.
    [[nodiscard]] constexpr LeaseResult retireOnVBlank(uint32_t bufferId, uint64_t vblankSequence) noexcept
    {
        const size_t idx = findSlot(bufferId);
        if ((idx == kMaxSwapchainBuffers) || (vblankSequence == 0ULL)) {
            return LeaseResult::InvalidBuffer;
        }
        if (m_entries[idx].state != LeaseState::ScanoutLocked) {
            return LeaseResult::InvalidTransition;
        }
        m_entries[idx].state             = LeaseState::ClientWritable;
        m_entries[idx].frameSequence     = 0ULL;
        m_entries[idx].lastRetiredVBlank = vblankSequence;
        ++m_retiredCount;
        return LeaseResult::Ok;
    }

    /// @brief Release a compositor-locked buffer back to client control on fault recovery.
    /// @param bufferId Non-zero registered buffer identifier.
    /// @return `LeaseResult::Ok` when rolled back to `ClientWritable`.
    [[nodiscard]] constexpr LeaseResult abortCompositeLease(uint32_t bufferId) noexcept
    {
        const size_t idx = findSlot(bufferId);
        if (idx == kMaxSwapchainBuffers) {
            return LeaseResult::InvalidBuffer;
        }
        if (m_entries[idx].state != LeaseState::CompositorLocked) {
            return LeaseResult::InvalidTransition;
        }
        m_entries[idx].state         = LeaseState::ClientWritable;
        m_entries[idx].frameSequence = 0ULL;
        return LeaseResult::Ok;
    }

    /// @brief Query the active lease state for one buffer identifier.
    /// @param bufferId Candidate buffer identifier to inspect.
    /// @return Current `LeaseState`, or `Unregistered` when absent.
    [[nodiscard]] constexpr LeaseState queryState(uint32_t bufferId) const noexcept
    {
        const size_t idx = findSlot(bufferId);
        if (idx == kMaxSwapchainBuffers) {
            return LeaseState::Unregistered;
        }
        return m_entries[idx].state;
    }

    /// @brief Return count of active registered swapchain buffers.
    /// @return Registered buffer count bounded by `kMaxSwapchainBuffers`.
    [[nodiscard]] constexpr uint32_t activeBufferCount() const noexcept
    {
        return m_activeBufferCount;
    }

    /// @brief Return cumulative count of rejected locked-buffer submissions.
    /// @return Total denied overwrite or duplicate-submit attempts.
    [[nodiscard]] constexpr uint64_t rejectedSubmissions() const noexcept
    {
        return m_rejectedSubmissions;
    }

    /// @brief Return cumulative count of `VBlank` buffer retirements.
    /// @return Total completed scanout-to-client transitions.
    [[nodiscard]] constexpr uint64_t retiredCount() const noexcept
    {
        return m_retiredCount;
    }

private:
    /// @brief Return slot index for `bufferId`, or `kMaxSwapchainBuffers` when absent.
    /// @param bufferId Non-zero buffer identifier to locate.
    /// @return Table index or sentinel capacity value.
    [[nodiscard]] constexpr size_t findSlot(uint32_t bufferId) const noexcept
    {
        if (bufferId == 0U) {
            return kMaxSwapchainBuffers;
        }
        for (size_t i = 0U; i < kMaxSwapchainBuffers; ++i) {
            if ((m_entries[i].active) && (m_entries[i].bufferId == bufferId)) {
                return i;
            }
        }
        return kMaxSwapchainBuffers;
    }

    /// @brief Fixed table storing registered swapchain buffer leases.
    std::array<BufferLeaseEntry, kMaxSwapchainBuffers> m_entries { };
    /// @brief Number of live registrations inside `m_entries`.
    uint32_t m_activeBufferCount { 0U };
    /// @brief Cumulative count of rejected locked-buffer accesses.
    uint64_t m_rejectedSubmissions { 0ULL };
    /// @brief Cumulative count of buffers retired after `VBlank`.
    uint64_t m_retiredCount { 0ULL };
};

/// @brief Delegate one composition lease lock request to `table`.
/// @param table Target swapchain lease table.
/// @param bufferId Non-zero registered buffer identifier.
/// @param frameSequence Non-zero frame sequence assigned to the lease.
/// @return `LeaseResult::Ok` when locked for composition.
/// @satisfies REQ-DS-005-01
[[nodiscard]] constexpr LeaseResult acquireForComposite(
    SwapchainLeaseTable& table, uint32_t bufferId, uint64_t frameSequence) noexcept
{
    return table.acquireForComposite(bufferId, frameSequence);
}

/// @brief Delegate one scanout promotion request to `table`.
/// @param table Target swapchain lease table.
/// @param bufferId Non-zero registered buffer identifier.
/// @return `LeaseResult::Ok` when promoted to `ScanoutLocked`.
/// @satisfies REQ-DS-005-01
[[nodiscard]] constexpr LeaseResult promoteToScanout(SwapchainLeaseTable& table, uint32_t bufferId) noexcept
{
    return table.promoteToScanout(bufferId);
}

/// @brief Delegate one `VBlank` buffer retirement request to `table`.
/// @param table Target swapchain lease table.
/// @param bufferId Non-zero registered buffer identifier.
/// @param vblankSequence Non-zero vertical-blanking sequence number.
/// @return `LeaseResult::Ok` when released back to `ClientWritable`.
/// @satisfies REQ-DS-005-01
[[nodiscard]] constexpr LeaseResult retireOnVBlank(
    SwapchainLeaseTable& table, uint32_t bufferId, uint64_t vblankSequence) noexcept
{
    return table.retireOnVBlank(bufferId, vblankSequence);
}

} // namespace dreadnought::compositor
