#include "dreadnought/isolation/CapabilityDescriptor.hpp"
#include "dreadnought/transport/ControlEndpoint.hpp"
#include "dreadnought/transport/DamageAccumulator.hpp"
#include "dreadnought/transport/SharedBuffer.hpp"
#include "dreadnought/transport/SubRegionArena.hpp"

#include <array>
#include <cassert>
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
    (void)acc.recordRect(x % 1024U, y % 1024U, (w % 128U) + 1U, (h % 128U) + 1U);
    (void)acc.recordRect(((x % 1024U) + 32U) % 1024U, ((y % 1024U) + 32U) % 1024U, (w % 128U) + 1U, (h % 128U) + 1U);
    for (size_t i = 0U; i < acc.rectCount(); ++i) {
        dreadnought::transport::DamageRect a { };
        assert(acc.rectAt(i, a));
        for (size_t j = i + 1U; j < acc.rectCount(); ++j) {
            dreadnought::transport::DamageRect b { };
            assert(acc.rectAt(j, b));
            const bool disjoint = ((a.x + a.width) <= b.x) || ((b.x + b.width) <= a.x) || ((a.y + a.height) <= b.y)
                || ((b.y + b.height) <= a.y);
            assert(disjoint);
        }
    }

    dreadnought::transport::SubRegionArena arena { };
    if (arena.init(1U, 4096U)) {
        dreadnought::transport::ArenaSlice s1 { };
        dreadnought::transport::ArenaSlice s2 { };
        const uint32_t reqA = (w % 512U) + 1U;
        const uint32_t reqB = (h % 512U) + 1U;
        if (arena.allocateSlice(reqA, s1)) {
            assert(arena.usedBytes() <= arena.capacityBytes());
            assert(arena.releaseSlice(s1.sliceId));
            if (arena.allocateSlice(reqB, s2)) {
                assert(arena.usedBytes() <= arena.capacityBytes());
            }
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
        assert(buffer.sealReadOnly());
        assert(!buffer.writePixel32(0U, 0U, 0x11223344U));
        assert(!buffer.bind(desc, backing));
    }

    dreadnought::transport::ControlEndpoint ep { 1U };
    dreadnought::transport::IpcEnvelope env { };
    std::memcpy(env.rawHeader.data(), data, env.rawHeader.size());
    env.senderBadge = (static_cast<uint64_t>(data[16]) << 8U) | 1ULL;
    env.senderTid   = 10ULL;
    env.senderTgid  = 20ULL;
    const auto cap  = dreadnought::isolation::mintDescriptor(0U, 1ULL, env.senderBadge,
        dreadnought::isolation::kRightRead | dreadnought::isolation::kRightWrite,
        static_cast<dreadnought::isolation::ObjectKind>(data[17] % 8U));
    dreadnought::transport::DecodedControlRequest req { };
    (void)ep.dispatchControlMessage(env, cap, (data[18] & 1U) != 0U, req);
    return 0;
}
