#include "dreadnought/compositor/BackbufferCompositor.hpp"
#include "dreadnought/compositor/MultiOutputClipper.hpp"
#include "dreadnought/compositor/OutputTimeline.hpp"
#include "dreadnought/compositor/ResizeLatch.hpp"
#include "dreadnought/compositor/SwapchainLease.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <span>

/// @brief Bounded libFuzzer entry point exercising clipping, resize latch, timeline, and compositor.
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    if (size < 12U) {
        return 0;
    }
    const uint32_t x = static_cast<uint32_t>(data[0]) | (static_cast<uint32_t>(data[1]) << 8U);
    const uint32_t y = static_cast<uint32_t>(data[2]) | (static_cast<uint32_t>(data[3]) << 8U);
    const uint32_t w = (static_cast<uint32_t>(data[4]) | (static_cast<uint32_t>(data[5]) << 8U)) + 1U;
    const uint32_t h = (static_cast<uint32_t>(data[6]) | (static_cast<uint32_t>(data[7]) << 8U)) + 1U;

    dreadnought::compositor::MultiOutputClipper clipper { };
    const dreadnought::compositor::OutputClipViewport vp {
        1U,
        dreadnought::proto::PixelRect32 { 0, 0, 1920U, 1080U },
        3840U,
        2160U,
        static_cast<uint32_t>(1000U + ((static_cast<uint32_t>(data[8]) * 12U) % 3001U)),
        1ULL,
    };
    dreadnought::compositor::ClippedTileBatch batch { };
    if (dreadnought::compositor::clipSurfaceToOutput(clipper,
            dreadnought::proto::PixelRect32 { static_cast<int32_t>(x), static_cast<int32_t>(y), w, h }, vp, batch)
        && batch.intersects) {
        dreadnought::proto::PixelRect32 tile { };
        if (dreadnought::compositor::MultiOutputClipper::tileAt(batch, data[9], tile)) {
            assert(tile.width > 0U && tile.height > 0U);
        }
    }

    dreadnought::compositor::ResizeLatch latch { };
    assert(latch.initialiseGeometry(1ULL, 640U, 480U));
    (void)latch.proposeResize(dreadnought::compositor::ResizeProposal {
        2ULL,
        static_cast<uint32_t>(data[10]) + 1U,
        static_cast<uint32_t>(data[11]) + 1U,
        10ULL,
    });
    if ((data[9] & 1U) != 0U) {
        (void)latch.acknowledgeClientResize(2ULL);
    }
    const auto geom = dreadnought::compositor::evaluateLatch(latch, static_cast<uint64_t>(data[8]) + 10ULL);
    assert((geom.serial == 1ULL) || (geom.serial == 2ULL));
    assert((geom.widthPx > 0U) && (geom.heightPx > 0U));

    dreadnought::compositor::SwapchainLeaseTable leases { };
    const uint32_t bufId = static_cast<uint32_t>(data[10] % 8U) + 1U;
    assert(leases.registerBuffer(bufId) == dreadnought::compositor::LeaseResult::Ok);
    assert(
        dreadnought::compositor::acquireForComposite(leases, bufId, 1ULL) == dreadnought::compositor::LeaseResult::Ok);
    assert(dreadnought::compositor::promoteToScanout(leases, bufId) == dreadnought::compositor::LeaseResult::Ok);
    assert(dreadnought::compositor::retireOnVBlank(leases, bufId, 1ULL) == dreadnought::compositor::LeaseResult::Ok);

    dreadnought::compositor::OutputTimeline timeline { };
    assert(timeline.configureOutput(dreadnought::compositor::OutputClockConfig { 1U, 60U, 1U, 2U }, 0ULL));
    bool fired = false;
    (void)dreadnought::compositor::advanceOutputClock(
        timeline, 1U, static_cast<uint64_t>(data[11]) * 1000000ULL, fired);

    std::array<uint32_t, 64U * 64U> back { };
    std::array<uint32_t, 64U * 64U> scanout { };
    scanout.fill(0xFFAA5500U);
    std::array<uint32_t, 64U * 64U> src { };
    src[0] = (static_cast<uint32_t>(data[0]) << 24U) | (static_cast<uint32_t>(data[1]) << 16U)
        | (static_cast<uint32_t>(data[2]) << 8U) | static_cast<uint32_t>(data[3]);
    std::array<dreadnought::compositor::SurfaceLayerView, 1U> layers { {
        dreadnought::compositor::SurfaceLayerView {
            std::span<const uint32_t>(src.data(), src.size()),
            64U,
            64U,
            64U,
            static_cast<int32_t>(data[2]) - 16,
            static_cast<int32_t>(data[3]) - 16,
            dreadnought::colour::PixelEncodingKind::A8R8G8B8,
            (data[8] & 1U) != 0U,
        },
    } };
    std::array<dreadnought::proto::PixelRect32, 1U> tiles { {
        dreadnought::proto::PixelRect32 {
            static_cast<int32_t>(data[4] % 96U),
            static_cast<int32_t>(data[5] % 96U),
            static_cast<uint32_t>(data[6] % 64U) + 1U,
            static_cast<uint32_t>(data[7] % 64U) + 1U,
        },
    } };
    dreadnought::compositor::BackbufferTarget target { 1U, std::span<uint32_t>(back.data(), back.size()),
        scanout.data(), 64U, 64U, 64U };
    dreadnought::compositor::BackbufferCompositor comp { };
    dreadnought::compositor::CompositedFrame out { };
    const dreadnought::calibrator::CalibrationSnapshot snap { 1ULL, true,
        dreadnought::calibrator::makeIdentityTable() };
    const bool ok           = dreadnought::compositor::compositeDirtyTiles(comp, target,
        dreadnought::compositor::DirtyTileBatchInput {
            std::span<const dreadnought::compositor::SurfaceLayerView>(layers.data(), layers.size()),
            std::span<const dreadnought::proto::PixelRect32>(tiles.data(), tiles.size()),
            &snap,
            1ULL,
        },
        out);
    const bool tileInBounds = (tiles[0].x >= 0) && (tiles[0].y >= 0)
        && ((tiles[0].x + static_cast<int64_t>(tiles[0].width)) <= 64LL)
        && ((tiles[0].y + static_cast<int64_t>(tiles[0].height)) <= 64LL);
    if (!tileInBounds) {
        assert(!ok);
    }
    if (ok) {
        assert(((tiles[0].x % 64) == 0) && ((tiles[0].y % 64) == 0));
    }
    assert(scanout[0] == 0xFFAA5500U);

    // Lower-overlap scanout pointer and invalid PixelEncodingKind must always be rejected.
    std::array<uint32_t, 3U> overlapBuf { 0xFF112233U, 0U, 0U };
    dreadnought::compositor::BackbufferTarget overlapTarget {
        1U,
        std::span<uint32_t>(overlapBuf.data() + 1U, 2U),
        overlapBuf.data(),
        1U,
        2U,
        1U,
    };
    std::array<dreadnought::proto::PixelRect32, 1U> singleTile { { dreadnought::proto::PixelRect32 { 0, 0, 1U, 1U } } };
    assert(!dreadnought::compositor::compositeDirtyTiles(comp, overlapTarget,
        dreadnought::compositor::DirtyTileBatchInput {
            std::span<const dreadnought::compositor::SurfaceLayerView>(layers.data(), 1U),
            std::span<const dreadnought::proto::PixelRect32>(singleTile.data(), 1U),
            &snap,
            2ULL,
        },
        out));
    layers[0].encoding = static_cast<dreadnought::colour::PixelEncodingKind>(3U + (data[8] % 20U));
    assert(!dreadnought::compositor::compositeDirtyTiles(comp, target,
        dreadnought::compositor::DirtyTileBatchInput {
            std::span<const dreadnought::compositor::SurfaceLayerView>(layers.data(), 1U),
            std::span<const dreadnought::proto::PixelRect32>(singleTile.data(), 1U),
            &snap,
            3ULL,
        },
        out));
    return 0;
}
