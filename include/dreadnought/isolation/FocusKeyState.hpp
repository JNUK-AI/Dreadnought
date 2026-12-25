#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

/// @brief Client session isolation, exclusive input focus, and brokered global shortcuts.
namespace dreadnought::isolation {

/// @brief Maximum simultaneously pressed keys tracked per focused surface.
/// @satisfies REQ-DS-002-07
inline constexpr size_t kMaxPressedKeys = 16U;

/// @brief Batch of synthetic key-up codes emitted when focus leaves a surface.
/// @satisfies REQ-DS-002-07
struct KeyReleaseBatch {
    /// @brief Surface identifier losing input focus.
    uint32_t outgoingSurfaceId { 0U };
    /// @brief Number of valid entries in `keyCodes`.
    size_t count { 0U };
    /// @brief Key codes requiring synthetic release delivery.
    std::array<uint32_t, kMaxPressedKeys> keyCodes { };
};

/// @brief Bounded pressed-key tracker clearing outgoing state on focus loss.
/// @satisfies REQ-DS-002-07
class FocusKeyState final {
public:
    /// @brief Construct an empty pressed-key state tracker.
    constexpr FocusKeyState() noexcept = default;

    /// @brief Record one pressed key on the currently focused surface.
    /// @param surfaceId Surface identifier associated with the key press.
    /// @param keyCode Non-zero key code to mark pressed.
    /// @return True when tracked, or false on mismatch, zero key, or full capacity.
    [[nodiscard]] constexpr bool recordKeyDown(uint32_t surfaceId, uint32_t keyCode) noexcept
    {
        if ((surfaceId == 0U) || (surfaceId != m_focusedSurfaceId) || (keyCode == 0U)) {
            return false;
        }
        if (findKeySlot(keyCode) < kMaxPressedKeys) {
            return true;
        }
        const size_t freeIdx = findKeySlot(0U);
        if (freeIdx >= kMaxPressedKeys) {
            return false;
        }
        m_keys[freeIdx] = keyCode;
        ++m_pressedCount;
        return true;
    }

    /// @brief Clear one pressed key on the currently focused surface.
    /// @param surfaceId Surface identifier associated with the key release.
    /// @param keyCode Non-zero key code to release.
    /// @return True when an active key entry was removed.
    [[nodiscard]] constexpr bool recordKeyUp(uint32_t surfaceId, uint32_t keyCode) noexcept
    {
        if ((surfaceId == 0U) || (surfaceId != m_focusedSurfaceId) || (keyCode == 0U)) {
            return false;
        }
        const size_t idx = findKeySlot(keyCode);
        if (idx >= kMaxPressedKeys) {
            return false;
        }
        m_keys[idx] = 0U;
        --m_pressedCount;
        return true;
    }

    /// @brief Clear all pressed keys on the outgoing surface and switch focus target.
    /// @param nextSurfaceId Incoming surface identifier, or `0` to clear focus.
    /// @return Batch listing every key code cleared from the outgoing surface.
    [[nodiscard]] constexpr KeyReleaseBatch releaseAllForFocusLoss(uint32_t nextSurfaceId) noexcept
    {
        KeyReleaseBatch batch { };
        batch.outgoingSurfaceId = m_focusedSurfaceId;
        for (size_t i = 0U; i < kMaxPressedKeys; ++i) {
            if (m_keys[i] != 0U) {
                batch.keyCodes[batch.count] = m_keys[i];
                ++batch.count;
                m_keys[i] = 0U;
            }
        }
        m_pressedCount     = 0U;
        m_focusedSurfaceId = nextSurfaceId;
        return batch;
    }

    /// @brief Return count of keys currently held on the focused surface.
    /// @return Pressed key count bounded by `kMaxPressedKeys`.
    [[nodiscard]] constexpr size_t pressedCount() const noexcept
    {
        return m_pressedCount;
    }

    /// @brief Return identifier of the surface currently owning pressed key state.
    /// @return Focused surface identifier, or `0` when unfocused.
    [[nodiscard]] constexpr uint32_t focusedSurfaceId() const noexcept
    {
        return m_focusedSurfaceId;
    }

private:
    /// @brief Locate a slot holding `targetKey` (or `0` for an empty slot).
    /// @param targetKey Key value to search inside `m_keys`.
    /// @return Matching slot index, or `kMaxPressedKeys` when absent.
    [[nodiscard]] constexpr size_t findKeySlot(uint32_t targetKey) const noexcept
    {
        for (size_t i = 0U; i < kMaxPressedKeys; ++i) {
            if (m_keys[i] == targetKey) {
                return i;
            }
        }
        return kMaxPressedKeys;
    }

    /// @brief Fixed array of pressed non-zero key codes (`0` denotes empty).
    std::array<uint32_t, kMaxPressedKeys> m_keys { };
    /// @brief Number of occupied slots inside `m_keys`.
    size_t m_pressedCount { 0U };
    /// @brief Surface identifier owning the active key state.
    uint32_t m_focusedSurfaceId { 0U };
};

} // namespace dreadnought::isolation
