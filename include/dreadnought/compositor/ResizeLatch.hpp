#pragma once

#include <cstdint>

/// @brief Tear-free swapchain leases, off-screen composition, `VBlank` flips, and multi-output clipping.
namespace dreadnought::compositor {

/// @brief Maximum milliseconds to hold a prior frame awaiting resize acknowledgement.
/// @satisfies REQ-DS-005-04
inline constexpr uint64_t kHungResizeGraceMs = 100ULL;

/// @brief Synchronisation state pairing `SSD` borders and client resize buffers.
/// @satisfies REQ-DS-005-04
enum class LatchState : uint8_t {
    /// @brief Decoration and client geometry match with zero pending resize.
    Steady = 0U,
    /// @brief Proposal sent; prior frame stays latched awaiting acknowledgement.
    AwaitingClientAck = 1U,
    /// @brief Client acknowledged; decorations and buffer latched on one frame.
    CoLatchedAck = 2U,
    /// @brief Grace bound expired; decorations and matte padding latched together.
    CoLatchedMatteFallback = 3U,
};

/// @brief Pending resize proposal issued with a monotonic configure serial.
/// @satisfies REQ-DS-005-04
struct ResizeProposal {
    /// @brief Strictly increasing configure serial pairing proposal and ack.
    uint64_t serial { 0ULL };
    /// @brief Proposed decoration and client width in pixels.
    uint32_t targetWidthPx { 0U };
    /// @brief Proposed decoration and client height in pixels.
    uint32_t targetHeightPx { 0U };
    /// @brief Timestamp in milliseconds when the proposal was emitted.
    uint64_t issuedAtMs { 0ULL };
};

/// @brief Atomically latched geometry shared by decorations and client content.
/// @satisfies REQ-DS-005-04
struct LatchedFrameGeometry {
    /// @brief Common serial stamped on both `SSD` borders and content frame.
    uint64_t serial { 0ULL };
    /// @brief Latched outer window width in pixels.
    uint32_t widthPx { 0U };
    /// @brief Latched outer window height in pixels.
    uint32_t heightPx { 0U };
    /// @brief Current resize latch state.
    LatchState state { LatchState::Steady };
    /// @brief True when solid matte padding fills an unacknowledged resize delta.
    bool mattePaddingActive { false };
};

/// @brief Coordinator co-latching `SSD` chrome and client buffers onto one frame.
/// @satisfies REQ-DS-005-04
class ResizeLatch final {
public:
    /// @brief Initialise the initial latched geometry before the first resize.
    /// @param serial Non-zero initial geometry serial.
    /// @param widthPx Non-zero initial width in pixels.
    /// @param heightPx Non-zero initial height in pixels.
    /// @return True when initial geometry values are valid.
    [[nodiscard]] constexpr bool initialiseGeometry(uint64_t serial, uint32_t widthPx, uint32_t heightPx) noexcept
    {
        if ((serial == 0ULL) || (widthPx == 0U) || (heightPx == 0U)) {
            return false;
        }
        m_latched     = LatchedFrameGeometry { serial, widthPx, heightPx, LatchState::Steady, false };
        m_pending     = ResizeProposal { };
        m_hasPending  = false;
        m_clientAcked = false;
        return true;
    }

    /// @brief Record one pending resize proposal without changing the latched frame.
    /// @param proposal Strictly newer serial, dimensions, and issue timestamp.
    /// @return True when accepted as the pending proposal.
    [[nodiscard]] constexpr bool proposeResize(const ResizeProposal& proposal) noexcept
    {
        if ((proposal.serial <= m_latched.serial) || (proposal.targetWidthPx == 0U)
            || (proposal.targetHeightPx == 0U)) {
            return false;
        }
        if ((m_hasPending) && (proposal.serial <= m_pending.serial)) {
            return false;
        }
        const uint64_t graceStart = (m_hasPending && (!m_clientAcked)) ? m_pending.issuedAtMs : proposal.issuedAtMs;
        m_pending                 = proposal;
        m_pending.issuedAtMs      = graceStart;
        m_hasPending              = true;
        m_clientAcked             = false;
        return true;
    }

    /// @brief Mark the active pending resize proposal as acknowledged by the client.
    /// @param ackSerial Configure serial echoed by the client commit.
    /// @return True when `ackSerial` matches the active pending proposal.
    [[nodiscard]] constexpr bool acknowledgeClientResize(uint64_t ackSerial) noexcept
    {
        if ((!m_hasPending) || (ackSerial != m_pending.serial)) {
            return false;
        }
        m_clientAcked = true;
        return true;
    }

    /// @brief Evaluate whether to hold prior geometry, co-latch ack, or apply matte fallback.
    /// @param nowMs Current monotonic timestamp in milliseconds.
    /// @return Atomically latched geometry shared by decorations and content.
    [[nodiscard]] constexpr LatchedFrameGeometry evaluateLatch(uint64_t nowMs) noexcept
    {
        if (!m_hasPending) {
            m_latched.state = LatchState::Steady;
            return m_latched;
        }
        if (m_clientAcked) {
            m_latched = LatchedFrameGeometry {
                m_pending.serial,
                m_pending.targetWidthPx,
                m_pending.targetHeightPx,
                LatchState::CoLatchedAck,
                false,
            };
            m_hasPending  = false;
            m_clientAcked = false;
            return m_latched;
        }
        const uint64_t elapsedMs = (nowMs >= m_pending.issuedAtMs) ? (nowMs - m_pending.issuedAtMs) : 0ULL;
        if (elapsedMs >= kHungResizeGraceMs) {
            m_latched = LatchedFrameGeometry {
                m_pending.serial,
                m_pending.targetWidthPx,
                m_pending.targetHeightPx,
                LatchState::CoLatchedMatteFallback,
                true,
            };
            m_hasPending  = false;
            m_clientAcked = false;
            return m_latched;
        }
        m_latched.state = LatchState::AwaitingClientAck;
        return m_latched;
    }

    /// @brief Cancel any unacknowledged pending resize while preserving latched geometry.
    /// @return True when a pending proposal existed and was discarded.
    [[nodiscard]] constexpr bool cancelPendingProposal() noexcept
    {
        if ((!m_hasPending) || m_clientAcked) {
            return false;
        }
        m_pending       = ResizeProposal { };
        m_hasPending    = false;
        m_latched.state = LatchState::Steady;
        return true;
    }

    /// @brief Return the currently latched shared frame geometry.
    /// @return Active `LatchedFrameGeometry` record.
    [[nodiscard]] constexpr LatchedFrameGeometry latchedGeometry() const noexcept
    {
        return m_latched;
    }

    /// @brief Return true when a resize proposal still awaits latching.
    /// @return Pending resize flag.
    [[nodiscard]] constexpr bool hasPendingProposal() const noexcept
    {
        return m_hasPending;
    }

private:
    /// @brief Last atomically latched frame geometry shared by chrome and content.
    LatchedFrameGeometry m_latched { };
    /// @brief Pending resize proposal awaiting ack or grace expiration.
    ResizeProposal m_pending { };
    /// @brief True while `m_pending` holds an unlatched resize request.
    bool m_hasPending { false };
    /// @brief True after the client echoed the pending configure serial.
    bool m_clientAcked { false };
};

/// @brief Delegate one resize co-latch evaluation step to `latch`.
/// @param latch Active resize latch coordinator.
/// @param nowMs Current monotonic timestamp in milliseconds.
/// @return Atomically latched geometry for the active frame.
/// @satisfies REQ-DS-005-04
[[nodiscard]] constexpr LatchedFrameGeometry evaluateLatch(ResizeLatch& latch, uint64_t nowMs) noexcept
{
    return latch.evaluateLatch(nowMs);
}

} // namespace dreadnought::compositor
