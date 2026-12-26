#pragma once

#include "dreadnought/compositor/BackbufferCompositor.hpp"
#include "dreadnought/compositor/SwapchainLease.hpp"
#include "dreadnought/driver/ScanoutBackend.hpp"

#include <cstddef>
#include <cstdint>
#include <span>

/// @brief Tear-free swapchain leases, off-screen composition, `VBlank` flips, and multi-output clipping.
namespace dreadnought::compositor {

/// @brief Flip scheduling discipline accepted by `VBlankScheduler`.
/// @satisfies REQ-DS-005-03
enum class FlipScheduleMode : uint8_t {
    /// @brief Commit strictly at the next vertical-blanking boundary.
    VBlankSynchronised = 0U,
    /// @brief Forbidden asynchronous tearing mode rejected fail closed.
    AsyncImmediateForbidden = 1U,
};

/// @brief Outcome returned when staging or committing a backbuffer flip.
/// @satisfies REQ-DS-005-03
enum class FlipScheduleStatus : uint8_t {
    /// @brief Flip staged or committed cleanly at `VBlank`.
    Ok = 0U,
    /// @brief Asynchronous tearing flip request rejected.
    AsyncTearingRejected = 1U,
    /// @brief Backbuffer missed off-screen staging or post-compositing calibration.
    FrameNotCalibrated = 2U,
    /// @brief Buffer lease state or `VBlank` sequence failed validation.
    InvalidBufferOrBackend = 3U,
    /// @brief No staged flip waited for presentation on this `VBlank` tick.
    NoPendingFlip = 4U,
    /// @brief Underlying scanout backend rejected presentation.
    BackendFault = 5U,
};

/// @brief Pending presentation ticket armed for the next vertical-blanking tick.
/// @satisfies REQ-DS-005-03
struct CommitTicket {
    /// @brief Swapchain buffer identifier staged for presentation.
    uint32_t bufferId { 0U };
    /// @brief Monotonic frame sequence associated with this flip.
    uint64_t frameSequence { 0ULL };
    /// @brief Byte view spanning the completed off-screen backbuffer.
    std::span<const uint8_t> frameBytes { };
    /// @brief True when this ticket awaits the next `VBlank` boundary.
    bool armed { false };
};

/// @brief Request descriptor passed to `VBlankScheduler::scheduleFlip`.
/// @satisfies REQ-DS-005-03
struct FlipRequest {
    /// @brief Summary emitted by `BackbufferCompositor::compositeDirtyTiles`.
    CompositedFrame frame { };
    /// @brief Read-only byte span spanning the completed backbuffer frame.
    std::span<const uint8_t> frameBytes { };
    /// @brief Requested flip discipline (`VBlankSynchronised` required).
    FlipScheduleMode mode { FlipScheduleMode::VBlankSynchronised };
};

/// @brief Scheduler committing completed backbuffers strictly at vertical blanking.
/// @satisfies REQ-DS-005-03
class VBlankScheduler final {
public:
    /// @brief Arm one calibrated, compositor-locked backbuffer for the next `VBlank`.
    /// @param leases Active swapchain lease table guarding buffer exclusivity.
    /// @param request Completed frame metadata, bytes, and requested flip mode.
    /// @return `FlipScheduleStatus::Ok` when armed for the next `VBlank` tick.
    [[nodiscard]] constexpr FlipScheduleStatus scheduleFlip(
        const SwapchainLeaseTable& leases, const FlipRequest& request) noexcept
    {
        if (request.mode != FlipScheduleMode::VBlankSynchronised) {
            ++m_rejectedAsyncFlips;
            return FlipScheduleStatus::AsyncTearingRejected;
        }
        const bool ready = (request.frame.offscreenStaged) && (request.frame.calibratedBeforeScanout)
            && (request.frame.readyForVBlankFlip);
        if (!ready) {
            return FlipScheduleStatus::FrameNotCalibrated;
        }
        if ((request.frame.bufferId == 0U) || (request.frameBytes.empty())) {
            return FlipScheduleStatus::InvalidBufferOrBackend;
        }
        if (leases.queryState(request.frame.bufferId) != LeaseState::CompositorLocked) {
            return FlipScheduleStatus::InvalidBufferOrBackend;
        }
        if (m_pending.armed) {
            return FlipScheduleStatus::InvalidBufferOrBackend;
        }
        m_pending = CommitTicket {
            request.frame.bufferId,
            request.frame.frameSequence,
            request.frameBytes,
            true,
        };
        return FlipScheduleStatus::Ok;
    }

    /// @brief Commit any armed backbuffer atomically on a vertical-blanking boundary.
    /// @param vblankSequence Strictly increasing vertical-blanking sequence number.
    /// @param leases Active swapchain lease table updated on promotion and retirement.
    /// @param backend Target `ScanoutBackend` executing the synchronised flip.
    /// @return `FlipScheduleStatus::Ok` when presented, or an explicit status code.
    [[nodiscard]] FlipScheduleStatus onVBlankTick(
        uint64_t vblankSequence, SwapchainLeaseTable& leases, driver::ScanoutBackend& backend) noexcept
    {
        if (vblankSequence <= m_lastVBlankSequence) {
            return FlipScheduleStatus::InvalidBufferOrBackend;
        }
        m_lastVBlankSequence = vblankSequence;
        if (!m_pending.armed) {
            return FlipScheduleStatus::NoPendingFlip;
        }
        const CommitTicket ticket = m_pending;
        m_pending                 = CommitTicket { };
        if (leases.promoteToScanout(ticket.bufferId) != LeaseResult::Ok) {
            return FlipScheduleStatus::InvalidBufferOrBackend;
        }
        const driver::FlipResult flipRes = backend.presentBackbuffer(ticket.frameBytes);
        if (flipRes != driver::FlipResult::Ok) {
            static_cast<void>(leases.retireOnVBlank(ticket.bufferId, vblankSequence));
            return FlipScheduleStatus::BackendFault;
        }
        const uint32_t previousBuffer = m_activeScanoutBufferId;
        m_activeScanoutBufferId       = ticket.bufferId;
        if ((previousBuffer != 0U) && (previousBuffer != ticket.bufferId)) {
            static_cast<void>(leases.retireOnVBlank(previousBuffer, vblankSequence));
        }
        ++m_committedFlips;
        return FlipScheduleStatus::Ok;
    }

    /// @brief Return true when a calibrated backbuffer waits for the next `VBlank`.
    /// @return Pending flip ticket flag.
    [[nodiscard]] constexpr bool hasPendingFlip() const noexcept
    {
        return m_pending.armed;
    }

    /// @brief Return buffer identifier currently held by active scanout.
    /// @return Active buffer identifier, or zero before the first flip.
    [[nodiscard]] constexpr uint32_t activeScanoutBufferId() const noexcept
    {
        return m_activeScanoutBufferId;
    }

    /// @brief Return the latest processed vertical-blanking sequence number.
    /// @return Last `VBlank` sequence observed by this scheduler.
    [[nodiscard]] constexpr uint64_t lastVBlankSequence() const noexcept
    {
        return m_lastVBlankSequence;
    }

    /// @brief Return cumulative count of committed `VBlank` frame flips.
    /// @return Total successful synchronised presentations.
    [[nodiscard]] constexpr uint64_t committedFlips() const noexcept
    {
        return m_committedFlips;
    }

    /// @brief Return cumulative count of rejected asynchronous tearing flips.
    /// @return Total denied tearing-mode flip requests.
    [[nodiscard]] constexpr uint64_t rejectedAsyncFlips() const noexcept
    {
        return m_rejectedAsyncFlips;
    }

private:
    /// @brief Single staged ticket awaiting the next vertical-blanking edge.
    CommitTicket m_pending { };
    /// @brief Swapchain buffer identifier actively displayed on scanout.
    uint32_t m_activeScanoutBufferId { 0U };
    /// @brief Latest processed vertical-blanking sequence counter.
    uint64_t m_lastVBlankSequence { 0ULL };
    /// @brief Cumulative count of successful synchronised flips.
    uint64_t m_committedFlips { 0ULL };
    /// @brief Cumulative count of rejected asynchronous tearing requests.
    uint64_t m_rejectedAsyncFlips { 0ULL };
};

/// @brief Delegate one `VBlank` flip scheduling request to `scheduler`.
/// @param scheduler Active presentation scheduler instance.
/// @param leases Active swapchain lease table.
/// @param request Completed frame metadata, bytes, and flip mode.
/// @return `FlipScheduleStatus::Ok` when armed for the next `VBlank` boundary.
/// @satisfies REQ-DS-005-03
[[nodiscard]] constexpr FlipScheduleStatus scheduleFlip(
    VBlankScheduler& scheduler, const SwapchainLeaseTable& leases, const FlipRequest& request) noexcept
{
    return scheduler.scheduleFlip(leases, request);
}

/// @brief Delegate one vertical-blanking commit tick to `scheduler`.
/// @param scheduler Active presentation scheduler instance.
/// @param vblankSequence Strictly increasing `VBlank` sequence number.
/// @param leases Active swapchain lease table.
/// @param backend Target `ScanoutBackend` executing the flip.
/// @return `FlipScheduleStatus::Ok` when committed at `VBlank`.
/// @satisfies REQ-DS-005-03
[[nodiscard]] inline FlipScheduleStatus onVBlankTick(VBlankScheduler& scheduler, uint64_t vblankSequence,
    SwapchainLeaseTable& leases, driver::ScanoutBackend& backend) noexcept
{
    return scheduler.onVBlankTick(vblankSequence, leases, backend);
}

} // namespace dreadnought::compositor
