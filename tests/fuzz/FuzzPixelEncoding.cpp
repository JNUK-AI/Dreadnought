#include "dreadnought/colour/CalibrationPipeline.hpp"
#include "dreadnought/colour/LegacyColourFallback.hpp"
#include "dreadnought/colour/PixelEncoding.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <span>

/// @brief Bounded libFuzzer entry point exercising colour encoding, fallback, and calibration.
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    if (size < 9U) {
        return 0;
    }
    const uint32_t pxA = (static_cast<uint32_t>(data[0]) << 24U) | (static_cast<uint32_t>(data[1]) << 16U)
        | (static_cast<uint32_t>(data[2]) << 8U) | static_cast<uint32_t>(data[3]);
    const uint32_t pxB = (static_cast<uint32_t>(data[4]) << 24U) | (static_cast<uint32_t>(data[5]) << 16U)
        | (static_cast<uint32_t>(data[6]) << 8U) | static_cast<uint32_t>(data[7]);
    const dreadnought::colour::PixelEncodingKind kind = ((data[8] & 1U) == 0U)
        ? dreadnought::colour::PixelEncodingKind::A8R8G8B8
        : dreadnought::colour::PixelEncodingKind::A2R10G10B10;

    dreadnought::colour::LinearRgba linA { };
    dreadnought::colour::LinearRgba linB { };
    assert(dreadnought::colour::decodeToLinear(pxA, kind, linA));
    assert(dreadnought::colour::decodeToLinear(pxB, kind, linB));
    const dreadnought::colour::LinearRgba mixed = dreadnought::colour::blendLinearOver(linA, linB);
    assert(mixed.r <= dreadnought::colour::kLinearChannelMax);
    assert(mixed.g <= dreadnought::colour::kLinearChannelMax);
    assert(mixed.b <= dreadnought::colour::kLinearChannelMax);
    assert(mixed.a <= dreadnought::colour::kLinearChannelMax);

    uint32_t encoded = 0U;
    assert(dreadnought::colour::encodeFromLinear(mixed, kind, encoded));

    dreadnought::colour::ResolvedSurfaceColour resolved { };
    const dreadnought::colour::ColourSpaceId requested
        = static_cast<dreadnought::colour::ColourSpaceId>(data[8] & 0x07U);
    const bool hasTag = (data[8] & 0x10U) != 0U;
    if (dreadnought::colour::resolveSurfaceColourSpace(requested, hasTag, resolved)) {
        if ((!hasTag) || (requested == dreadnought::colour::ColourSpaceId::Unspecified)) {
            assert(resolved.space == dreadnought::colour::ColourSpaceId::Srgb);
        }
    }

    std::array<uint32_t, 64U * 64U> tilePixels { };
    tilePixels[0] = encoded;
    dreadnought::colour::FrameSurfaceView view { std::span<uint32_t>(tilePixels.data(), tilePixels.size()), 64U, 64U,
        64U };
    dreadnought::colour::CalibrationLut lut { };
    for (size_t i = 0U; i < lut.vcgtRed.size(); ++i) {
        const uint8_t value = static_cast<uint8_t>(i);
        lut.vcgtRed[i]      = value;
        lut.vcgtGreen[i]    = value;
        lut.vcgtBlue[i]     = value;
    }
    dreadnought::colour::CalibrationPipeline pipeline { };
    if (pipeline.beginFrame(1ULL, 1U)) {
        assert(dreadnought::colour::applyTileCalibration(
            pipeline, view, dreadnought::proto::PixelRect32 { 0, 0, 64U, 64U }, lut));
        assert(pipeline.calibratedTiles() == 1U);
    }
    return 0;
}
