// @esbmc-extra-flags: --unwind 10 --overflow-check --unsigned-overflow-check
#include "dreadnought/proto/OutputGeometryWire.hpp"

#include <assert.h>
#include <stdint.h>

extern "C" uint32_t __VERIFIER_nondet_uint(void);

using dreadnought::proto::kBytesPerPixel32;
using dreadnought::proto::kMaxDimensionPx;
using dreadnought::proto::kMaxRefreshHz;
using dreadnought::proto::kMaxScaleMilli;
using dreadnought::proto::kMinDimensionPx;
using dreadnought::proto::kMinRefreshHz;
using dreadnought::proto::kMinScaleMilli;
using dreadnought::proto::OutputModeWire;
using dreadnought::proto::validateOutputMode;

int main()
{
    static_assert(sizeof(OutputModeWire) == 24U);

    OutputModeWire mode { };
    mode.outputId    = __VERIFIER_nondet_uint();
    mode.widthPx     = __VERIFIER_nondet_uint();
    mode.heightPx    = __VERIFIER_nondet_uint();
    mode.strideBytes = __VERIFIER_nondet_uint();
    mode.refreshHz   = __VERIFIER_nondet_uint();
    mode.scaleMilli  = __VERIFIER_nondet_uint();

    if (validateOutputMode(mode)) {
        assert(mode.outputId != 0U);
        assert(mode.widthPx >= kMinDimensionPx);
        assert(mode.widthPx <= kMaxDimensionPx);
        assert(mode.heightPx >= kMinDimensionPx);
        assert(mode.heightPx <= kMaxDimensionPx);
        assert((mode.strideBytes % 4U) == 0U);
        assert(static_cast<uint64_t>(mode.strideBytes) >= static_cast<uint64_t>(mode.widthPx) * kBytesPerPixel32);
        assert(mode.refreshHz >= kMinRefreshHz);
        assert(mode.refreshHz <= kMaxRefreshHz);
        assert(mode.scaleMilli >= kMinScaleMilli);
        assert(mode.scaleMilli <= kMaxScaleMilli);
    }

#ifdef DREADNOUGHT_BMC_VACUITY_PROBE
    __ESBMC_assert(0, "VANGUARD_VACUITY_PROBE");
#endif
    return 0;
}
