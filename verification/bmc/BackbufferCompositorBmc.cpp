// @esbmc-extra-flags: --unwind 3
// @esbmc-no-irep2-adjust
#include "dreadnought/compositor/BackbufferCompositor.hpp"

#include <array>
#include <assert.h>
#include <stdint.h>

extern "C" uint32_t __VERIFIER_nondet_uint(void);

using dreadnought::calibrator::CalibrationSnapshot;
using dreadnought::compositor::BackbufferCompositor;
using dreadnought::compositor::BackbufferTarget;
using dreadnought::compositor::CompositedFrame;
using dreadnought::compositor::compositeDirtyTiles;
using dreadnought::compositor::DirtyTileBatchInput;
using dreadnought::compositor::SurfaceLayerView;
using dreadnought::proto::PixelRect32;

static constexpr CalibrationSnapshot kCal { };

int main()
{
    alignas(8) std::array<uint32_t, 1U> backbuffer { 0U };
    alignas(8) std::array<uint32_t, 1U> scanout { 0xFFAA5500U };
    alignas(8) std::array<uint32_t, 1U> layerPx { 0xFF123456U };
    alignas(8) std::array<SurfaceLayerView, 1U> layers { {
        SurfaceLayerView {
            std::span<const uint32_t>(layerPx.data(), layerPx.size()),
            1U,
            1U,
            1U,
            0,
            0,
            dreadnought::colour::PixelEncodingKind::A8R8G8B8,
            true,
        },
    } };
    alignas(8) std::array<PixelRect32, 1U> tiles { {
        PixelRect32 { 0, 0, 1U, 1U },
    } };

    DirtyTileBatchInput input {
        std::span<const SurfaceLayerView>(layers.data(), layers.size()),
        std::span<const PixelRect32>(tiles.data(), tiles.size()),
        &kCal,
        1ULL,
    };

    BackbufferCompositor compositor { };
    CompositedFrame outFrame { };

    const uint32_t symBufId = __VERIFIER_nondet_uint();
    BackbufferTarget aliasedTarget {
        symBufId,
        std::span<uint32_t>(backbuffer.data(), backbuffer.size()),
        backbuffer.data(),
        1U,
        1U,
        1U,
    };
    assert(!compositeDirtyTiles(compositor, aliasedTarget, input, outFrame));

    alignas(8) std::array<uint32_t, 3U> overlapBuf { 0U, 0U, 0U };
    BackbufferTarget lowerOverlapTarget {
        1U,
        std::span<uint32_t>(overlapBuf.data() + 1U, 2U),
        overlapBuf.data(),
        1U,
        2U,
        1U,
    };
    assert(!compositeDirtyTiles(compositor, lowerOverlapTarget, input, outFrame));

    BackbufferTarget goodTarget {
        1U,
        std::span<uint32_t>(backbuffer.data(), backbuffer.size()),
        scanout.data(),
        1U,
        1U,
        1U,
    };
    input.calibration = nullptr;
    assert(!compositeDirtyTiles(compositor, goodTarget, input, outFrame));

    layers[0].encoding  = static_cast<dreadnought::colour::PixelEncodingKind>(99U);
    input.calibration   = &kCal;
    input.frameSequence = 1ULL;
    assert(!compositeDirtyTiles(compositor, goodTarget, input, outFrame));
    layers[0].encoding = dreadnought::colour::PixelEncodingKind::A8R8G8B8;

    input.frameSequence = 0ULL;
    assert(!compositeDirtyTiles(compositor, goodTarget, input, outFrame));

    const uint32_t symTileX = __VERIFIER_nondet_uint() % 4U;
    const uint32_t symTileY = __VERIFIER_nondet_uint() % 4U;
    tiles[0]                = PixelRect32 { static_cast<int32_t>(symTileX), static_cast<int32_t>(symTileY), 1U, 1U };
    input.frameSequence     = 1ULL;
    const bool ok           = compositeDirtyTiles(compositor, goodTarget, input, outFrame);
    if ((symTileX == 0U) && (symTileY == 0U)) {
        assert(ok);
        assert(outFrame.offscreenStaged);
        assert(outFrame.calibratedBeforeScanout);
        assert(outFrame.readyForVBlankFlip);
        assert(outFrame.tilesProcessed == 1U);
        assert(scanout[0] == 0xFFAA5500U);
    } else {
        assert(!ok);
        assert(scanout[0] == 0xFFAA5500U);
    }

#ifdef DREADNOUGHT_BMC_VACUITY_PROBE
    __ESBMC_assert(0, "VANGUARD_VACUITY_PROBE");
#endif
    return 0;
}
