#pragma once

#include "dreadnought/isolation/FocusKeyState.hpp"

#include <cstddef>
#include <cstdint>

/// @brief Client session isolation, exclusive input focus, and brokered global shortcuts.
namespace dreadnought::isolation {

/// @brief Kind of raw input event delivered strictly to one focused surface.
/// @satisfies REQ-DS-002-03
enum class InputEventKind : uint8_t {
    /// @brief Physical keyboard key pressed down.
    KeyDown = 0U,
    /// @brief Physical keyboard key released.
    KeyUp = 1U,
    /// @brief Pointer movement in output coordinates.
    PointerMove = 2U,
    /// @brief Pointer button press or release.
    PointerButton = 3U,
};

/// @brief Raw keyboard or pointer input payload awaiting exclusive delivery.
/// @satisfies REQ-DS-002-03
struct RawInputEvent {
    /// @brief Event category selecting relevant fields.
    InputEventKind kind { InputEventKind::KeyDown };
    /// @brief Key or button code for discrete events.
    uint32_t keyCode { 0U };
    /// @brief Horizontal pointer position in pixels.
    int32_t pointerX { 0 };
    /// @brief Vertical pointer position in pixels.
    int32_t pointerY { 0 };
};

/// @brief Routing record describing exclusive delivery to one focused surface.
/// @satisfies REQ-DS-002-03
struct FocusDelivery {
    /// @brief True when a focused surface received the raw event.
    bool delivered { false };
    /// @brief Single surface identifier targeted by the event.
    uint32_t targetSurfaceId { 0U };
    /// @brief True when pressed-key tracking accepted discrete key transitions.
    bool keyStateAccepted { false };
    /// @brief Synthetic releases emitted during any preceding focus change.
    KeyReleaseBatch syntheticReleases { };
};

/// @brief Exclusive single-surface router for raw keyboard and pointer events.
/// @satisfies REQ-DS-002-03
class InputFocusRouter final {
public:
    /// @brief Construct an unfocused raw input router.
    constexpr InputFocusRouter() noexcept = default;

    /// @brief Release outgoing pressed keys before assigning a new focused surface.
    /// @param nextSurfaceId Incoming surface identifier, or `0` to clear focus.
    /// @return Synthetic key-release batch cleared from the outgoing surface.
    [[nodiscard]] constexpr KeyReleaseBatch setFocusedSurface(uint32_t nextSurfaceId) noexcept
    {
        if (nextSurfaceId == m_focusedSurfaceId) {
            return KeyReleaseBatch { };
        }
        const KeyReleaseBatch batch = m_keyState.releaseAllForFocusLoss(nextSurfaceId);
        m_focusedSurfaceId          = nextSurfaceId;
        return batch;
    }

    /// @brief Route one raw input event strictly to the currently focused surface.
    /// @param event Raw keyboard or pointer event to dispatch.
    /// @return Delivery record targeting zero or one surface identifier.
    [[nodiscard]] constexpr FocusDelivery routeRawEvent(const RawInputEvent& event) noexcept
    {
        FocusDelivery result { };
        if ((m_focusedSurfaceId == 0U) || (event.kind > InputEventKind::PointerButton)) {
            return result;
        }
        if (event.kind == InputEventKind::KeyDown) {
            result.keyStateAccepted = m_keyState.recordKeyDown(m_focusedSurfaceId, event.keyCode);
            result.delivered        = result.keyStateAccepted;
        } else if (event.kind == InputEventKind::KeyUp) {
            result.keyStateAccepted = m_keyState.recordKeyUp(m_focusedSurfaceId, event.keyCode);
            result.delivered        = result.keyStateAccepted;
        } else {
            result.keyStateAccepted = true;
            result.delivered        = true;
        }
        result.targetSurfaceId = result.delivered ? m_focusedSurfaceId : 0U;
        return result;
    }

    /// @brief Return identifier of the single surface holding raw input focus.
    /// @return Focused surface identifier, or `0` when unfocused.
    [[nodiscard]] constexpr uint32_t focusedSurface() const noexcept
    {
        return m_focusedSurfaceId;
    }

    /// @brief Return count of active pressed keys on the focused surface.
    /// @return Pressed key count bounded by `kMaxPressedKeys`.
    [[nodiscard]] constexpr size_t pressedKeyCount() const noexcept
    {
        return m_keyState.pressedCount();
    }

private:
    /// @brief Single focused surface identifier receiving raw input.
    uint32_t m_focusedSurfaceId { 0U };
    /// @brief Pressed-key tracker cleared on every focus transition.
    FocusKeyState m_keyState { };
};

} // namespace dreadnought::isolation
