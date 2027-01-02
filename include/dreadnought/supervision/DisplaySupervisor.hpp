#pragma once

#include "dreadnought/isolation/CapabilityDescriptor.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

/// @brief Badge-authenticated service supervision, session survival, snapshots, and calibration retention.
namespace dreadnought::supervision {

/// @brief Base exponential-backoff delay in milliseconds before the first restart.
/// @satisfies REQ-DS-008-01
inline constexpr uint64_t kBaseBackoffMs = 100ULL;

/// @brief Maximum bit shift capping exponential backoff at `1600 ms` (`1.6 s`).
/// @satisfies REQ-DS-008-01
inline constexpr uint32_t kMaxBackoffShift = 4U;

/// @brief Maximum consecutive restart attempts before entering `Failed`.
/// @satisfies REQ-DS-008-01
inline constexpr uint32_t kMaxRestartAttempts = 5U;

/// @brief Non-critical `Ring-3` display services mapped to supervisor slots `6..8`.
/// @satisfies REQ-DS-008-01
enum class SupervisedRole : uint8_t {
    /// @brief Display server process occupying supervisor slot `6`.
    Display = 6U,
    /// @brief Split-process window manager occupying supervisor slot `7`.
    WindowManager = 7U,
    /// @brief Privileged calibration service occupying supervisor slot `8`.
    Calibrator = 8U,
};

/// @brief Lifecycle status tracked for one supervised `Ring-3` service slot.
/// @satisfies REQ-DS-008-01
enum class ServiceLifecycleState : uint8_t {
    /// @brief Service runs normally with zero pending restart delay.
    Running = 0U,
    /// @brief Restart scheduled after bounded exponential backoff.
    BackoffPending = 1U,
    /// @brief Restart budget exhausted; service remains halted.
    Failed = 2U,
};

/// @brief Explicit outcome returned when requesting a supervised restart.
/// @satisfies REQ-DS-008-01
enum class SupervisorDecision : uint8_t {
    /// @brief Restart accepted with bounded exponential backoff delay.
    Scheduled = 0U,
    /// @brief Adapter lacks configured distinct service badges.
    DeniedUnconfigured = 1U,
    /// @brief Caller badge failed supervisor authentication.
    DeniedBadgeMismatch = 2U,
    /// @brief Capability descriptor failed integrity or permission checks.
    DeniedInvalidCapability = 3U,
    /// @brief Role value lies outside supervised slots `6..8`.
    DeniedInvalidRole = 4U,
    /// @brief Restart budget exhausted; slot transitioned to `Failed`.
    HaltedBudgetExhausted = 5U,
    /// @brief Restart requested before the active backoff window elapsed.
    DeniedBackoffActive = 6U,
};

/// @brief Restart decision bundle carrying attempt counter and backoff delay.
/// @satisfies REQ-DS-008-01
struct RestartSchedule {
    /// @brief Explicit decision code describing acceptance or denial.
    SupervisorDecision decision { SupervisorDecision::DeniedUnconfigured };
    /// @brief Target supervised service role.
    SupervisedRole role { SupervisedRole::Display };
    /// @brief One-based restart attempt number scheduled on success.
    uint32_t attemptNumber { 0U };
    /// @brief Computed bounded backoff delay in milliseconds (`100..1600 ms`).
    uint64_t backoffDelayMs { 0ULL };
    /// @brief Resulting slot lifecycle state after evaluating the request.
    ServiceLifecycleState nextState { ServiceLifecycleState::Running };
};

/// @brief State retained for one supervised display stack service slot.
/// @satisfies REQ-DS-008-01
struct SupervisedSlotState {
    /// @brief Supervised service role bound to this slot.
    SupervisedRole role { SupervisedRole::Display };
    /// @brief Immutable badge identifying the supervised service binary.
    uint64_t serviceBadge { 0ULL };
    /// @brief Current lifecycle state of this slot.
    ServiceLifecycleState state { ServiceLifecycleState::Running };
    /// @brief Consecutive restart attempts consumed since last healthy mark.
    uint32_t consecutiveAttempts { 0U };
    /// @brief Total accepted restarts over the lifetime of this adapter.
    uint32_t totalRestarts { 0U };
    /// @brief Most recent scheduled backoff delay in milliseconds.
    uint64_t lastBackoffMs { 0ULL };
    /// @brief Earliest monotonic timestamp in `ms` permitting the next restart.
    uint64_t nextAllowedRestartMs { 0ULL };
};

/// @brief Badge-authenticated supervision adapter with bounded exponential backoff.
/// @satisfies REQ-DS-008-01
class DisplaySupervisor final {
public:
    /// @brief Construct an unconfigured adapter that denies every restart request.
    constexpr DisplaySupervisor() noexcept = default;

    /// @brief Configure distinct badges for supervisor, `display`, `wm`, and `displaycal`.
    /// @param supervisorBadge Non-zero immutable `init.elf` supervisor badge.
    /// @param displayBadge Non-zero badge bound to slot `6` (`display`).
    /// @param wmBadge Non-zero badge bound to slot `7` (`wm`).
    /// @param calibratorBadge Non-zero badge bound to slot `8` (`displaycal`).
    constexpr DisplaySupervisor(
        uint64_t supervisorBadge, uint64_t displayBadge, uint64_t wmBadge, uint64_t calibratorBadge) noexcept
    {
        const bool allNonZero
            = (supervisorBadge != 0ULL) && (displayBadge != 0ULL) && (wmBadge != 0ULL) && (calibratorBadge != 0ULL);
        const bool pairwiseDistinct = (supervisorBadge != displayBadge) && (supervisorBadge != wmBadge)
            && (supervisorBadge != calibratorBadge) && (displayBadge != wmBadge) && (displayBadge != calibratorBadge)
            && (wmBadge != calibratorBadge);
        if (allNonZero && pairwiseDistinct) {
            m_supervisorBadge = supervisorBadge;
            m_slots[0]   = SupervisedSlotState { SupervisedRole::Display, displayBadge, ServiceLifecycleState::Running,
                0U, 0U, 0ULL };
            m_slots[1]   = SupervisedSlotState { SupervisedRole::WindowManager, wmBadge, ServiceLifecycleState::Running,
                0U, 0U, 0ULL };
            m_slots[2]   = SupervisedSlotState { SupervisedRole::Calibrator, calibratorBadge,
                ServiceLifecycleState::Running, 0U, 0U, 0ULL };
            m_configured = true;
        }
    }

    /// @brief Compute bounded exponential backoff in milliseconds for `zeroBasedAttempt`.
    /// @param zeroBasedAttempt Zero-based restart attempt index.
    /// @return Delay in milliseconds capped at `1600 ms` (`kBaseBackoffMs << kMaxBackoffShift`).
    [[nodiscard]] static constexpr uint64_t computeBackoffMs(uint32_t zeroBasedAttempt) noexcept
    {
        const uint32_t shift = (zeroBasedAttempt < kMaxBackoffShift) ? zeroBasedAttempt : kMaxBackoffShift;
        return kBaseBackoffMs << shift;
    }

    /// @brief Authenticate and schedule a restart for one supervised service slot.
    /// @param callerBadge Authenticated badge identifier of the caller.
    /// @param capability Capability descriptor authorising service management.
    /// @param role Target supervised service role (`6..8`).
    /// @param nowMs Optional monotonic timestamp in `ms` enforcing backoff spacing.
    /// @return `RestartSchedule` describing acceptance, backoff delay, or denial.
    [[nodiscard]] constexpr RestartSchedule requestRestart(uint64_t callerBadge,
        const isolation::CapabilityDescriptor& capability, SupervisedRole role, uint64_t nowMs = 0ULL) noexcept
    {
        RestartSchedule schedule { };
        schedule.role = role;
        if (!m_configured) {
            ++m_deniedCount;
            schedule.decision = SupervisorDecision::DeniedUnconfigured;
            return schedule;
        }
        const size_t slotIdx = roleToIndex(role);
        if (slotIdx >= m_slots.size()) {
            ++m_deniedCount;
            schedule.decision = SupervisorDecision::DeniedInvalidRole;
            return schedule;
        }
        if ((callerBadge == 0ULL) || (callerBadge != m_supervisorBadge)) {
            ++m_deniedCount;
            schedule.decision = SupervisorDecision::DeniedBadgeMismatch;
            return schedule;
        }
        if (!isolation::validateDescriptor(capability, callerBadge, isolation::kRightManage)) {
            ++m_deniedCount;
            schedule.decision = SupervisorDecision::DeniedInvalidCapability;
            return schedule;
        }
        return applyRestartBudget(m_slots[slotIdx], role, nowMs);
    }

    /// @brief Reset consecutive crash count after a non-failed service recovers cleanly.
    /// @param callerBadge Authenticated supervisor badge identifier.
    /// @param capability Capability descriptor authorising service management.
    /// @param role Target supervised service role (`6..8`).
    /// @return True when the slot returned to `Running` with zero consecutive attempts.
    [[nodiscard]] constexpr bool markHealthyAfterRecovery(
        uint64_t callerBadge, const isolation::CapabilityDescriptor& capability, SupervisedRole role) noexcept
    {
        const size_t slotIdx = roleToIndex(role);
        if ((!m_configured) || (slotIdx >= m_slots.size()) || (callerBadge != m_supervisorBadge)
            || (!isolation::validateDescriptor(capability, callerBadge, isolation::kRightManage))) {
            ++m_deniedCount;
            return false;
        }
        if (m_slots[slotIdx].state == ServiceLifecycleState::Failed) {
            ++m_deniedCount;
            return false;
        }
        m_slots[slotIdx].state                = ServiceLifecycleState::Running;
        m_slots[slotIdx].consecutiveAttempts  = 0U;
        m_slots[slotIdx].lastBackoffMs        = 0ULL;
        m_slots[slotIdx].nextAllowedRestartMs = 0ULL;
        return true;
    }

    /// @brief Explicitly reset a budget-exhausted `Failed` slot back to `Running`.
    /// @param callerBadge Authenticated supervisor badge identifier.
    /// @param capability Capability descriptor authorising service management.
    /// @param role Target supervised service role (`6..8`).
    /// @return True when a `Failed` slot was reset cleanly.
    [[nodiscard]] constexpr bool resetFailedSlot(
        uint64_t callerBadge, const isolation::CapabilityDescriptor& capability, SupervisedRole role) noexcept
    {
        const size_t slotIdx = roleToIndex(role);
        if ((!m_configured) || (slotIdx >= m_slots.size()) || (callerBadge != m_supervisorBadge)
            || (!isolation::validateDescriptor(capability, callerBadge, isolation::kRightManage))) {
            ++m_deniedCount;
            return false;
        }
        if (m_slots[slotIdx].state != ServiceLifecycleState::Failed) {
            return false;
        }
        m_slots[slotIdx].state                = ServiceLifecycleState::Running;
        m_slots[slotIdx].consecutiveAttempts  = 0U;
        m_slots[slotIdx].lastBackoffMs        = 0ULL;
        m_slots[slotIdx].nextAllowedRestartMs = 0ULL;
        return true;
    }

    /// @brief Read current lifecycle state and counters for `role`.
    /// @param role Target supervised service role (`6..8`).
    /// @param outSlot Destination state record written on success.
    /// @return True when `role` matches one supervised slot.
    [[nodiscard]] constexpr bool inspectSlot(SupervisedRole role, SupervisedSlotState& outSlot) const noexcept
    {
        const size_t slotIdx = roleToIndex(role);
        if ((!m_configured) || (slotIdx >= m_slots.size())) {
            outSlot = SupervisedSlotState { };
            return false;
        }
        outSlot = m_slots[slotIdx];
        return true;
    }

    /// @brief Return cumulative count of denied supervisor operations.
    /// @return Denied operation counter.
    [[nodiscard]] constexpr uint32_t deniedCount() const noexcept
    {
        return m_deniedCount;
    }

    /// @brief Return cumulative count of accepted restarts across all slots.
    /// @return Total scheduled restart counter.
    [[nodiscard]] constexpr uint32_t totalRestarts() const noexcept
    {
        return m_totalRestarts;
    }

    /// @brief Return cumulative count of budget-exhausted `Failed` transitions.
    /// @return Halted service counter.
    [[nodiscard]] constexpr uint32_t haltedCount() const noexcept
    {
        return m_haltedCount;
    }

private:
    /// @brief Map `SupervisedRole` values `6..8` onto array indices `0..2`.
    /// @param role Candidate role enum value.
    /// @return Index inside `[0, 2]`, or `3` when invalid.
    [[nodiscard]] static constexpr size_t roleToIndex(SupervisedRole role) noexcept
    {
        const uint8_t raw = static_cast<uint8_t>(role);
        if ((raw >= 6U) && (raw <= 8U)) {
            return static_cast<size_t>(raw - 6U);
        }
        return 3U;
    }

    /// @brief Advance restart attempt count or halt the slot in `Failed`.
    /// @param slot Mutable target slot record.
    /// @param role Role corresponding to `slot`.
    /// @param nowMs Optional monotonic timestamp in `ms` enforcing backoff spacing.
    /// @return Populated `RestartSchedule` result.
    [[nodiscard]] constexpr RestartSchedule applyRestartBudget(
        SupervisedSlotState& slot, SupervisedRole role, uint64_t nowMs) noexcept
    {
        if (slot.consecutiveAttempts >= kMaxRestartAttempts) {
            slot.state = ServiceLifecycleState::Failed;
            ++m_haltedCount;
            return RestartSchedule {
                SupervisorDecision::HaltedBudgetExhausted,
                role,
                slot.consecutiveAttempts,
                0ULL,
                ServiceLifecycleState::Failed,
            };
        }
        if ((nowMs > 0ULL) && (slot.state == ServiceLifecycleState::BackoffPending)
            && (nowMs < slot.nextAllowedRestartMs)) {
            ++m_deniedCount;
            return RestartSchedule {
                SupervisorDecision::DeniedBackoffActive,
                role,
                slot.consecutiveAttempts,
                slot.nextAllowedRestartMs - nowMs,
                slot.state,
            };
        }
        const uint64_t delayMs = computeBackoffMs(slot.consecutiveAttempts);
        ++slot.consecutiveAttempts;
        ++slot.totalRestarts;
        ++m_totalRestarts;
        slot.lastBackoffMs        = delayMs;
        slot.nextAllowedRestartMs = (delayMs <= (UINT64_MAX - nowMs)) ? (nowMs + delayMs) : UINT64_MAX;
        slot.state                = ServiceLifecycleState::BackoffPending;
        return RestartSchedule {
            SupervisorDecision::Scheduled,
            role,
            slot.consecutiveAttempts,
            delayMs,
            ServiceLifecycleState::BackoffPending,
        };
    }

    /// @brief True when four distinct non-zero badges configured the adapter.
    bool m_configured { false };
    /// @brief Immutable badge required to issue restart commands.
    uint64_t m_supervisorBadge { 0ULL };
    /// @brief Fixed table covering supervisor slots `6`, `7`, and `8`.
    std::array<SupervisedSlotState, 3U> m_slots { };
    /// @brief Cumulative count of rejected supervisor calls.
    uint32_t m_deniedCount { 0U };
    /// @brief Cumulative count of scheduled service restarts.
    uint32_t m_totalRestarts { 0U };
    /// @brief Cumulative count of budget-exhausted `Failed` halts.
    uint32_t m_haltedCount { 0U };
};

/// @brief Delegate one authenticated restart request to `supervisor`.
/// @param supervisor Active display supervisor adapter.
/// @param callerBadge Authenticated badge identifier of the caller.
/// @param capability Capability descriptor authorising service management.
/// @param role Target supervised service role (`6..8`).
/// @param nowMs Optional monotonic timestamp in `ms` enforcing backoff spacing.
/// @return `RestartSchedule` describing acceptance, backoff delay, or denial.
/// @satisfies REQ-DS-008-01
[[nodiscard]] constexpr RestartSchedule requestSupervisedRestart(DisplaySupervisor& supervisor, uint64_t callerBadge,
    const isolation::CapabilityDescriptor& capability, SupervisedRole role, uint64_t nowMs = 0ULL) noexcept
{
    return supervisor.requestRestart(callerBadge, capability, role, nowMs);
}

} // namespace dreadnought::supervision
