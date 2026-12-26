// @esbmc-extra-flags: --unwind 18 --overflow-check --unsigned-overflow-check
#include "dreadnought/transport/SubRegionArena.hpp"

#include <assert.h>
#include <stdint.h>

extern "C" uint32_t __VERIFIER_nondet_uint(void);

using dreadnought::transport::alignUpBytes;
using dreadnought::transport::ArenaSlice;
using dreadnought::transport::kArenaAlignmentBytes;
using dreadnought::transport::kMaxSharedRegionBytes;
using dreadnought::transport::SubRegionArena;

int main()
{
    const uint32_t rawReq  = __VERIFIER_nondet_uint();
    const uint32_t aligned = alignUpBytes(rawReq, kArenaAlignmentBytes);
    if (aligned != 0U) {
        assert((aligned & (kArenaAlignmentBytes - 1U)) == 0U);
        assert(aligned >= rawReq);
        assert(aligned <= kMaxSharedRegionBytes);
    }

    constexpr uint32_t kCapacity = 1024U;
    const uint32_t reqA          = (__VERIFIER_nondet_uint() & 511U) + 1U;
    const uint32_t reqB          = (__VERIFIER_nondet_uint() & 511U) + 1U;

    SubRegionArena arena { };
    assert(arena.init(1U, kCapacity));
    ArenaSlice sliceA { };
    ArenaSlice sliceB { };
    assert(arena.allocateSlice(reqA, sliceA));
    assert(arena.allocateSlice(reqB, sliceB));
    assert((sliceA.byteOffset & (kArenaAlignmentBytes - 1U)) == 0U);
    assert((sliceB.byteOffset & (kArenaAlignmentBytes - 1U)) == 0U);
    assert(sliceA.alignedLength >= reqA);
    assert(sliceB.alignedLength >= reqB);
    assert((sliceA.byteOffset + sliceA.alignedLength) <= sliceB.byteOffset);
    assert((sliceB.byteOffset + sliceB.alignedLength) <= kCapacity);
    assert(arena.usedBytes() == (sliceA.alignedLength + sliceB.alignedLength));
    assert(arena.activeSliceCount() == 2U);

#ifdef DREADNOUGHT_BMC_VACUITY_PROBE
    __ESBMC_assert(0, "VANGUARD_VACUITY_PROBE");
#endif
    return 0;
}
