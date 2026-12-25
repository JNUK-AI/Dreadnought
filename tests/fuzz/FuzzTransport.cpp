#include "dreadnought/isolation/CapabilityDescriptor.hpp"
#include "dreadnought/transport/ControlEndpoint.hpp"
#include "dreadnought/transport/DamageAccumulator.hpp"
#include "dreadnought/transport/SharedBuffer.hpp"
#include "dreadnought/transport/SubRegionArena.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

/// @brief Bounded libFuzzer entry point exercising arena, damage, shared buffer, and control endpoint.
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    if (size < 32U) {
        return 0;
    }
    uint32_t x = 0U;
    uint32_t y = 0U;
    uint32_t w = 0U;
    uint32_t h = 0U;
    std::memcpy(&x, data + 0U, sizeof(x));
    std::memcpy(&y, data + 4U, sizeof(y));
    std::memcpy(&w, data + 8U, sizeof(w));
    std::memcpy(&h, data + 12U, sizeof(h));

    dreadnought::transport::DamageAccumulator acc { };
    (void)acc.recordRect(x, y, w, h);

    dreadnought::transport::SubRegionArena arena { };
    if (arena.init(1U, 4096U)) {
        dreadnought::transport::ArenaSlice s1 { };
        dreadnought::transport::ArenaSlice s2 { };
        if (arena.allocateSlice(w, s1)) {
            (void)arena.allocateSlice(h, s2);
            (void)arena.releaseSlice(s1.sliceId);
        }
    }

    std::array<uint8_t, 256U> backing { };
    dreadnought::transport::SharedBuffer buffer { };
    dreadnought::transport::SharedBufferDesc desc { };
    desc.regionId    = 1U;
    desc.widthPx     = (w % 8U) + 1U;
    desc.heightPx    = (h % 8U) + 1U;
    desc.strideBytes = desc.widthPx * 4U;
    desc.byteOffset  = (x % 4U) * 4U;
    desc.format      = dreadnought::transport::PixelFormat::A8R8G8B8;
    desc.accessMode  = dreadnought::transport::BufferAccessMode::ReadWrite;
    if (buffer.bind(desc, backing)) {
        (void)buffer.writePixel32(x, y, w);
        (void)buffer.sealReadOnly();
    }

    dreadnought::transport::ControlEndpoint ep { 1U };
    dreadnought::transport::IpcEnvelope env { };
    std::memcpy(env.rawHeader.data(), data, env.rawHeader.size());
    dreadnought::isolation::CapabilityDescriptor cap { };
    dreadnought::transport::DecodedControlRequest req { };
    (void)ep.dispatchControlMessage(env, cap, (data[16] & 1U) != 0U, req);
    return 0;
}
