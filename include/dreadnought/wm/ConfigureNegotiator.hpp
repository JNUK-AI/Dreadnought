#pragma once

#include "dreadnought/compositor/ResizeLatch.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

/// @brief Split-process window manager authority, layout, workspaces, placement, and `SSD` chrome.
namespace dreadnought::wm {

/// @brief Maximum surfaces tracked concurrently by `ConfigureNegotiator`.
/// @satisfies REQ-DS-006-03
inline constexpr size_t kMaxNegotiatedSurfaces = 64U;

/// @brief Toggleable desktop focus activation policy.
/// @satisfies REQ-DS-006-03
enum class FocusPolicyMode : uint8_t {
    /// @brief Transfer keyboard focus strictly on explicit pointer click.
    ClickToFocus = 0U,
    /// @brief Transfer keyboard focus when pointer enters a surface.
    FocusFollowsPointer = 1U,
};

/// @brief Resize proposal paired with a monotonic configure serial.
/// @satisfies REQ-DS-006-03
struct ConfigureProposal {
    /// @brief Non-zero target surface identifier.
    uint32_t surfaceId { 0U };
    /// @brief Strictly increasing configure serial emitted by the `WM`.
    uint64_t serial { 0ULL };
    /// @brief Proposed surface width in pixels.
    uint32_t widthPx { 0U };
    /// @brief Proposed surface height in pixels.
    uint32_t heightPx { 0U };
    /// @brief Issue timestamp in milliseconds for `100 ms` grace tracking.
    uint64_t issuedAtMs { 0ULL };
};

/// @brief Client acknowledgement echoing a pending configure serial and dimensions.
/// @satisfies REQ-DS-006-03
struct AckConfigureEvent {
    /// @brief Non-zero acknowledging surface identifier.
    uint32_t surfaceId { 0U };
    /// @brief Configure serial echoed by the client commit.
    uint64_t ackSerial { 0ULL };
    /// @brief Client buffer width matching the proposal.
    uint32_t bufferWidthPx { 0U };
    /// @brief Client buffer height matching the proposal.
    uint32_t bufferHeightPx { 0U };
};

/// @brief Per-surface negotiation slot owning a `compositor::ResizeLatch`.
/// @satisfies REQ-DS-006-03
struct NegotiatedSurfaceSlot {
    /// @brief Non-zero tracked surface identifier.
    uint32_t surfaceId { 0U };
    /// @brief True when this slot tracks an active surface.
    bool active { false };
    /// @brief Last pending configure proposal awaiting matching ack.
    ConfigureProposal pending { };
    /// @brief True while `pending` awaits acknowledgement or grace timeout.
    bool hasPending { false };
    /// @brief Co-latch state machine pairing borders and client buffers.
    compositor::ResizeLatch latch { };
};

/// @brief Coordinator pairing configure proposals with client acks before latching.
/// @satisfies REQ-DS-006-03
class ConfigureNegotiator final {
public:
    /// @brief Register one surface with initial valid geometry.
    /// @param surfaceId Non-zero target surface identifier.
    /// @param widthPx Non-zero initial width in pixels.
    /// @param heightPx Non-zero initial height in pixels.
    /// @return True when registered cleanly within capacity.
    [[nodiscard]] constexpr bool registerSurface(uint32_t surfaceId, uint32_t widthPx, uint32_t heightPx) noexcept
    {
        if ((surfaceId == 0U) || (widthPx == 0U) || (heightPx == 0U)) {
            return false;
        }
        size_t freeSlot = kMaxNegotiatedSurfaces;
        for (size_t i = 0U; i < kMaxNegotiatedSurfaces; ++i) {
            if ((m_slots[i].active) && (m_slots[i].surfaceId == surfaceId)) {
                return false;
            }
            if ((!m_slots[i].active) && (freeSlot == kMaxNegotiatedSurfaces)) {
                freeSlot = i;
            }
        }
        if (freeSlot == kMaxNegotiatedSurfaces) {
            return false;
        }
        NegotiatedSurfaceSlot slot { surfaceId, true, ConfigureProposal { }, false, compositor::ResizeLatch { } };
        if (!slot.latch.initialiseGeometry(1ULL, widthPx, heightPx)) {
            return false;
        }
        m_slots[freeSlot] = slot;
        ++m_activeCount;
        return true;
    }

    /// @brief Remove one destroyed surface from configure tracking.
    /// @param surfaceId Non-zero target surface identifier.
    /// @return True when an active slot existed and was removed.
    [[nodiscard]] constexpr bool unregisterSurface(uint32_t surfaceId) noexcept
    {
        const size_t idx = findSlot(surfaceId);
        if (idx == kMaxNegotiatedSurfaces) {
            return false;
        }
        m_slots[idx] = NegotiatedSurfaceSlot { };
        --m_activeCount;
        return true;
    }

    /// @brief Issue one new resize configure proposal for a registered surface.
    /// @param proposal Target surface, strictly newer serial, size, and timestamp.
    /// @return True when accepted by both negotiator and `ResizeLatch`.
    [[nodiscard]] constexpr bool issueConfigure(const ConfigureProposal& proposal) noexcept
    {
        const size_t idx = findSlot(proposal.surfaceId);
        if (idx == kMaxNegotiatedSurfaces) {
            return false;
        }
        const compositor::ResizeProposal latchProp { proposal.serial, proposal.widthPx, proposal.heightPx,
            proposal.issuedAtMs };
        if (!m_slots[idx].latch.proposeResize(latchProp)) {
            return false;
        }
        m_slots[idx].pending    = proposal;
        m_slots[idx].hasPending = true;
        return true;
    }

    /// @brief Validate and record one client `AckConfigure` matching the pending proposal.
    /// @param ack Client acknowledgement event carrying serial and buffer size.
    /// @return True when serial and dimensions match the active pending proposal.
    [[nodiscard]] constexpr bool receiveAckConfigure(const AckConfigureEvent& ack) noexcept
    {
        const size_t idx = findSlot(ack.surfaceId);
        if ((idx == kMaxNegotiatedSurfaces) || (!m_slots[idx].hasPending)) {
            return false;
        }
        const ConfigureProposal& pending = m_slots[idx].pending;
        const bool exactMatch            = (ack.ackSerial == pending.serial) && (ack.bufferWidthPx == pending.widthPx)
            && (ack.bufferHeightPx == pending.heightPx);
        if (!exactMatch) {
            return false;
        }
        return m_slots[idx].latch.acknowledgeClientResize(ack.ackSerial);
    }

    /// @brief Evaluate latching state for one surface at timestamp `nowMs`.
    /// @param surfaceId Non-zero target surface identifier.
    /// @param nowMs Current monotonic timestamp in milliseconds.
    /// @param outGeometry Destination latched frame geometry.
    /// @return True when `surfaceId` exists inside the negotiator.
    [[nodiscard]] constexpr bool evaluateSurfaceLatch(
        uint32_t surfaceId, uint64_t nowMs, compositor::LatchedFrameGeometry& outGeometry) noexcept
    {
        const size_t idx = findSlot(surfaceId);
        if (idx == kMaxNegotiatedSurfaces) {
            outGeometry = compositor::LatchedFrameGeometry { };
            return false;
        }
        outGeometry = m_slots[idx].latch.evaluateLatch(nowMs);
        if (!m_slots[idx].latch.hasPendingProposal()) {
            m_slots[idx].pending    = ConfigureProposal { };
            m_slots[idx].hasPending = false;
        }
        return true;
    }

    /// @brief Cancel all unacknowledged resize proposals while keeping latched bounds.
    /// @return Count of pending proposals cancelled cleanly.
    [[nodiscard]] constexpr uint32_t cancelAllPendingProposals() noexcept
    {
        uint32_t cancelled = 0U;
        for (size_t i = 0U; i < kMaxNegotiatedSurfaces; ++i) {
            if ((m_slots[i].active) && (m_slots[i].hasPending) && m_slots[i].latch.cancelPendingProposal()) {
                m_slots[i].pending    = ConfigureProposal { };
                m_slots[i].hasPending = false;
                ++cancelled;
            }
        }
        return cancelled;
    }

    /// @brief Switch between `ClickToFocus` and `FocusFollowsPointer` live in-session.
    /// @param mode Requested desktop focus activation policy.
    constexpr void setFocusPolicyMode(FocusPolicyMode mode) noexcept
    {
        if ((mode == FocusPolicyMode::ClickToFocus) || (mode == FocusPolicyMode::FocusFollowsPointer)) {
            m_focusPolicy = mode;
        }
    }

    /// @brief Return the active desktop focus activation policy.
    /// @return Current `FocusPolicyMode` value.
    [[nodiscard]] constexpr FocusPolicyMode focusPolicyMode() const noexcept
    {
        return m_focusPolicy;
    }

    /// @brief Determine whether pointer hover or click transfers keyboard focus.
    /// @param surfaceId Candidate target surface identifier.
    /// @param isClick True for an explicit button click, false for hover motion.
    /// @return Surface identifier gaining focus, or zero to leave focus unchanged.
    [[nodiscard]] constexpr uint32_t resolveFocusTarget(uint32_t surfaceId, bool isClick) const noexcept
    {
        if (findSlot(surfaceId) == kMaxNegotiatedSurfaces) {
            return 0U;
        }
        if (isClick || (m_focusPolicy == FocusPolicyMode::FocusFollowsPointer)) {
            return surfaceId;
        }
        return 0U;
    }

    /// @brief Return count of active tracked surfaces.
    /// @return Active surface count bounded by `kMaxNegotiatedSurfaces`.
    [[nodiscard]] constexpr uint32_t activeSurfaceCount() const noexcept
    {
        return m_activeCount;
    }

private:
    /// @brief Locate slot index for `surfaceId`, or `kMaxNegotiatedSurfaces`.
    /// @param surfaceId Identifier to search.
    /// @return Slot index or sentinel capacity value.
    [[nodiscard]] constexpr size_t findSlot(uint32_t surfaceId) const noexcept
    {
        if (surfaceId == 0U) {
            return kMaxNegotiatedSurfaces;
        }
        for (size_t i = 0U; i < kMaxNegotiatedSurfaces; ++i) {
            if ((m_slots[i].active) && (m_slots[i].surfaceId == surfaceId)) {
                return i;
            }
        }
        return kMaxNegotiatedSurfaces;
    }

    /// @brief Fixed array storing per-surface configure negotiation slots.
    std::array<NegotiatedSurfaceSlot, kMaxNegotiatedSurfaces> m_slots { };
    /// @brief Count of active tracked surfaces.
    uint32_t m_activeCount { 0U };
    /// @brief Active toggleable focus policy mode.
    FocusPolicyMode m_focusPolicy { FocusPolicyMode::ClickToFocus };
};

} // namespace dreadnought::wm
