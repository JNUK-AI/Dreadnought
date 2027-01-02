// @esbmc-extra-flags: --unwind 4 --overflow-check --unsigned-overflow-check
// @esbmc-no-irep2-adjust
#include "dreadnought/compositor/MultiOutputClipper.hpp"

#include <assert.h>
#include <stdint.h>

extern "C" int32_t __VERIFIER_nondet_int(void);
extern "C" uint32_t __VERIFIER_nondet_uint(void);

using dreadnought::compositor::ClippedTileBatch;
using dreadnought::compositor::clipSurfaceToOutput;
using dreadnought::compositor::MultiOutputClipper;
using dreadnought::compositor::OutputClipViewport;
using dreadnought::proto::PixelRect32;

int main()
{
    MultiOutputClipper clipper { };
    const OutputClipViewport out1 { 1U, PixelRect32 { 0, 0, 1920U, 1080U }, 1920U, 1080U, 1000U, 1ULL };
    const OutputClipViewport out2 { 2U, PixelRect32 { 1920, 0, 1920U, 1080U }, 3840U, 2160U, 2000U, 2ULL };

    const PixelRect32 symSurface {
        __VERIFIER_nondet_int(),
        __VERIFIER_nondet_int(),
        __VERIFIER_nondet_uint(),
        __VERIFIER_nondet_uint(),
    };
    ClippedTileBatch symBatch { };
    if (clipSurfaceToOutput(clipper, symSurface, out2, symBatch)) {
        assert(symBatch.outputId == out2.outputId);
        assert(symBatch.scaleMilli == out2.scaleMilli);
        assert(symBatch.calibrationGeneration == out2.calibrationGeneration);
        if (symBatch.intersects) {
            assert(symBatch.physicalClipBounds.x >= 0);
            assert(symBatch.physicalClipBounds.y >= 0);
            assert((static_cast<uint32_t>(symBatch.physicalClipBounds.x) & 63U) == 0U);
            assert((static_cast<uint32_t>(symBatch.physicalClipBounds.y) & 63U) == 0U);
            assert((static_cast<uint64_t>(symBatch.physicalClipBounds.x)
                       + static_cast<uint64_t>(symBatch.physicalClipBounds.width))
                <= static_cast<uint64_t>(out2.physicalWidthPx));
            assert((static_cast<uint64_t>(symBatch.physicalClipBounds.y)
                       + static_cast<uint64_t>(symBatch.physicalClipBounds.height))
                <= static_cast<uint64_t>(out2.physicalHeightPx));
        }
    }

    const PixelRect32 spanning { 1800, 100, 300U, 200U };
    ClippedTileBatch b1 { };
    ClippedTileBatch b2 { };
    assert(clipSurfaceToOutput(clipper, spanning, out1, b1));
    assert(clipSurfaceToOutput(clipper, spanning, out2, b2));
    assert(b1.intersects);
    assert(b2.intersects);
    PixelRect32 firstTile { };
    assert(MultiOutputClipper::tileAt(b2, 0U, firstTile));
    assert(firstTile.width <= 64U);
    assert(firstTile.height <= 64U);

#ifdef DREADNOUGHT_BMC_VACUITY_PROBE
    __ESBMC_assert(0, "VANGUARD_VACUITY_PROBE");
#endif
    return 0;
}
