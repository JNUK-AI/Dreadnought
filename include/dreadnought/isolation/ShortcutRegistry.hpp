#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

/// @brief Client session isolation, exclusive input focus, and brokered global shortcuts.
namespace dreadnought::isolation {

/// @brief Maximum active global shortcut bindings stored in `ShortcutRegistry`.
/// @satisfies REQ-DS-002-04
inline constexpr size_t kMaxShortcuts = 32U;

/// @brief Privilege class of the registrant owning a global shortcut binding.
/// @satisfies REQ-DS-002-04
enum class ShortcutOwnerKind : uint8_t {
    /// @brief Regular user-consented client registration.
    Client = 0U,
    /// @brief Privileged window manager system chord.
    WindowManager = 1U,
};

/// @brief Modifier mask and non-zero key code identifying one shortcut chord.
/// @satisfies REQ-DS-002-04
struct ShortcutChord {
    /// @brief Non-zero modifier bitmask for the chord.
    uint32_t modifiers { 0U };
    /// @brief Non-zero primary key code for the chord.
    uint32_t keyCode { 0U };
};

/// @brief Validate that a shortcut chord specifies both modifiers and a key code.
/// @param chord Candidate shortcut chord.
/// @return True when both `modifiers` and `keyCode` are non-zero.
/// @satisfies REQ-DS-002-04
[[nodiscard]] constexpr bool isValidChord(const ShortcutChord& chord) noexcept
{
    return (chord.modifiers != 0U) && (chord.keyCode != 0U);
}

/// @brief Consented global shortcut record owned by one client or window manager.
/// @satisfies REQ-DS-002-04
struct ShortcutBinding {
    /// @brief Non-zero unique shortcut identifier.
    uint32_t shortcutId { 0U };
    /// @brief Authenticated badge identifier receiving activation notifications.
    uint64_t ownerBadge { 0ULL };
    /// @brief Privilege class controlling arbitration priority.
    ShortcutOwnerKind ownerKind { ShortcutOwnerKind::Client };
    /// @brief Modifier and key combination triggering this binding.
    ShortcutChord chord { };
    /// @brief True when the user explicitly approved this binding.
    bool consented { false };
    /// @brief True when this table slot holds an active binding.
    bool active { false };
};

/// @brief Privileged broker registry storing consented global shortcut bindings.
/// @satisfies REQ-DS-002-04
class ShortcutRegistry final {
public:
    /// @brief Construct a shortcut registry bound to one privileged broker badge.
    /// @param brokerBadge Non-zero badge identifier authorised to mutate bindings.
    explicit constexpr ShortcutRegistry(uint64_t brokerBadge) noexcept
        : m_brokerBadge(brokerBadge)
    {
    }

    /// @brief Insert one user-consented binding when presented by the authorised broker.
    /// @param callerBrokerBadge Badge identifier of the invoking shortcut broker.
    /// @param binding Candidate binding with unique identifier and chord.
    /// @return True when stored cleanly in the registry.
    [[nodiscard]] constexpr bool insertConsented(uint64_t callerBrokerBadge, const ShortcutBinding& binding) noexcept
    {
        if (!isAuthorisedBroker(callerBrokerBadge) || !isValidBinding(binding)) {
            return false;
        }
        if ((findById(binding.shortcutId) < kMaxShortcuts) || (findChordIndex(binding.chord) < kMaxShortcuts)) {
            return false;
        }
        const size_t freeIdx = findFreeSlot();
        if (freeIdx >= kMaxShortcuts) {
            return false;
        }
        ShortcutBinding stored = binding;
        stored.active          = true;
        m_bindings[freeIdx]    = stored;
        ++m_activeCount;
        return true;
    }

    /// @brief Remove one active shortcut binding when presented by the authorised broker.
    /// @param callerBrokerBadge Badge identifier of the invoking shortcut broker.
    /// @param shortcutId Non-zero identifier of the binding to revoke.
    /// @return True when an active binding was removed.
    [[nodiscard]] constexpr bool revokeShortcut(uint64_t callerBrokerBadge, uint32_t shortcutId) noexcept
    {
        if (!isAuthorisedBroker(callerBrokerBadge)) {
            return false;
        }
        const size_t idx = findById(shortcutId);
        if (idx >= kMaxShortcuts) {
            return false;
        }
        m_bindings[idx] = ShortcutBinding { };
        --m_activeCount;
        return true;
    }

    /// @brief Look up the single active binding matching `chord`.
    /// @param chord Shortcut chord to match.
    /// @param outBinding Destination record written when found.
    /// @return True when an active binding matches `chord`.
    [[nodiscard]] constexpr bool findByChord(const ShortcutChord& chord, ShortcutBinding& outBinding) const noexcept
    {
        const size_t idx = findChordIndex(chord);
        if (idx >= kMaxShortcuts) {
            return false;
        }
        outBinding = m_bindings[idx];
        return true;
    }

    /// @brief Return count of active global shortcut bindings.
    /// @return Active binding count bounded by `kMaxShortcuts`.
    [[nodiscard]] constexpr size_t activeCount() const noexcept
    {
        return m_activeCount;
    }

    /// @brief Return authorised broker badge identifier for this registry.
    /// @return Non-zero broker badge, or `0` when unconfigured.
    [[nodiscard]] constexpr uint64_t brokerBadge() const noexcept
    {
        return m_brokerBadge;
    }

private:
    /// @brief Test if the caller badge matches the configured non-zero broker badge.
    /// @param callerBrokerBadge Badge identifier to compare.
    /// @return True when caller is the authorised broker.
    [[nodiscard]] constexpr bool isAuthorisedBroker(uint64_t callerBrokerBadge) const noexcept
    {
        return (m_brokerBadge != 0ULL) && (callerBrokerBadge == m_brokerBadge);
    }

    /// @brief Check structural validity and user consent of a candidate binding.
    /// @param binding Candidate binding to check.
    /// @return True when identifier, badge, chord, and consent are valid.
    [[nodiscard]] static constexpr bool isValidBinding(const ShortcutBinding& binding) noexcept
    {
        const bool ownerKindOk = (binding.ownerKind == ShortcutOwnerKind::Client)
            || (binding.ownerKind == ShortcutOwnerKind::WindowManager);
        return ownerKindOk && (binding.consented) && (binding.shortcutId != 0U) && (binding.ownerBadge != 0ULL)
            && isValidChord(binding.chord);
    }

    /// @brief Return slot index of `shortcutId`, or `kMaxShortcuts` when absent.
    /// @param shortcutId Identifier to locate.
    /// @return Matching slot index or `kMaxShortcuts`.
    [[nodiscard]] constexpr size_t findById(uint32_t shortcutId) const noexcept
    {
        for (size_t i = 0U; i < kMaxShortcuts; ++i) {
            if ((m_bindings[i].active) && (m_bindings[i].shortcutId == shortcutId)) {
                return i;
            }
        }
        return kMaxShortcuts;
    }

    /// @brief Return slot index matching `chord`, or `kMaxShortcuts` when absent.
    /// @param chord Shortcut chord to locate.
    /// @return Matching slot index or `kMaxShortcuts`.
    [[nodiscard]] constexpr size_t findChordIndex(const ShortcutChord& chord) const noexcept
    {
        for (size_t i = 0U; i < kMaxShortcuts; ++i) {
            const ShortcutBinding& entry = m_bindings[i];
            if ((entry.active) && (entry.chord.modifiers == chord.modifiers)
                && (entry.chord.keyCode == chord.keyCode)) {
                return i;
            }
        }
        return kMaxShortcuts;
    }

    /// @brief Return first unoccupied slot index, or `kMaxShortcuts` when full.
    /// @return Free slot index or `kMaxShortcuts`.
    [[nodiscard]] constexpr size_t findFreeSlot() const noexcept
    {
        for (size_t i = 0U; i < kMaxShortcuts; ++i) {
            if (!m_bindings[i].active) {
                return i;
            }
        }
        return kMaxShortcuts;
    }

    /// @brief Authorised shortcut broker badge identifier.
    uint64_t m_brokerBadge { 0ULL };
    /// @brief Fixed table of active consented shortcut bindings.
    std::array<ShortcutBinding, kMaxShortcuts> m_bindings { };
    /// @brief Count of active slots inside `m_bindings`.
    size_t m_activeCount { 0U };
};

} // namespace dreadnought::isolation
