// @esbmc-extra-flags: --unwind 4 --overflow-check --unsigned-overflow-check
// @esbmc-no-irep2-adjust
#include "dreadnought/transport/SharedBuffer.hpp"

#include <array>
#include <assert.h>
#include <span>
#include <stdint.h>

extern "C" uint32_t __VERIFIER_nondet_uint(void);

using dreadnought::transport::BufferAccessMode;
using dreadnought::transport::kMaxSharedRegionBytes;
using dreadnought::transport::PixelFormat;
using dreadnought::transport::SharedBuffer;
using dreadnought::transport::SharedBufferDesc;

int main()
{
    alignas(8) std::array<uint8_t, 64U> backing { };
    const std::span<uint8_t> span(backing.data(), backing.size());

    SharedBufferDesc probeDesc { };
    probeDesc.regionId    = 1U;
    probeDesc.widthPx     = 4U;
    probeDesc.heightPx    = 4U;
    probeDesc.strideBytes = __VERIFIER_nondet_uint();
    probeDesc.byteOffset  = __VERIFIER_nondet_uint();
    probeDesc.format      = PixelFormat::A8R8G8B8;
    probeDesc.accessMode  = BufferAccessMode::ReadWrite;

    SharedBuffer probe { };
    if (probe.bind(probeDesc, span)) {
        assert((probeDesc.strideBytes & 3U) == 0U);
        assert(probeDesc.strideBytes >= 16U);
        assert((probeDesc.byteOffset & 3U) == 0U);
        assert(probe.byteLength() <= span.size());
        assert(probe.byteLength() <= kMaxSharedRegionBytes);
    }

    const SharedBufferDesc validDesc {
        2U, 4U, 4U, 16U, 0U, PixelFormat::A8R8G8B8, BufferAccessMode::ReadWrite
    };
    SharedBuffer buffer { };
    assert(buffer.bind(validDesc, span));

    const uint32_t pixel = __VERIFIER_nondet_uint();
    const uint32_t oobX  = __VERIFIER_nondet_uint() | 4U;
    assert(buffer.writePixel32(2U, 3U, pixel));
    uint32_t readBack = 0U;
    assert(buffer.readPixel32(2U, 3U, readBack));
    assert(readBack == pixel);
    assert(!buffer.writePixel32(oobX, 0U, pixel));

    assert(buffer.sealReadOnly());
    assert(!buffer.writePixel32(0U, 0U, pixel));
    uint32_t sealedRead = 0U;
    assert(buffer.readPixel32(2U, 3U, sealedRead));
    assert(sealedRead == pixel);

#ifdef DREADNOUGHT_BMC_VACUITY_PROBE
    __ESBMC_assert(0, "VANGUARD_VACUITY_PROBE");
#endif
    return 0;
}
