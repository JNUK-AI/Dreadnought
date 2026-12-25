#pragma once

#include "dreadnought/isolation/InputFocusRouter.hpp"
#include "dreadnought/isolation/ShortcutRegistry.hpp"

#include <cstdint>

/// @brief Client session isolation, exclusive input focus, and brokered global shortcuts.
namespace dreadnought::isolation {

/// @brief Privacy-preserving shortcut activation notice containing zero raw input fields.
/// @satisfies REQ-DS-002-05
struct ShortcutActivation {
    /// @brief True when a registered global shortcut matched the input event.
    bool matched { false };
    /// @brief Badge identifier of the client receiving the activation notice.
    uint64_t targetBadge { 0ULL };
    /// @brief Registered shortcut identifier activated without exposing raw keys.
    uint32_t shortcutId { 0U };
};

/// @brief Combined outcome separating shortcut activations from raw surface delivery.
/// @satisfies REQ-DS-002-05
struct DispatchOutcome {
    /// @brief Privacy-preserving shortcut notification emitted on chord match.
    ShortcutActivation activation { };
    /// @brief True when the raw event routed to the focused surface instead.
    bool rawDelivered { false };
    /// @brief Raw focus routing result when no shortcut intercepted the event.
    FocusDelivery rawDelivery { };
};

/// @brief Dispatcher emitting shortcut activations without exposing unrelated raw input.
/// @satisfies REQ-DS-002-05
class ShortcutDispatcher final {
public:
    /// @brief Construct a stateless shortcut and focus dispatcher.
    constexpr ShortcutDispatcher() noexcept = default;

    /// @brief Intercept registered shortcut chords or route raw events to focus.
    /// @param registry Privileged registry of active global shortcuts.
    /// @param router Exclusive single-surface raw input focus router.
    /// @param event Incoming raw keyboard or pointer input event.
    /// @param modifiers Active modifier bitmask for chord matching.
    /// @return Outcome emitting either one shortcut activation or one raw delivery.
    [[nodiscard]] constexpr DispatchOutcome dispatchInput(const ShortcutRegistry& registry, InputFocusRouter& router,
        const RawInputEvent& event, uint32_t modifiers) const noexcept
    {
        DispatchOutcome outcome { };
        if ((event.kind == InputEventKind::KeyDown) && (modifiers != 0U) && (event.keyCode != 0U)) {
            const ShortcutChord chord { modifiers, event.keyCode };
            ShortcutBinding binding { };
            if (registry.findByChord(chord, binding)) {
                outcome.activation.matched     = true;
                outcome.activation.targetBadge = binding.ownerBadge;
                outcome.activation.shortcutId  = binding.shortcutId;
                outcome.rawDelivered           = false;
                return outcome;
            }
        }
        outcome.rawDelivery  = router.routeRawEvent(event);
        outcome.rawDelivered = outcome.rawDelivery.delivered;
        return outcome;
    }
};

} // namespace dreadnought::isolation
