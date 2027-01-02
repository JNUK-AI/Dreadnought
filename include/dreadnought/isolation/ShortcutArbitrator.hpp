#pragma once

#include "dreadnought/isolation/ShortcutRegistry.hpp"

#include <cstdint>

/// @brief Client session isolation, exclusive input focus, and brokered global shortcuts.
namespace dreadnought::isolation {

/// @brief Explicit arbitration outcome returned when registering a shortcut binding.
/// @satisfies REQ-DS-002-06
enum class ArbitrationStatus : uint8_t {
    /// @brief Binding registered without conflict.
    Registered = 0U,
    /// @brief Binding rejected because user consent flag is false.
    RejectedUnconsented = 1U,
    /// @brief Binding rejected because caller is not the authorised broker.
    RejectedUnprivilegedBroker = 2U,
    /// @brief Binding rejected due to invalid chord, identifier, or owner badge.
    RejectedInvalidChord = 3U,
    /// @brief Binding conflicts with an existing window manager system chord.
    ConflictWithSystemChord = 4U,
    /// @brief Client binding conflicts with an earlier consented client binding.
    ConflictWithExistingClient = 5U,
    /// @brief Window manager chord replaced an existing client binding.
    PreemptedClientForSystem = 6U,
    /// @brief Shortcut registry reached `kMaxShortcuts`.
    CapacityExhausted = 7U,
};

/// @brief Duplicate shortcut arbitrator giving window manager chords highest priority.
/// @satisfies REQ-DS-002-06
class ShortcutArbitrator final {
public:
    /// @brief Construct a stateless shortcut arbitrator.
    constexpr ShortcutArbitrator() noexcept = default;

    /// @brief Arbitrate one candidate shortcut registration against active bindings.
    /// @param registry Target privileged shortcut registry.
    /// @param callerBrokerBadge Badge identifier of the invoking broker.
    /// @param candidate Candidate shortcut binding awaiting arbitration.
    /// @param outPreemptedId Identifier of any client shortcut replaced by a system chord.
    /// @return Explicit arbitration status code.
    [[nodiscard]] constexpr ArbitrationStatus arbitrateRegistration(ShortcutRegistry& registry,
        uint64_t callerBrokerBadge, const ShortcutBinding& candidate, uint32_t& outPreemptedId) const noexcept
    {
        outPreemptedId = 0U;
        if ((callerBrokerBadge == 0ULL) || (callerBrokerBadge != registry.brokerBadge())) {
            return ArbitrationStatus::RejectedUnprivilegedBroker;
        }
        if (!candidate.consented) {
            return ArbitrationStatus::RejectedUnconsented;
        }
        const bool ownerKindOk = (candidate.ownerKind == ShortcutOwnerKind::Client)
            || (candidate.ownerKind == ShortcutOwnerKind::WindowManager);
        if (!ownerKindOk || (candidate.shortcutId == 0U) || (candidate.ownerBadge == 0ULL)
            || !isValidChord(candidate.chord)) {
            return ArbitrationStatus::RejectedInvalidChord;
        }
        ShortcutBinding existing { };
        if (registry.findByChord(candidate.chord, existing)) {
            return resolveConflict(registry, callerBrokerBadge, existing, candidate, outPreemptedId);
        }
        if (registry.insertConsented(callerBrokerBadge, candidate)) {
            return ArbitrationStatus::Registered;
        }
        if (registry.activeCount() >= kMaxShortcuts) {
            return ArbitrationStatus::CapacityExhausted;
        }
        return ArbitrationStatus::RejectedInvalidChord;
    }

private:
    /// @brief Resolve a duplicate-chord collision according to owner precedence.
    /// @param registry Target privileged shortcut registry.
    /// @param callerBrokerBadge Authorised broker badge identifier.
    /// @param existing Active binding currently owning the chord.
    /// @param candidate New binding requesting the same chord.
    /// @param outPreemptedId Destination populated when a client binding is pre-empted.
    /// @return Explicit conflict or pre-emption status code.
    [[nodiscard]] static constexpr ArbitrationStatus resolveConflict(ShortcutRegistry& registry,
        uint64_t callerBrokerBadge, const ShortcutBinding& existing, const ShortcutBinding& candidate,
        uint32_t& outPreemptedId) noexcept
    {
        if (existing.ownerKind == ShortcutOwnerKind::WindowManager) {
            return ArbitrationStatus::ConflictWithSystemChord;
        }
        if (candidate.ownerKind == ShortcutOwnerKind::Client) {
            return ArbitrationStatus::ConflictWithExistingClient;
        }
        (void)registry.revokeShortcut(callerBrokerBadge, existing.shortcutId);
        if (!registry.insertConsented(callerBrokerBadge, candidate)) {
            (void)registry.insertConsented(callerBrokerBadge, existing);
            return ArbitrationStatus::RejectedInvalidChord;
        }
        outPreemptedId = existing.shortcutId;
        return ArbitrationStatus::PreemptedClientForSystem;
    }
};

} // namespace dreadnought::isolation
