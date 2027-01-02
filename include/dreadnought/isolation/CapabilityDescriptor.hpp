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
    /// @brief Exclusive authenticated window manager capability.
    WindowManager = 6U,
    /// @brief Privileged display server control capability.
    Control = 7U,
};

/// @brief Permission bit granting read access to a referenced object.
inline constexpr uint32_t kRightRead = 1U << 0U;

/// @brief Permission bit granting write access to a referenced object.
inline constexpr uint32_t kRightWrite = 1U << 1U;

/// @brief Permission bit granting frame submission on a surface object.
inline constexpr uint32_t kRightSubmit = 1U << 2U;

/// @brief Permission bit granting management and destruction rights.
inline constexpr uint32_t kRightManage = 1U << 3U;

/// @brief Bitmask covering every defined capability permission bit.
inline constexpr uint32_t kAllRightsMask = kRightRead | kRightWrite | kRightSubmit | kRightManage;

/// @brief Default domain-separated secret used for in-process capability tags.
inline constexpr uint64_t kDefaultCapabilitySecret = 0xD8EA941F7B23C651ULL;

#if defined(__clang__)
#define DREADNOUGHT_ALLOW_UNSIGNED_WRAP [[clang::no_sanitize("unsigned-integer-overflow")]]
#else
#define DREADNOUGHT_ALLOW_UNSIGNED_WRAP
#endif

/// @brief Compute a `64`-bit authentication tag binding all descriptor fields.
/// @param slotIndex Table slot index inside the owning registry.
/// @param generation Non-zero monotonic generation tag.
/// @param ownerBadge Kernel-stamped owner badge identifier.
/// @param rights Permission bitmask subset of `kAllRightsMask`.
/// @param kind Protocol object category.
/// @return Deterministic `64`-bit `SplitMix64` integrity tag.
/// @satisfies REQ-DS-002-01
[[nodiscard]] DREADNOUGHT_ALLOW_UNSIGNED_WRAP constexpr uint64_t computeCapabilityTag(
    uint32_t slotIndex, uint64_t generation, uint64_t ownerBadge, uint32_t rights, ObjectKind kind) noexcept
{
    uint64_t state = kDefaultCapabilitySecret ^ (static_cast<uint64_t>(slotIndex) * 0x9E3779B97F4A7C15ULL);
    state ^= (generation + 0xBF58476D1CE4E5B9ULL);
    state = (state ^ (state >> 30U)) * 0xBF58476D1CE4E5B9ULL;
    state ^= ownerBadge;
    state = (state ^ (state >> 27U)) * 0x94D049BB133111EBULL;
    state ^= (static_cast<uint64_t>(rights) << 8U) | static_cast<uint64_t>(kind);
    state              = (state ^ (state >> 30U)) * 0xBF58476D1CE4E5B9ULL;
    state              = (state ^ (state >> 27U)) * 0x94D049BB133111EBULL;
    const uint64_t tag = state ^ (state >> 31U);
    return (tag == 0ULL) ? 1ULL : tag;
}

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
    /// @brief Integrity tag authenticating every descriptor field against tampering.
    uint64_t authTag { 0ULL };
};

/// @brief Mint a tagged capability descriptor binding all fields against tampering.
/// @param slotIndex Table slot index inside the owning registry.
/// @param generation Non-zero monotonic generation tag.
/// @param ownerBadge Kernel-stamped owner badge identifier.
/// @param rights Permission bitmask subset of `kAllRightsMask`.
/// @param kind Protocol object category.
/// @return Sealed `CapabilityDescriptor` with valid `authTag`.
/// @satisfies REQ-DS-002-01
[[nodiscard]] constexpr CapabilityDescriptor mintDescriptor(
    uint32_t slotIndex, uint64_t generation, uint64_t ownerBadge, uint32_t rights, ObjectKind kind) noexcept
{
    return CapabilityDescriptor {
        slotIndex,
        generation,
        ownerBadge,
        rights,
        kind,
        computeCapabilityTag(slotIndex, generation, ownerBadge, rights, kind),
    };
}

/// @brief Validate descriptor integrity, caller identity, and required permission bits.
/// @param descriptor Candidate capability descriptor to check.
/// @param callerBadge Authenticated badge identifier of the requesting caller.
/// @param requiredRights Non-zero permission bits needed for the operation.
/// @return True when the descriptor authorises the caller for all required bits.
/// @satisfies REQ-DS-002-01
[[nodiscard]] constexpr bool validateDescriptor(
    const CapabilityDescriptor& descriptor, uint64_t callerBadge, uint32_t requiredRights) noexcept
{
    if ((descriptor.kind == ObjectKind::Invalid) || (descriptor.kind > ObjectKind::Control)
        || (descriptor.generation == 0ULL)) {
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
    const uint64_t expectedTag = computeCapabilityTag(
        descriptor.slotIndex, descriptor.generation, descriptor.ownerBadge, descriptor.rights, descriptor.kind);
    if ((descriptor.authTag == 0ULL) || (descriptor.authTag != expectedTag)) {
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
    outChild = mintDescriptor(parent.slotIndex, parent.generation, parent.ownerBadge, requestedRights, parent.kind);
    return true;
}

} // namespace dreadnought::isolation
