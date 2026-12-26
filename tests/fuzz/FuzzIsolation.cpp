#include "dreadnought/isolation/CapabilityDescriptor.hpp"
#include "dreadnought/isolation/SurfaceRegistry.hpp"

#include <cassert>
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
    desc.kind = static_cast<dreadnought::isolation::ObjectKind>(data[32] % 8U);

    uint64_t callerBadge = 0ULL;
    std::memcpy(&callerBadge, data + 24U, sizeof(callerBadge));

    dreadnought::isolation::SurfaceRegistry registry { };
    dreadnought::isolation::CapabilityDescriptor created { };
    assert(registry.createSurface(101ULL, dreadnought::isolation::kAllRightsMask, created)
        == dreadnought::isolation::AccessResult::Ok);

    // Forged raw descriptors with zero authTag must never validate or grant access.
    dreadnought::isolation::SurfaceId surfId = 0U;
    assert(!dreadnought::isolation::validateDescriptor(desc, callerBadge, dreadnought::isolation::kRightRead));
    assert(registry.authoriseAccess(desc, callerBadge, dreadnought::isolation::kRightRead, surfId)
        != dreadnought::isolation::AccessResult::Ok);

    // Cross-client access using an authentic descriptor must always fail.
    if (callerBadge != 101ULL) {
        assert(registry.authoriseAccess(created, callerBadge, dreadnought::isolation::kRightRead, surfId)
            != dreadnought::isolation::AccessResult::Ok);
    }

    // Attenuated child rights must never exceed parent rights.
    dreadnought::isolation::CapabilityDescriptor child { };
    const uint32_t reqRights = desc.rights & dreadnought::isolation::kAllRightsMask;
    if (dreadnought::isolation::attenuateRights(created, reqRights, child)) {
        assert((child.rights & ~created.rights) == 0U);
        assert(dreadnought::isolation::validateDescriptor(child, 101ULL, reqRights));
    }
    return 0;
}
