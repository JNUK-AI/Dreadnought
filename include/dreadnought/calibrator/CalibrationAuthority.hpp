#pragma once

#include "dreadnought/isolation/CapabilityDescriptor.hpp"

#include <cstdint>

/// @brief Badge-authenticated calibration authority, table store, and per-output bindings.
namespace dreadnought::calibrator {

/// @brief Authorisation outcome returned for a calibration table load attempt.
/// @satisfies REQ-DS-001-03
enum class CalibratorDecision : uint8_t {
    /// @brief Caller holds the authenticated `displaycal` badge and valid capability.
    Authorised = 0U,
    /// @brief Authority has no configured `displaycal` service badge.
    DeniedUnconfigured = 1U,
    /// @brief Caller badge does not match the configured `displaycal` badge.
    DeniedBadgeMismatch = 2U,
    /// @brief Capability descriptor targets an object kind other than `Calibrator`.
    DeniedWrongObjectKind = 3U,
    /// @brief Capability descriptor fails integrity or permission verification.
    DeniedInvalidCapability = 4U,
};

/// @brief Single-service authority restricting calibration loads to `displaycal`.
/// @satisfies REQ-DS-001-03
class CalibrationAuthority final {
public:
    /// @brief Construct an unconfigured authority that denies every request.
    constexpr CalibrationAuthority() noexcept = default;

    /// @brief Construct an authority bound to one immutable `displaycal` badge.
    /// @param calibratorBadge Non-zero kernel-stamped badge for `displaycal`.
    explicit constexpr CalibrationAuthority(uint64_t calibratorBadge) noexcept
        : m_calibratorBadge(calibratorBadge)
    {
    }

    /// @brief Check if a caller holds authority without mutating counters.
    /// @param callerBadge Authenticated badge identifier of the caller.
    /// @param capability Candidate calibrator capability descriptor.
    /// @return Decision code describing authorisation or failure reason.
    [[nodiscard]] constexpr CalibratorDecision checkTableUpdate(
        uint64_t callerBadge, const isolation::CapabilityDescriptor& capability) const noexcept
    {
        if (m_calibratorBadge == 0ULL) {
            return CalibratorDecision::DeniedUnconfigured;
        }
        if ((callerBadge == 0ULL) || (callerBadge != m_calibratorBadge)) {
            return CalibratorDecision::DeniedBadgeMismatch;
        }
        if (capability.kind != isolation::ObjectKind::Calibrator) {
            return CalibratorDecision::DeniedWrongObjectKind;
        }
        const uint32_t required = isolation::kRightWrite | isolation::kRightManage;
        if (!isolation::validateDescriptor(capability, callerBadge, required)) {
            return CalibratorDecision::DeniedInvalidCapability;
        }
        return CalibratorDecision::Authorised;
    }

    /// @brief Authorise one calibration table load and update audit counters.
    /// @param callerBadge Authenticated badge identifier of the caller.
    /// @param capability Candidate calibrator capability descriptor.
    /// @return Decision code describing authorisation or failure reason.
    [[nodiscard]] constexpr CalibratorDecision authoriseTableUpdate(
        uint64_t callerBadge, const isolation::CapabilityDescriptor& capability) noexcept
    {
        const CalibratorDecision decision = checkTableUpdate(callerBadge, capability);
        if (decision == CalibratorDecision::Authorised) {
            ++m_authorisedCount;
        } else {
            ++m_deniedCount;
        }
        return decision;
    }

    /// @brief Return the configured `displaycal` service badge identifier.
    /// @return Immutable badge value, or zero when unconfigured.
    [[nodiscard]] constexpr uint64_t calibratorBadge() const noexcept
    {
        return m_calibratorBadge;
    }

    /// @brief Return the count of authorised calibration table updates.
    /// @return Cumulative authorised update count.
    [[nodiscard]] constexpr uint32_t authorisedCount() const noexcept
    {
        return m_authorisedCount;
    }

    /// @brief Return the count of denied calibration table update attempts.
    /// @return Cumulative denied update count.
    [[nodiscard]] constexpr uint32_t deniedCount() const noexcept
    {
        return m_deniedCount;
    }

private:
    /// @brief Immutable badge identifier bound to `displaycal`.
    uint64_t m_calibratorBadge { 0ULL };
    /// @brief Cumulative count of authorised table updates.
    uint32_t m_authorisedCount { 0U };
    /// @brief Cumulative count of denied table update attempts.
    uint32_t m_deniedCount { 0U };
};

/// @brief Delegate one calibration update authorisation request to `authority`.
/// @param authority Configured calibration authority instance.
/// @param callerBadge Authenticated badge identifier of the caller.
/// @param capability Candidate calibrator capability descriptor.
/// @return Decision code describing authorisation or failure reason.
/// @satisfies REQ-DS-001-03
[[nodiscard]] constexpr CalibratorDecision authoriseTableUpdate(
    CalibrationAuthority& authority, uint64_t callerBadge, const isolation::CapabilityDescriptor& capability) noexcept
{
    return authority.authoriseTableUpdate(callerBadge, capability);
}

} // namespace dreadnought::calibrator
