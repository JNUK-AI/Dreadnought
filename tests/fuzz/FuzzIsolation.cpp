#include "dreadnought/isolation/CapabilityDescriptor.hpp"
#include "dreadnought/isolation/SurfaceRegistry.hpp"

#include <cstddef>
#include <cstdint>
#include <cstring>

/// @brief Bounded libFuzzer entry point exercising capability validation and surface access checks.
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    if (size < 33U) {
        return 0;
    }
    dreadnought::isolation::CapabilityDescriptor desc { };
    std::memcpy(&desc.slotIndex, data, sizeof(desc.slotIndex));
    std::memcpy(&desc.generation, data + 4U, sizeof(desc.generation));
    std::memcpy(&desc.ownerBadge, data + 12U, sizeof(desc.ownerBadge));
    std::memcpy(&desc.rights, data + 20U, sizeof(desc.rights));
    desc.kind = static_cast<dreadnought::isolation::ObjectKind>(data[32] % 6U);

    uint64_t callerBadge = 0ULL;
    std::memcpy(&callerBadge, data + 24U, sizeof(callerBadge));

    dreadnought::isolation::SurfaceRegistry registry { };
    dreadnought::isolation::CapabilityDescriptor created { };
    if (registry.createSurface(101ULL, dreadnought::isolation::kAllRightsMask, created)
        == dreadnought::isolation::AccessResult::Ok) {
        dreadnought::isolation::SurfaceId surfId = 0U;
        (void)registry.authoriseAccess(desc, callerBadge, dreadnought::isolation::kRightRead, surfId);
        (void)dreadnought::isolation::validateDescriptor(desc, callerBadge, dreadnought::isolation::kRightRead);
        dreadnought::isolation::CapabilityDescriptor child { };
        (void)dreadnought::isolation::attenuateRights(desc, dreadnought::isolation::kRightRead, child);
    }
    return 0;
}
