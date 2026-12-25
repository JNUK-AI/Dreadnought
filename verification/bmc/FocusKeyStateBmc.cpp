// @esbmc-extra-flags: --unwind 25
#include "dreadnought/isolation/FocusKeyState.hpp"

#include <assert.h>
#include <stdint.h>

extern "C" uint32_t __VERIFIER_nondet_uint(void);

using dreadnought::isolation::FocusKeyState;
using dreadnought::isolation::kMaxPressedKeys;
using dreadnought::isolation::KeyReleaseBatch;

int main()
{
    FocusKeyState state { };
    const uint32_t surfaceA = (__VERIFIER_nondet_uint() % 3U) + 1U;
    const uint32_t surfaceB = (__VERIFIER_nondet_uint() % 3U) + 1U;
    const uint32_t keyOne   = (__VERIFIER_nondet_uint() % 200U) + 1U;
    const uint32_t keyTwo   = (__VERIFIER_nondet_uint() % 200U) + 1U;

    const KeyReleaseBatch initBatch = state.releaseAllForFocusLoss(surfaceA);
    assert(initBatch.count == 0U);
    assert(state.focusedSurfaceId() == surfaceA);

    (void)state.recordKeyDown(surfaceA, keyOne);
    (void)state.recordKeyDown(surfaceA, keyTwo);
    assert(state.pressedCount() <= kMaxPressedKeys);

    const KeyReleaseBatch switchBatch = state.releaseAllForFocusLoss(surfaceB);
    assert(switchBatch.outgoingSurfaceId == surfaceA);
    assert(switchBatch.count <= kMaxPressedKeys);
    assert(state.pressedCount() == 0U);
    assert(state.focusedSurfaceId() == surfaceB);

#ifdef DREADNOUGHT_BMC_VACUITY_PROBE
    __ESBMC_assert(0, "VANGUARD_VACUITY_PROBE");
#endif
    return 0;
}
