#pragma once

#include "dreadnought/isolation/CapabilityDescriptor.hpp"

#include <cstdint>

/// @brief Split-process window manager authority, layout, workspaces, placement, and `SSD` chrome.
namespace dreadnought::wm {

/// @brief Result code returned when attaching or detaching a window manager session.
/// @satisfies REQ-DS-006-01
enum class WmAttachResult : uint8_t {
    /// @brief Authenticated session attached or detached cleanly.
    Ok = 0U,
    /// @brief Authority holds no configured window manager badge.
    DeniedUnconfigured = 1U,
    /// @brief Caller badge failed immutable window manager authentication.
    DeniedBadgeMismatch = 2U,
    /// @brief Capability descriptor failed integrity or permission checks.
    DeniedInvalidCapability = 3U,
    /// @brief Another window manager session already holds exclusive control.
    DeniedAlreadyAttached = 4U,
    /// @brief Detach requested without a matching active session.
    DeniedNoActiveSession = 5U,
};

/// @brief Active window manager session ownership state.
/// @satisfies REQ-DS-006-01
enum class WmSessionState : uint8_t {
    /// @brief No window manager holds control; clients keep presenting.
    Detached = 0U,
    /// @brief One authenticated window manager holds exclusive layout control.
    Attached = 1U,
};

/// @brief Authority granting layout control to at most one authenticated `WM` session.
/// @satisfies REQ-DS-006-01
class WmSessionAuthority final {
public:
    /// @brief Construct an unconfigured authority that denies every attach attempt.
    constexpr WmSessionAuthority() noexcept = default;

    /// @brief Construct an authority bound to one immutable window manager badge.
    /// @param expectedWmBadge Non-zero kernel-stamped badge for the `wm` process.
    explicit constexpr WmSessionAuthority(uint64_t expectedWmBadge) noexcept
        : m_expectedBadge(expectedWmBadge)
    {
    }

    /// @brief Authenticate and attach one exclusive window manager session.
    /// @param callerBadge Authenticated badge identifier of the caller.
    /// @param capability Capability descriptor authorising layout management.
    /// @return `WmAttachResult::Ok` when exclusive ownership starts.
    [[nodiscard]] constexpr WmAttachResult attachWmSession(
        uint64_t callerBadge, const isolation::CapabilityDescriptor& capability) noexcept
    {
        if (m_expectedBadge == 0ULL) {
            ++m_deniedCount;
            return WmAttachResult::DeniedUnconfigured;
        }
        if ((callerBadge == 0ULL) || (callerBadge != m_expectedBadge)) {
            ++m_deniedCount;
            return WmAttachResult::DeniedBadgeMismatch;
        }
        const uint32_t required = isolation::kRightRead | isolation::kRightWrite | isolation::kRightManage;
        if ((capability.kind != isolation::ObjectKind::WindowManager)
            || (!isolation::validateDescriptor(capability, callerBadge, required))) {
            ++m_deniedCount;
            return WmAttachResult::DeniedInvalidCapability;
        }
        if (m_state == WmSessionState::Attached) {
            ++m_deniedCount;
            return WmAttachResult::DeniedAlreadyAttached;
        }
        m_state              = WmSessionState::Attached;
        m_activeGeneration   = capability.generation;
        m_activeSessionBadge = callerBadge;
        return WmAttachResult::Ok;
    }

    /// @brief Detach the active window manager session matching `callerBadge`.
    /// @param callerBadge Authenticated badge identifier requesting detachment.
    /// @return `WmAttachResult::Ok` when released back to `Detached`.
    [[nodiscard]] constexpr WmAttachResult detachWmSession(uint64_t callerBadge) noexcept
    {
        if ((m_state != WmSessionState::Attached) || (callerBadge != m_activeSessionBadge)) {
            ++m_deniedCount;
            return WmAttachResult::DeniedNoActiveSession;
        }
        m_state              = WmSessionState::Detached;
        m_activeGeneration   = 0ULL;
        m_activeSessionBadge = 0ULL;
        ++m_detachCount;
        return WmAttachResult::Ok;
    }

    /// @brief Force session detachment after an unexpected window manager disconnect.
    /// @return True when an active session cleared cleanly.
    [[nodiscard]] constexpr bool forceDisconnectOnExit() noexcept
    {
        if (m_state != WmSessionState::Attached) {
            return false;
        }
        m_state              = WmSessionState::Detached;
        m_activeGeneration   = 0ULL;
        m_activeSessionBadge = 0ULL;
        ++m_detachCount;
        return true;
    }

    /// @brief Return true when `callerBadge` and `generation` own the active session.
    /// @param callerBadge Candidate caller badge identifier.
    /// @param generation Candidate capability generation tag.
    /// @return True when caller matches the active exclusive session.
    [[nodiscard]] constexpr bool isAuthorisedSession(uint64_t callerBadge, uint64_t generation) const noexcept
    {
        return (m_state == WmSessionState::Attached) && (callerBadge == m_activeSessionBadge)
            && (generation == m_activeGeneration) && (generation != 0ULL);
    }

    /// @brief Return the active window manager session ownership state.
    /// @return Current `WmSessionState` value.
    [[nodiscard]] constexpr WmSessionState sessionState() const noexcept
    {
        return m_state;
    }

    /// @brief Return the configured immutable window manager badge.
    /// @return Badge identifier, or zero when unconfigured.
    [[nodiscard]] constexpr uint64_t expectedBadge() const noexcept
    {
        return m_expectedBadge;
    }

    /// @brief Return cumulative count of denied attach or detach calls.
    /// @return Rejected operation counter.
    [[nodiscard]] constexpr uint32_t deniedCount() const noexcept
    {
        return m_deniedCount;
    }

    /// @brief Return cumulative count of completed session detachments.
    /// @return Detachment counter.
    [[nodiscard]] constexpr uint32_t detachCount() const noexcept
    {
        return m_detachCount;
    }

private:
    /// @brief Immutable badge bound to the single trusted `wm` process.
    uint64_t m_expectedBadge { 0ULL };
    /// @brief Active attached session badge, or zero when detached.
    uint64_t m_activeSessionBadge { 0ULL };
    /// @brief Active attached capability generation tag.
    uint64_t m_activeGeneration { 0ULL };
    /// @brief Current exclusive session state.
    WmSessionState m_state { WmSessionState::Detached };
    /// @brief Cumulative count of rejected session control operations.
    uint32_t m_deniedCount { 0U };
    /// @brief Cumulative count of completed session detachments.
    uint32_t m_detachCount { 0U };
};

/// @brief Delegate one window manager attach request to `authority`.
/// @param authority Target window manager session authority.
/// @param callerBadge Authenticated badge identifier of the caller.
/// @param capability Capability descriptor authorising layout management.
/// @return `WmAttachResult::Ok` on exclusive attachment.
/// @satisfies REQ-DS-006-01
[[nodiscard]] constexpr WmAttachResult attachWmSession(
    WmSessionAuthority& authority, uint64_t callerBadge, const isolation::CapabilityDescriptor& capability) noexcept
{
    return authority.attachWmSession(callerBadge, capability);
}

/// @brief Delegate one window manager detach request to `authority`.
/// @param authority Target window manager session authority.
/// @param callerBadge Authenticated badge identifier requesting detachment.
/// @return `WmAttachResult::Ok` on clean detachment.
/// @satisfies REQ-DS-006-01
[[nodiscard]] constexpr WmAttachResult detachWmSession(WmSessionAuthority& authority, uint64_t callerBadge) noexcept
{
    return authority.detachWmSession(callerBadge);
}

} // namespace dreadnought::wm
