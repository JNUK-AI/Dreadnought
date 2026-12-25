// @esbmc-extra-flags: --unwind 4
// @esbmc-no-irep2-adjust
#include "dreadnought/transport/MultiRegionBuffer.hpp"

#include <array>
#include <assert.h>
#include <stdint.h>

extern "C" uint32_t __VERIFIER_nondet_uint(void);

using dreadnought::transport::kMaxSegmentsPerFrame;
using dreadnought::transport::MultiRegionBuffer;
using dreadnought::transport::PixelFormat;
using dreadnought::transport::PixelSpanLocation;

int main()
{
    const uint32_t symSegs = __VERIFIER_nondet_uint();
    MultiRegionBuffer layoutProbe { };
    if (layoutProbe.configureLayout(4U, 8U, 16U, symSegs, PixelFormat::A8R8G8B8)) {
        assert(symSegs >= 1U);
        assert(symSegs <= kMaxSegmentsPerFrame);
    }

    alignas(8) std::array<uint8_t, 64U> seg0 { };
    alignas(8) std::array<uint8_t, 64U> seg1 { };
    const std::span<uint8_t> span0(seg0.data(), seg0.size());
    const std::span<uint8_t> span1(seg1.data(), seg1.size());
    MultiRegionBuffer buffer { };
    assert(buffer.configureLayout(4U, 8U, 16U, 2U, PixelFormat::A8R8G8B8));
    assert(buffer.attachSegment(0U, 10U, span0));
    assert(buffer.attachSegment(1U, 11U, span1));
    assert(buffer.isComplete());

    const uint32_t rawOffset = __VERIFIER_nondet_uint();
    PixelSpanLocation loc { };
    if (rawOffset < 128U) {
        assert(buffer.resolvePixelSpan(rawOffset, loc));
        assert(loc.segmentIndex < 2U);
        assert(loc.segmentByteOffset < 64U);
        assert(((loc.segmentIndex * 64U) + loc.segmentByteOffset) == rawOffset);
    } else {
        assert(!buffer.resolvePixelSpan(rawOffset, loc));
    }

    const uint32_t pix0 = __VERIFIER_nondet_uint();
    const uint32_t pix1 = __VERIFIER_nondet_uint();
    uint32_t got0       = 0U;
    uint32_t got1       = 0U;
    assert(buffer.writePixel32(3U, 3U, pix0));
    assert(buffer.readPixel32(3U, 3U, got0));
    assert(got0 == pix0);
    assert(buffer.writePixel32(0U, 4U, pix1));
    assert(buffer.readPixel32(0U, 4U, got1));
    assert(got1 == pix1);
    assert(!buffer.writePixel32(4U, 0U, pix0));

#ifdef DREADNOUGHT_BMC_VACUITY_PROBE
    __ESBMC_assert(0, "VANGUARD_VACUITY_PROBE");
#endif
    return 0;
}
