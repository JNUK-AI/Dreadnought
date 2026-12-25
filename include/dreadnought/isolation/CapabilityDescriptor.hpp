#pragma once

#include <cstdint>

/// @brief Client session isolation, exclusive input focus, and brokered global shortcuts.
namespace dreadnought::isolation {

/// @brief Object category referenced by one capability descriptor.
/// @satisfies REQ-DS-002-01
enum class ObjectKind : uint8_t {
    /// @brief Uninitialised or revoked object kind.
    Invalid = 0U,
    /// @brief Client-owned display surface.
    Surface = 1U,
    /// @brief Shared-memory pixel buffer object.
    Buffer = 2U,
    /// @brief Display output endpoint.
    Output = 3U,
    /// @brief Consented global shortcut binding.
    Shortcut = 4U,
    /// @brief Privileged display calibrator capability.
    Calibrator = 5U,
};

/// @brief Permission bit granting read access to a referenced object.
/// @satisfies REQ-DS-002-01
inline constexpr uint32_t kRightRead = 1U << 0U;

/// @brief Permission bit granting write access to a referenced object.
/// @satisfies REQ-DS-002-01
inline constexpr uint32_t kRightWrite = 1U << 1U;

/// @brief Permission bit granting frame submission on a surface object.
/// @satisfies REQ-DS-002-01
inline constexpr uint32_t kRightSubmit = 1U << 2U;

/// @brief Permission bit granting management and destruction rights.
/// @satisfies REQ-DS-002-01
inline constexpr uint32_t kRightManage = 1U << 3U;

/// @brief Bitmask covering every defined capability permission bit.
/// @satisfies REQ-DS-002-01
inline constexpr uint32_t kAllRightsMask = kRightRead | kRightWrite | kRightSubmit | kRightManage;

/// @brief Unforgeable capability descriptor referencing one protocol object.
/// @satisfies REQ-DS-002-01
struct CapabilityDescriptor {
    /// @brief Zero-based table slot index inside the owning registry.
    uint32_t slotIndex { 0U };
    /// @brief Non-zero monotonic generation tag preventing stale slot reuse.
    uint64_t generation { 0ULL };
    /// @brief Kernel-stamped badge identifier of the owning client.
    uint64_t ownerBadge { 0ULL };
    /// @brief Subset of `kAllRightsMask` granted by this descriptor.
    uint32_t rights { 0U };
    /// @brief Protocol object kind addressed by this descriptor.
    ObjectKind kind { ObjectKind::Invalid };
};

/// @brief Validate descriptor integrity, caller identity, and required permission bits.
/// @param descriptor Candidate capability descriptor to check.
/// @param callerBadge Authenticated badge identifier of the requesting caller.
/// @param requiredRights Non-zero permission bits needed for the operation.
/// @return True when the descriptor authorises the caller for all required bits.
/// @satisfies REQ-DS-002-01
[[nodiscard]] constexpr bool validateDescriptor(
    const CapabilityDescriptor& descriptor, uint64_t callerBadge, uint32_t requiredRights) noexcept
{
    if ((descriptor.kind == ObjectKind::Invalid) || (descriptor.generation == 0ULL)) {
        return false;
    }
    if ((descriptor.ownerBadge == 0ULL) || (callerBadge != descriptor.ownerBadge)) {
        return false;
    }
    if ((descriptor.rights == 0U) || ((descriptor.rights & ~kAllRightsMask) != 0U)) {
        return false;
    }
    if ((requiredRights == 0U) || ((requiredRights & ~kAllRightsMask) != 0U)) {
        return false;
    }
    return (descriptor.rights & requiredRights) == requiredRights;
}

/// @brief Derive a child descriptor with strictly attenuated permission bits.
/// @param parent Existing valid parent capability descriptor.
/// @param requestedRights Non-zero subset of parent rights to grant.
/// @param outChild Destination descriptor populated on success.
/// @return True when monotonic rights attenuation succeeds.
/// @satisfies REQ-DS-002-01
[[nodiscard]] constexpr bool attenuateRights(
    const CapabilityDescriptor& parent, uint32_t requestedRights, CapabilityDescriptor& outChild) noexcept
{
    if (!validateDescriptor(parent, parent.ownerBadge, requestedRights)) {
        return false;
    }
    outChild        = parent;
    outChild.rights = requestedRights;
    return true;
}

} // namespace dreadnought::isolation
