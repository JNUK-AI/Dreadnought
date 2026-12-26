#pragma once

#include "dreadnought/isolation/CapabilityDescriptor.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

/// @brief Client session isolation, exclusive input focus, and brokered global shortcuts.
namespace dreadnought::isolation {

/// @brief Maximum concurrent active surfaces tracked by `SurfaceRegistry`.
/// @satisfies REQ-DS-002-02
inline constexpr size_t kMaxSurfaces = 32U;

/// @brief Non-zero numeric identifier of one registered client surface.
/// @satisfies REQ-DS-002-02
using SurfaceId = uint32_t;

/// @brief Explicit outcome code returned by `SurfaceRegistry` lookups and mutations.
/// @satisfies REQ-DS-002-02
enum class AccessResult : uint8_t {
    /// @brief Operation satisfied ownership, generation, and rights checks.
    Ok = 0U,
    /// @brief Supplied descriptor failed structural or generation validation.
    InvalidDescriptor = 1U,
    /// @brief Surface slot is empty or destroyed.
    UnknownSurface = 2U,
    /// @brief Caller badge does not match the surface owner badge.
    DeniedCrossClient = 3U,
    /// @brief Descriptor lacks one or more requested permission bits.
    InsufficientRights = 4U,
    /// @brief Active surface table reached `kMaxSurfaces`.
    CapacityExhausted = 5U,
};

/// @brief Slot record storing one active surface capability descriptor.
/// @satisfies REQ-DS-002-02
struct SurfaceEntry {
    /// @brief Authoritative root capability descriptor for the surface.
    CapabilityDescriptor descriptor { };
    /// @brief True when this table slot contains an active surface.
    bool active { false };
};

/// @brief Bounded registry enforcing owner-badge isolation across client surfaces.
/// @satisfies REQ-DS-002-02
class SurfaceRegistry final {
public:
    /// @brief Construct an empty surface registry.
    constexpr SurfaceRegistry() noexcept = default;

    /// @brief Allocate a new surface owned strictly by `ownerBadge`.
    /// @param ownerBadge Non-zero authenticated badge of the owning client.
    /// @param rights Non-zero initial permission mask within `kAllRightsMask`.
    /// @param outDescriptor Destination root descriptor written on success.
    /// @return `AccessResult::Ok` on success, or an explicit rejection code.
    [[nodiscard]] constexpr AccessResult createSurface(
        uint64_t ownerBadge, uint32_t rights, CapabilityDescriptor& outDescriptor) noexcept
    {
        if ((ownerBadge == 0ULL) || (rights == 0U) || ((rights & ~kAllRightsMask) != 0U)) {
            return AccessResult::InvalidDescriptor;
        }
        const size_t freeIdx = findFreeSlot();
        if (freeIdx >= kMaxSurfaces) {
            return AccessResult::CapacityExhausted;
        }
        ++m_nextGeneration;
        const CapabilityDescriptor root
            = mintDescriptor(static_cast<uint32_t>(freeIdx), m_nextGeneration, ownerBadge, rights, ObjectKind::Surface);
        m_entries[freeIdx] = SurfaceEntry { root, true };
        ++m_activeCount;
        outDescriptor = root;
        return AccessResult::Ok;
    }

    /// @brief Check caller identity, slot generation, and permission bits for one surface.
    /// @param descriptor Presented capability descriptor referencing the target surface.
    /// @param callerBadge Authenticated badge identifier of the requesting caller.
    /// @param requiredRights Non-zero rights required for the operation.
    /// @param outSurfaceId Destination non-zero surface identifier on success.
    /// @return `AccessResult::Ok` when authorised, or an explicit denial code.
    [[nodiscard]] constexpr AccessResult authoriseAccess(const CapabilityDescriptor& descriptor, uint64_t callerBadge,
        uint32_t requiredRights, SurfaceId& outSurfaceId) const noexcept
    {
        if ((descriptor.kind != ObjectKind::Surface) || (descriptor.slotIndex >= kMaxSurfaces)) {
            return AccessResult::InvalidDescriptor;
        }
        if ((descriptor.generation == 0ULL) || (descriptor.ownerBadge == 0ULL)) {
            return AccessResult::InvalidDescriptor;
        }
        if (callerBadge != descriptor.ownerBadge) {
            return AccessResult::DeniedCrossClient;
        }
        if (!validateDescriptor(descriptor, callerBadge, requiredRights)) {
            return AccessResult::InsufficientRights;
        }
        const SurfaceEntry& entry = m_entries[descriptor.slotIndex];
        if (!entry.active) {
            return AccessResult::UnknownSurface;
        }
        if (descriptor.generation != entry.descriptor.generation) {
            return AccessResult::InvalidDescriptor;
        }
        if (callerBadge != entry.descriptor.ownerBadge) {
            return AccessResult::DeniedCrossClient;
        }
        if ((entry.descriptor.rights & requiredRights) != requiredRights) {
            return AccessResult::InsufficientRights;
        }
        outSurfaceId = static_cast<SurfaceId>(descriptor.slotIndex + 1U);
        return AccessResult::Ok;
    }

    /// @brief Destroy an active surface when the caller holds manage permission.
    /// @param descriptor Capability descriptor referencing the surface.
    /// @param callerBadge Authenticated badge identifier of the requesting caller.
    /// @return `AccessResult::Ok` when destroyed, or an explicit denial code.
    [[nodiscard]] constexpr AccessResult destroySurface(
        const CapabilityDescriptor& descriptor, uint64_t callerBadge) noexcept
    {
        SurfaceId surfaceId { 0U };
        const AccessResult check = authoriseAccess(descriptor, callerBadge, kRightManage, surfaceId);
        if (check != AccessResult::Ok) {
            return check;
        }
        m_entries[descriptor.slotIndex] = SurfaceEntry { };
        --m_activeCount;
        return AccessResult::Ok;
    }

    /// @brief Test if a numeric surface identifier maps to an active slot.
    /// @param surfaceId One-based surface identifier returned by `authoriseAccess`.
    /// @return True when the referenced slot is active.
    [[nodiscard]] constexpr bool isActiveSurface(SurfaceId surfaceId) const noexcept
    {
        if ((surfaceId == 0U) || (static_cast<size_t>(surfaceId) > kMaxSurfaces)) {
            return false;
        }
        return m_entries[static_cast<size_t>(surfaceId) - 1U].active;
    }

    /// @brief Return count of active surfaces inside the registry.
    /// @return Active surface count bounded by `kMaxSurfaces`.
    [[nodiscard]] constexpr size_t activeCount() const noexcept
    {
        return m_activeCount;
    }

private:
    /// @brief Return first free slot index, or `kMaxSurfaces` when full.
    /// @return Free slot index or `kMaxSurfaces`.
    [[nodiscard]] constexpr size_t findFreeSlot() const noexcept
    {
        for (size_t i = 0U; i < kMaxSurfaces; ++i) {
            if (!m_entries[i].active) {
                return i;
            }
        }
        return kMaxSurfaces;
    }

    /// @brief Fixed table of active surface entries.
    std::array<SurfaceEntry, kMaxSurfaces> m_entries { };
    /// @brief Count of occupied slots inside `m_entries`.
    size_t m_activeCount { 0U };
    /// @brief Monotonic generation counter assigned on surface creation.
    uint64_t m_nextGeneration { 0ULL };
};

} // namespace dreadnought::isolation
