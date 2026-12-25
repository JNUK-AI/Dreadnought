// @esbmc-extra-flags: --unwind 4
#include "dreadnought/transport/DamageAccumulator.hpp"

#include <assert.h>
#include <stdint.h>

extern "C" uint32_t __VERIFIER_nondet_uint(void);

using dreadnought::transport::DamageAccumulator;
using dreadnought::transport::DamageRect;
using dreadnought::transport::kDamageTilePx;
using dreadnought::transport::kMaxDamageRects;
using dreadnought::transport::snapRectToTileGrid;

int main()
{
    const uint32_t x1 = __VERIFIER_nondet_uint();
    const uint32_t y1 = __VERIFIER_nondet_uint();
    const uint32_t w1 = __VERIFIER_nondet_uint();
    const uint32_t h1 = __VERIFIER_nondet_uint();

    DamageRect snapped { };
    if (snapRectToTileGrid(x1, y1, w1, h1, snapped)) {
        assert((snapped.x % kDamageTilePx) == 0U);
        assert((snapped.y % kDamageTilePx) == 0U);
        assert((snapped.width % kDamageTilePx) == 0U);
        assert((snapped.height % kDamageTilePx) == 0U);
        assert(snapped.x <= x1);
        assert(snapped.y <= y1);
        assert(static_cast<uint64_t>(snapped.x) + snapped.width >= static_cast<uint64_t>(x1) + w1);
        assert(static_cast<uint64_t>(snapped.y) + snapped.height >= static_cast<uint64_t>(y1) + h1);
    }

    DamageAccumulator acc { };
    (void)acc.recordRect(x1, y1, w1, h1);
    const uint32_t x2 = __VERIFIER_nondet_uint();
    const uint32_t y2 = __VERIFIER_nondet_uint();
    const uint32_t w2 = __VERIFIER_nondet_uint();
    const uint32_t h2 = __VERIFIER_nondet_uint();
    (void)acc.recordRect(x2, y2, w2, h2);
    assert(acc.rectCount() <= kMaxDamageRects);

#ifdef DREADNOUGHT_BMC_VACUITY_PROBE
    __ESBMC_assert(0, "VANGUARD_VACUITY_PROBE");
#endif
    return 0;
}
