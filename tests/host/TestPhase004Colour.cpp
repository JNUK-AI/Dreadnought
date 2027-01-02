#include "dreadnought/calibrator/CalibrationAuthority.hpp"
#include "dreadnought/calibrator/CalibrationTableStore.hpp"
#include "dreadnought/calibrator/OutputCalibrationMap.hpp"
#include "dreadnought/colour/CalibrationPipeline.hpp"
#include "dreadnought/colour/ColourSpace.hpp"
#include "dreadnought/colour/LegacyColourFallback.hpp"
#include "dreadnought/colour/PixelEncoding.hpp"
#include "dreadnought/driver/OutputRegistry.hpp"
#include "dreadnought/isolation/CapabilityDescriptor.hpp"

#include <chrono>
#include <cstdint>
#include <gtest/gtest.h>
#include <span>
#include <vector>

namespace {

using dreadnought::calibrator::authoriseTableUpdate;
using dreadnought::calibrator::bindOutputTable;
using dreadnought::calibrator::CalibrationAuthority;
using dreadnought::calibrator::CalibrationSnapshot;
using dreadnought::calibrator::CalibrationTableStore;
using dreadnought::calibrator::CalibratorCredentials;
using dreadnought::calibrator::CalibratorDecision;
using dreadnought::calibrator::clearOutputTable;
using dreadnought::calibrator::kMaxCalibratedOutputs;
using dreadnought::calibrator::lookupOutputTable;
using dreadnought::calibrator::makeIdentityTable;
using dreadnought::calibrator::OutputCalibrationMap;
using dreadnought::calibrator::replaceTable;
using dreadnought::calibrator::validateCalibrationTable;
using dreadnought::colour::applySurfaceColourWithFallback;
using dreadnought::colour::applyTileCalibration;
using dreadnought::colour::blendLinearOver;
using dreadnought::colour::CalibrationLut;
using dreadnought::colour::CalibrationPipeline;
using dreadnought::colour::ColourPrimaries;
using dreadnought::colour::ColourResolutionStatus;
using dreadnought::colour::ColourSpaceDescriptor;
using dreadnought::colour::ColourSpaceId;
using dreadnought::colour::decodeToLinear;
using dreadnought::colour::descriptorForColourSpace;
using dreadnought::colour::encodeFromLinear;
using dreadnought::colour::FrameSurfaceView;
using dreadnought::colour::isValidColourSpace;
using dreadnought::colour::kCalibrationTilePx;
using dreadnought::colour::kDefaultLegacyColourSpace;
using dreadnought::colour::kLinearChannelMax;
using dreadnought::colour::kMaxTrackedColourSurfaces;
using dreadnought::colour::linear16ToSrgb16;
using dreadnought::colour::LinearRgba;
using dreadnought::colour::Lut3dDelta;
using dreadnought::colour::PixelEncodingKind;
using dreadnought::colour::ResolvedSurfaceColour;
using dreadnought::colour::resolveSurfaceColourSpace;
using dreadnought::colour::scaleLinear16;
using dreadnought::colour::srgb16ToLinear16;
using dreadnought::colour::SurfaceColourSpaceMap;
using dreadnought::colour::TransferFunction;
using dreadnought::driver::OutputRegistry;
using dreadnought::isolation::CapabilityDescriptor;
using dreadnought::isolation::kRightManage;
using dreadnought::isolation::kRightRead;
using dreadnought::isolation::kRightWrite;
using dreadnought::isolation::mintDescriptor;
using dreadnought::isolation::ObjectKind;
using dreadnought::proto::OutputModeWire;
using dreadnought::proto::PixelRect32;

constexpr uint64_t kCalibratorBadge = 0xCA11B001ULL;

#if defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(undefined_behavior_sanitizer)
constexpr bool kSanitiserActive = true;
#else
constexpr bool kSanitiserActive = false;
#endif
#elif defined(__SANITIZE_ADDRESS__)
constexpr bool kSanitiserActive = true;
#else
constexpr bool kSanitiserActive = false;
#endif

#if defined(__OPTIMIZE__)
constexpr bool kOptimisedBuild = true;
#else
constexpr bool kOptimisedBuild = false;
#endif

CalibratorCredentials makeValidCredentials(uint64_t badge = kCalibratorBadge)
{
    const CapabilityDescriptor cap
        = mintDescriptor(1U, 1ULL, badge, kRightRead | kRightWrite | kRightManage, ObjectKind::Calibrator);
    return CalibratorCredentials { badge, cap };
}

CalibrationLut makeWarmLut(uint8_t redBoost, int8_t greenDelta, int8_t blueDelta)
{
    CalibrationLut lut = makeIdentityTable();
    for (size_t i = 0U; i < lut.vcgtRed.size(); ++i) {
        const uint32_t boosted = static_cast<uint32_t>(i) + static_cast<uint32_t>(redBoost);
        lut.vcgtRed[i]         = (boosted > 255U) ? 255U : static_cast<uint8_t>(boosted);
    }
    for (size_t i = 0U; i < lut.lut3dNodes.size(); ++i) {
        lut.lut3dNodes[i] = Lut3dDelta { 0, greenDelta, blueDelta, 0 };
    }
    return lut;
}

TEST(Phase004Unit, ColourSpaceUniquenessAndDescriptors)
{
    EXPECT_FALSE(isValidColourSpace(ColourSpaceId::Unspecified));
    EXPECT_FALSE(isValidColourSpace(static_cast<ColourSpaceId>(99U)));
    EXPECT_TRUE(isValidColourSpace(ColourSpaceId::Srgb));
    EXPECT_TRUE(isValidColourSpace(ColourSpaceId::DisplayP3));
    EXPECT_TRUE(isValidColourSpace(ColourSpaceId::Rec2020));
    EXPECT_TRUE(isValidColourSpace(ColourSpaceId::LinearSrgb));

    ColourSpaceDescriptor desc { };
    EXPECT_FALSE(descriptorForColourSpace(ColourSpaceId::Unspecified, desc));
    EXPECT_TRUE(descriptorForColourSpace(ColourSpaceId::Srgb, desc));
    EXPECT_EQ(desc.primaries, ColourPrimaries::Bt709);
    EXPECT_EQ(desc.transfer, TransferFunction::Iec61966Srgb);
    EXPECT_FALSE(desc.wideGamut);

    EXPECT_TRUE(descriptorForColourSpace(ColourSpaceId::DisplayP3, desc));
    EXPECT_EQ(desc.primaries, ColourPrimaries::DciP3D65);
    EXPECT_TRUE(desc.wideGamut);

    EXPECT_TRUE(descriptorForColourSpace(ColourSpaceId::Rec2020, desc));
    EXPECT_EQ(desc.primaries, ColourPrimaries::Bt2020);
    EXPECT_EQ(desc.transfer, TransferFunction::Bt2020Oetf);

    EXPECT_TRUE(descriptorForColourSpace(ColourSpaceId::LinearSrgb, desc));
    EXPECT_EQ(desc.transfer, TransferFunction::Linear);

    SurfaceColourSpaceMap map { };
    ColourSpaceId queried = ColourSpaceId::Unspecified;
    EXPECT_FALSE(map.assignColourSpace(0U, ColourSpaceId::Srgb));
    EXPECT_FALSE(map.assignColourSpace(1U, ColourSpaceId::Unspecified));
    EXPECT_FALSE(map.queryColourSpace(0U, queried));
    EXPECT_FALSE(map.removeSurface(0U));
    EXPECT_FALSE(map.removeSurface(1U));

    for (uint32_t id = 1U; id <= static_cast<uint32_t>(kMaxTrackedColourSurfaces); ++id) {
        EXPECT_TRUE(map.assignColourSpace(id, ColourSpaceId::Srgb));
    }
    EXPECT_EQ(map.activeCount(), static_cast<uint32_t>(kMaxTrackedColourSurfaces));
    EXPECT_FALSE(map.assignColourSpace(65U, ColourSpaceId::Srgb));
    EXPECT_TRUE(map.assignColourSpace(1U, ColourSpaceId::DisplayP3));
    EXPECT_TRUE(map.queryColourSpace(1U, queried));
    EXPECT_EQ(queried, ColourSpaceId::DisplayP3);
    EXPECT_FALSE(map.queryColourSpace(99U, queried));
    EXPECT_TRUE(map.removeSurface(1U));
    EXPECT_FALSE(map.queryColourSpace(1U, queried));
    EXPECT_EQ(map.activeCount(), static_cast<uint32_t>(kMaxTrackedColourSurfaces - 1U));
}

TEST(Phase004Unit, LegacySrgbFallbackResolution)
{
    ResolvedSurfaceColour resolved { };
    EXPECT_TRUE(resolveSurfaceColourSpace(ColourSpaceId::Unspecified, false, resolved));
    EXPECT_EQ(resolved.space, kDefaultLegacyColourSpace);
    EXPECT_EQ(resolved.status, ColourResolutionStatus::AssignedLegacySrgb);
    EXPECT_TRUE(resolved.usedFallback);

    EXPECT_TRUE(resolveSurfaceColourSpace(ColourSpaceId::DisplayP3, false, resolved));
    EXPECT_EQ(resolved.space, ColourSpaceId::Srgb);
    EXPECT_TRUE(resolved.usedFallback);

    EXPECT_TRUE(resolveSurfaceColourSpace(ColourSpaceId::Unspecified, true, resolved));
    EXPECT_EQ(resolved.space, ColourSpaceId::Srgb);
    EXPECT_TRUE(resolved.usedFallback);

    EXPECT_TRUE(resolveSurfaceColourSpace(ColourSpaceId::Rec2020, true, resolved));
    EXPECT_EQ(resolved.space, ColourSpaceId::Rec2020);
    EXPECT_EQ(resolved.status, ColourResolutionStatus::AssignedExplicit);
    EXPECT_FALSE(resolved.usedFallback);

    EXPECT_FALSE(resolveSurfaceColourSpace(static_cast<ColourSpaceId>(200U), true, resolved));
    EXPECT_EQ(resolved.status, ColourResolutionStatus::RejectedInvalidTag);
    EXPECT_EQ(resolved.space, ColourSpaceId::Unspecified);

    SurfaceColourSpaceMap map { };
    EXPECT_TRUE(applySurfaceColourWithFallback(map, 10U, ColourSpaceId::Unspecified, false));
    EXPECT_FALSE(applySurfaceColourWithFallback(map, 11U, static_cast<ColourSpaceId>(200U), true));
    ColourSpaceId stored = ColourSpaceId::Unspecified;
    EXPECT_TRUE(map.queryColourSpace(10U, stored));
    EXPECT_EQ(stored, ColourSpaceId::Srgb);
    EXPECT_FALSE(map.queryColourSpace(11U, stored));
}

TEST(Phase004Unit, LinearPixelEncodingAndBlending)
{
    EXPECT_EQ(scaleLinear16(static_cast<uint64_t>(kLinearChannelMax) * static_cast<uint64_t>(kLinearChannelMax) * 2ULL),
        kLinearChannelMax);
    EXPECT_EQ(srgb16ToLinear16(0U), 0U);
    EXPECT_EQ(srgb16ToLinear16(kLinearChannelMax), kLinearChannelMax);
    EXPECT_LT(srgb16ToLinear16(32768U), 32768U);
    EXPECT_EQ(linear16ToSrgb16(0U), 0U);
    EXPECT_EQ(linear16ToSrgb16(kLinearChannelMax), kLinearChannelMax);
    EXPECT_GT(linear16ToSrgb16(1024U), 1024U);
    EXPECT_GT(linear16ToSrgb16(16384U), 16384U);

    LinearRgba bad { };
    uint32_t out = 0U;
    EXPECT_FALSE(decodeToLinear(0xFF112233U, PixelEncodingKind::Invalid, bad));
    EXPECT_FALSE(encodeFromLinear(bad, PixelEncodingKind::Invalid, out));

    for (uint32_t c = 0U; c <= 255U; c += 17U) {
        const uint32_t px = 0xFF000000U | (c << 16U) | (c << 8U) | c;
        LinearRgba lin { };
        ASSERT_TRUE(decodeToLinear(px, PixelEncodingKind::A8R8G8B8, lin));
        ASSERT_TRUE(encodeFromLinear(lin, PixelEncodingKind::A8R8G8B8, out));
        EXPECT_EQ((out >> 24U) & 0xFFU, 0xFFU);
        if ((c == 0U) || (c == 255U)) {
            EXPECT_EQ(out, px);
        }
        EXPECT_NEAR(static_cast<double>((out >> 16U) & 0xFFU), static_cast<double>(c), 1.0);
        EXPECT_NEAR(static_cast<double>((out >> 8U) & 0xFFU), static_cast<double>(c), 1.0);
        EXPECT_NEAR(static_cast<double>(out & 0xFFU), static_cast<double>(c), 1.0);
    }

    const uint32_t px10 = (3U << 30U) | (512U << 20U) | (256U << 10U) | 1023U;
    LinearRgba lin10 { };
    ASSERT_TRUE(decodeToLinear(px10, PixelEncodingKind::A2R10G10B10, lin10));
    ASSERT_TRUE(encodeFromLinear(lin10, PixelEncodingKind::A2R10G10B10, out));
    const uint32_t r10Out = (out >> 20U) & 0x03FFU;
    const uint32_t g10Out = (out >> 10U) & 0x03FFU;
    const uint32_t b10Out = out & 0x03FFU;
    EXPECT_NEAR(static_cast<double>(r10Out), 512.0, 2.0);
    EXPECT_NEAR(static_cast<double>(g10Out), 256.0, 2.0);
    EXPECT_EQ(b10Out, 1023U);

    const LinearRgba semiRed { kLinearChannelMax, 0U, 0U, 32768U };
    const LinearRgba fullGreen { 0U, kLinearChannelMax, 0U, kLinearChannelMax };
    const LinearRgba blended = blendLinearOver(semiRed, fullGreen);
    EXPECT_EQ(blended.a, kLinearChannelMax);
    EXPECT_NEAR(static_cast<double>(blended.r), 32768.0, 2.0);
    EXPECT_NEAR(static_cast<double>(blended.g), 32767.0, 2.0);
    EXPECT_EQ(blended.b, 0U);
    EXPECT_TRUE(encodeFromLinear(blended, PixelEncodingKind::A8R8G8B8, out));
    EXPECT_GT((out >> 16U) & 0xFFU, 180U);
    EXPECT_GT((out >> 8U) & 0xFFU, 180U);
}

TEST(Phase004Unit, TileCalibrationAndStoreBasics)
{
    CalibrationTableStore store { };
    EXPECT_EQ(store.generation(), 1ULL);
    EXPECT_TRUE(store.isBootIdentity());
    EXPECT_TRUE(validateCalibrationTable(store.activeTable()));

    std::vector<uint32_t> pixels(kCalibrationTilePx * kCalibrationTilePx, 0U);
    for (uint32_t i = 0U; i < 256U; ++i) {
        pixels[i] = 0xFF000000U | (i << 16U) | (i << 8U) | i;
    }
    std::vector<uint32_t> expected = pixels;
    FrameSurfaceView view { std::span<uint32_t>(pixels.data(), pixels.size()), kCalibrationTilePx, kCalibrationTilePx,
        kCalibrationTilePx };

    CalibrationPipeline pipeline { };
    EXPECT_FALSE(pipeline.beginFrame(0ULL, 1U));
    ASSERT_TRUE(pipeline.beginFrame(store.generation(), 2U));
    EXPECT_FALSE(pipeline.isReadyForScanout());
    EXPECT_FALSE(pipeline.finishScanout());

    const PixelRect32 tile { 0, 0, kCalibrationTilePx, kCalibrationTilePx };
    ASSERT_TRUE(applyTileCalibration(pipeline, view, tile, store.activeTable()));
    EXPECT_EQ(pixels, expected);
    EXPECT_FALSE(pipeline.finishScanout());

    const CalibrationLut clampedLut = makeWarmLut(240U, -100, 100);
    pixels[0]                       = 0xFF402020U;
    // Recalibrating the same tile does not advance calibratedTiles; second distinct tile does.
    ASSERT_TRUE(applyTileCalibration(pipeline, view, tile, clampedLut));
    EXPECT_EQ(pixels[0], 0xFFFF0084U);
    EXPECT_EQ(pipeline.calibratedTiles(), 1U);
    EXPECT_FALSE(pipeline.isReadyForScanout());
    std::vector<uint32_t> widePixels(2U * kCalibrationTilePx * kCalibrationTilePx, 0U);
    FrameSurfaceView wideView { std::span<uint32_t>(widePixels.data(), widePixels.size()), 2U * kCalibrationTilePx,
        kCalibrationTilePx, 2U * kCalibrationTilePx };
    const PixelRect32 secondTile { static_cast<int32_t>(kCalibrationTilePx), 0, kCalibrationTilePx,
        kCalibrationTilePx };
    ASSERT_TRUE(applyTileCalibration(pipeline, wideView, secondTile, store.activeTable()));
    EXPECT_TRUE(pipeline.isReadyForScanout());
    EXPECT_EQ(pipeline.calibratedTiles(), 2U);
    EXPECT_EQ(pipeline.activeGeneration(), 1ULL);
    EXPECT_EQ(pipeline.totalPixelsCalibrated(), static_cast<uint64_t>(3U * kCalibrationTilePx * kCalibrationTilePx));
    EXPECT_TRUE(pipeline.finishScanout());

    // 61-column wide frame must distinguish (3840, 0) from (0, 64) without stride-60 aliasing.
    constexpr uint32_t kCols61 = 61U * kCalibrationTilePx;
    std::vector<uint32_t> wide61(static_cast<size_t>(kCols61) * 2U * kCalibrationTilePx, 0U);
    FrameSurfaceView wide61View { std::span<uint32_t>(wide61.data(), wide61.size()), kCols61, 2U * kCalibrationTilePx,
        kCols61 };
    ASSERT_TRUE(pipeline.beginFrame(2ULL, 2U));
    ASSERT_TRUE(applyTileCalibration(
        pipeline, wide61View, PixelRect32 { 60 * 64, 0, kCalibrationTilePx, kCalibrationTilePx }, store.activeTable()));
    EXPECT_EQ(pipeline.calibratedTiles(), 1U);
    ASSERT_TRUE(applyTileCalibration(
        pipeline, wide61View, PixelRect32 { 0, 64, kCalibrationTilePx, kCalibrationTilePx }, store.activeTable()));
    EXPECT_EQ(pipeline.calibratedTiles(), 2U);
    EXPECT_TRUE(pipeline.finishScanout());
}

TEST(Phase004Integration, PerOutputIndependentCalibrationTables)
{
    OutputRegistry registry { };
    const OutputModeWire modeA { 1U, 1920U, 1080U, 1920U * 4U, 60U, 1000U };
    const OutputModeWire modeB { 2U, 2560U, 1440U, 2560U * 4U, 120U, 1500U };
    ASSERT_EQ(registry.connectOutput(modeA), dreadnought::driver::RegistryStatus::Ok);
    ASSERT_EQ(registry.connectOutput(modeB), dreadnought::driver::RegistryStatus::Ok);

    CalibrationAuthority authority { kCalibratorBadge };
    const CalibratorCredentials creds = makeValidCredentials();
    OutputCalibrationMap map { };
    EXPECT_FALSE(map.registerOutput(0U));
    ASSERT_TRUE(map.registerOutput(modeA.outputId));
    ASSERT_TRUE(map.registerOutput(modeA.outputId));
    ASSERT_TRUE(map.registerOutput(modeB.outputId));

    const CalibrationLut warm = makeWarmLut(20U, -4, -6);
    ASSERT_TRUE(bindOutputTable(map, modeA.outputId, authority, creds, warm));

    CalibrationSnapshot snapA { };
    CalibrationSnapshot snapB { };
    ASSERT_TRUE(lookupOutputTable(map, modeA.outputId, snapA));
    ASSERT_TRUE(lookupOutputTable(map, modeB.outputId, snapB));
    EXPECT_EQ(snapA.generation, 2ULL);
    EXPECT_FALSE(snapA.isBootIdentity);
    EXPECT_EQ(snapA.table.vcgtRed[100], 120U);

    EXPECT_EQ(snapB.generation, 1ULL);
    EXPECT_TRUE(snapB.isBootIdentity);
    EXPECT_EQ(snapB.table.vcgtRed[100], 100U);

    for (uint32_t id = 3U; id <= static_cast<uint32_t>(kMaxCalibratedOutputs); ++id) {
        ASSERT_TRUE(bindOutputTable(map, id, authority, creds, warm));
    }
    EXPECT_EQ(map.boundCount(), static_cast<uint32_t>(kMaxCalibratedOutputs));
    EXPECT_FALSE(map.registerOutput(9U));
    EXPECT_FALSE(bindOutputTable(map, 9U, authority, creds, warm));
    EXPECT_FALSE(bindOutputTable(map, 0U, authority, creds, warm));
    EXPECT_FALSE(lookupOutputTable(map, 0U, snapA));
    EXPECT_FALSE(lookupOutputTable(map, 9U, snapA));
    EXPECT_FALSE(clearOutputTable(map, 0U));
    EXPECT_FALSE(clearOutputTable(map, 9U));
    EXPECT_TRUE(clearOutputTable(map, modeA.outputId));
    EXPECT_FALSE(lookupOutputTable(map, modeA.outputId, snapA));
    EXPECT_EQ(map.boundCount(), static_cast<uint32_t>(kMaxCalibratedOutputs - 1U));
}

TEST(Phase004Integration, SurfaceColourFallbackToCalibratedOutput)
{
    SurfaceColourSpaceMap spaces { };
    ASSERT_TRUE(applySurfaceColourWithFallback(spaces, 1U, ColourSpaceId::Unspecified, false));
    ASSERT_TRUE(applySurfaceColourWithFallback(spaces, 2U, ColourSpaceId::DisplayP3, true));

    LinearRgba bg { };
    LinearRgba fg { };
    ASSERT_TRUE(decodeToLinear(0xFF204060U, PixelEncodingKind::A8R8G8B8, bg));
    ASSERT_TRUE(decodeToLinear(0x803FF000U, PixelEncodingKind::A2R10G10B10, fg));
    const LinearRgba mixed = blendLinearOver(fg, bg);
    uint32_t packed        = 0U;
    ASSERT_TRUE(encodeFromLinear(mixed, PixelEncodingKind::A8R8G8B8, packed));

    std::vector<uint32_t> pixels(kCalibrationTilePx * kCalibrationTilePx, packed);
    FrameSurfaceView view { std::span<uint32_t>(pixels.data(), pixels.size()), kCalibrationTilePx, kCalibrationTilePx,
        kCalibrationTilePx };
    CalibrationAuthority authority { kCalibratorBadge };
    OutputCalibrationMap map { };
    ASSERT_TRUE(bindOutputTable(map, 1U, authority, makeValidCredentials(), makeWarmLut(10U, 2, -2)));

    CalibrationSnapshot snap { };
    ASSERT_TRUE(lookupOutputTable(map, 1U, snap));
    CalibrationPipeline pipeline { };
    ASSERT_TRUE(pipeline.beginFrame(snap.generation, 1U));
    ASSERT_TRUE(
        applyTileCalibration(pipeline, view, PixelRect32 { 0, 0, kCalibrationTilePx, kCalibrationTilePx }, snap.table));
    EXPECT_NE(pixels[0], packed);
    EXPECT_TRUE(pipeline.finishScanout());
}

TEST(Phase004System, BootIdentityImmediateScanoutAndLiveOverride)
{
    CalibrationTableStore store { };
    CalibrationAuthority authority { kCalibratorBadge };
    const CalibratorCredentials creds = makeValidCredentials();

    std::vector<uint32_t> pixels(kCalibrationTilePx * kCalibrationTilePx, 0xFF505050U);
    FrameSurfaceView view { std::span<uint32_t>(pixels.data(), pixels.size()), kCalibrationTilePx, kCalibrationTilePx,
        kCalibrationTilePx };

    const CalibrationSnapshot bootSnap = store.snapshot();
    CalibrationPipeline frame1 { };
    ASSERT_TRUE(frame1.beginFrame(bootSnap.generation, 1U));
    ASSERT_TRUE(applyTileCalibration(
        frame1, view, PixelRect32 { 0, 0, kCalibrationTilePx, kCalibrationTilePx }, bootSnap.table));
    ASSERT_TRUE(frame1.finishScanout());
    EXPECT_EQ(pixels[0], 0xFF505050U);

    const CalibrationLut overrideLut = makeWarmLut(32U, 0, -16);
    ASSERT_TRUE(replaceTable(store, authority, creds, overrideLut));
    EXPECT_EQ(store.generation(), 2ULL);
    EXPECT_FALSE(store.isBootIdentity());

    const CalibrationSnapshot liveSnap = store.snapshot();
    CalibrationPipeline frame2 { };
    ASSERT_TRUE(frame2.beginFrame(liveSnap.generation, 1U));
    ASSERT_TRUE(applyTileCalibration(
        frame2, view, PixelRect32 { 0, 0, kCalibrationTilePx, kCalibrationTilePx }, liveSnap.table));
    ASSERT_TRUE(frame2.finishScanout());
    EXPECT_EQ(pixels[0], 0xFF705040U);
}

TEST(Phase004System, RepeatedLiveCalibrationGenerations)
{
    CalibrationTableStore store { };
    CalibrationAuthority authority { kCalibratorBadge };
    const CalibratorCredentials creds = makeValidCredentials();

    for (uint64_t expectedGen = 2ULL; expectedGen <= 4ULL; ++expectedGen) {
        const CalibrationLut next = makeWarmLut(static_cast<uint8_t>(expectedGen * 4U), 0, 0);
        ASSERT_TRUE(replaceTable(store, authority, creds, next));
        EXPECT_EQ(store.generation(), expectedGen);
    }
    EXPECT_EQ(authority.authorisedCount(), 3U);
    EXPECT_EQ(authority.deniedCount(), 0U);
}

TEST(Phase004Perf, FullHdAnd4kQuarterDirtyWithinFrameBudget)
{
    const CalibrationLut lut = makeWarmLut(12U, -3, 5);
    CalibrationPipeline pipeline { };

    constexpr uint32_t kFhdW = 1920U;
    constexpr uint32_t kFhdH = 1080U;
    std::vector<uint32_t> fhd(static_cast<size_t>(kFhdW) * kFhdH, 0xFF806040U);
    FrameSurfaceView fhdView { std::span<uint32_t>(fhd.data(), fhd.size()), kFhdW, kFhdH, kFhdW };
    const uint32_t fhdTiles = (kFhdW / kCalibrationTilePx) * ((kFhdH + kCalibrationTilePx - 1U) / kCalibrationTilePx);
    ASSERT_TRUE(pipeline.beginFrame(1ULL, fhdTiles));

    const std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
    for (uint32_t ty = 0U; ty < kFhdH; ty += kCalibrationTilePx) {
        const uint32_t th = ((ty + kCalibrationTilePx) <= kFhdH) ? kCalibrationTilePx : (kFhdH - ty);
        for (uint32_t tx = 0U; tx < kFhdW; tx += kCalibrationTilePx) {
            ASSERT_TRUE(applyTileCalibration(pipeline, fhdView,
                PixelRect32 { static_cast<int32_t>(tx), static_cast<int32_t>(ty), kCalibrationTilePx, th }, lut));
        }
    }
    const std::chrono::steady_clock::time_point t1 = std::chrono::steady_clock::now();
    const double fhdMs                             = std::chrono::duration<double, std::milli>(t1 - t0).count();
    ASSERT_TRUE(pipeline.finishScanout());
    const double budgetMs = (kOptimisedBuild && (!kSanitiserActive)) ? 16.6 : 500.0;
    EXPECT_LE(fhdMs, budgetMs);

    constexpr uint32_t kUhdW = 3840U;
    constexpr uint32_t kUhdH = 2160U;
    std::vector<uint32_t> uhd(static_cast<size_t>(kUhdW) * kUhdH, 0xFF406080U);
    FrameSurfaceView uhdView { std::span<uint32_t>(uhd.data(), uhd.size()), kUhdW, kUhdH, kUhdW };
    constexpr uint32_t kQuarterDirtyTiles = 510U;
    ASSERT_TRUE(pipeline.beginFrame(2ULL, kQuarterDirtyTiles));

    const std::chrono::steady_clock::time_point t2 = std::chrono::steady_clock::now();
    uint32_t processed                             = 0U;
    for (uint32_t ty = 0U; (ty < kUhdH) && (processed < kQuarterDirtyTiles); ty += kCalibrationTilePx) {
        for (uint32_t tx = 0U; (tx < kUhdW) && (processed < kQuarterDirtyTiles); tx += kCalibrationTilePx) {
            ASSERT_TRUE(applyTileCalibration(pipeline, uhdView,
                PixelRect32 {
                    static_cast<int32_t>(tx), static_cast<int32_t>(ty), kCalibrationTilePx, kCalibrationTilePx },
                lut));
            ++processed;
        }
    }
    const std::chrono::steady_clock::time_point t3 = std::chrono::steady_clock::now();
    const double uhdMs                             = std::chrono::duration<double, std::milli>(t3 - t2).count();
    ASSERT_TRUE(pipeline.finishScanout());
    EXPECT_LE(uhdMs, budgetMs);
}

TEST(Phase004Security, NonCalibratorBadgesFailClosed)
{
    CalibrationAuthority unconfigured { };
    const CalibratorCredentials valid = makeValidCredentials();
    EXPECT_EQ(unconfigured.calibratorBadge(), 0ULL);
    EXPECT_EQ(authoriseTableUpdate(unconfigured, valid.callerBadge, valid.capability),
        CalibratorDecision::DeniedUnconfigured);
    EXPECT_EQ(unconfigured.deniedCount(), 1U);

    CalibrationAuthority authority { kCalibratorBadge };
    EXPECT_EQ(authority.calibratorBadge(), kCalibratorBadge);
    EXPECT_EQ(authoriseTableUpdate(authority, 0ULL, valid.capability), CalibratorDecision::DeniedBadgeMismatch);
    EXPECT_EQ(authoriseTableUpdate(authority, kCalibratorBadge + 1ULL, valid.capability),
        CalibratorDecision::DeniedBadgeMismatch);

    CapabilityDescriptor wrongKind = valid.capability;
    wrongKind.kind                 = ObjectKind::Surface;
    EXPECT_EQ(authoriseTableUpdate(authority, kCalibratorBadge, wrongKind), CalibratorDecision::DeniedWrongObjectKind);

    CapabilityDescriptor weakRights = valid.capability;
    weakRights.rights               = kRightRead;
    EXPECT_EQ(
        authoriseTableUpdate(authority, kCalibratorBadge, weakRights), CalibratorDecision::DeniedInvalidCapability);

    CalibrationTableStore store { };
    EXPECT_FALSE(replaceTable(
        store, authority, CalibratorCredentials { kCalibratorBadge + 1ULL, valid.capability }, makeWarmLut(40U, 0, 0)));
    EXPECT_EQ(store.generation(), 1ULL);
    EXPECT_TRUE(store.isBootIdentity());
    EXPECT_EQ(store.rejectedCount(), 1U);
    EXPECT_EQ(authority.deniedCount(), 5U);
}

TEST(Phase004Security, UnauthorisedOutputBindLeavesMapUntouched)
{
    CalibrationAuthority authority { kCalibratorBadge };
    OutputCalibrationMap map { };
    ASSERT_TRUE(map.registerOutput(1U));

    const CalibratorCredentials spoofed = makeValidCredentials(0xBAD0ULL);
    EXPECT_FALSE(bindOutputTable(map, 1U, authority, spoofed, makeWarmLut(50U, 0, 0)));
    EXPECT_FALSE(bindOutputTable(map, 2U, authority, spoofed, makeWarmLut(50U, 0, 0)));

    CalibrationSnapshot snap { };
    ASSERT_TRUE(lookupOutputTable(map, 1U, snap));
    EXPECT_EQ(snap.generation, 1ULL);
    EXPECT_TRUE(snap.isBootIdentity);
    EXPECT_EQ(map.boundCount(), 1U);
    EXPECT_FALSE(lookupOutputTable(map, 2U, snap));
}

TEST(Phase004Fault, CorruptAndTruncatedLutPayloadsRetainActiveTable)
{
    CalibrationAuthority authority { kCalibratorBadge };
    const CalibratorCredentials creds = makeValidCredentials();
    CalibrationTableStore store { };

    CalibrationLut badMagic = makeIdentityTable();
    badMagic.magic          = 0U;
    EXPECT_FALSE(replaceTable(store, authority, creds, badMagic));

    CalibrationLut badEntries = makeIdentityTable();
    badEntries.vcgtEntries    = 128U;
    EXPECT_FALSE(replaceTable(store, authority, creds, badEntries));

    CalibrationLut badGrid  = makeIdentityTable();
    badGrid.gridDimension3d = 4U;
    EXPECT_FALSE(replaceTable(store, authority, creds, badGrid));

    CalibrationLut truncated = makeIdentityTable();
    truncated.payloadBytes   = 1024U;
    EXPECT_FALSE(replaceTable(store, authority, creds, truncated));

    CalibrationLut badDelta   = makeIdentityTable();
    badDelta.lut3dNodes[3].dr = -128;
    EXPECT_FALSE(replaceTable(store, authority, creds, badDelta));

    CalibrationLut badReserved         = makeIdentityTable();
    badReserved.lut3dNodes[0].reserved = 1;
    EXPECT_FALSE(replaceTable(store, authority, creds, badReserved));

    EXPECT_EQ(store.generation(), 1ULL);
    EXPECT_TRUE(store.isBootIdentity());
    EXPECT_EQ(store.rejectedCount(), 6U);
}

TEST(Phase004Fault, MalformedTileRectsAndClosedFrameRejected)
{
    const CalibrationLut lut = makeIdentityTable();
    std::vector<uint32_t> pixels(128U * 128U, 0xFF102030U);
    FrameSurfaceView view { std::span<uint32_t>(pixels.data(), pixels.size()), 128U, 128U, 128U };
    CalibrationPipeline pipeline { };

    EXPECT_FALSE(applyTileCalibration(pipeline, view, PixelRect32 { 0, 0, 64U, 64U }, lut));
    ASSERT_TRUE(pipeline.beginFrame(1ULL, 1U));

    CalibrationLut badLut = lut;
    badLut.magic          = 0x1234U;
    EXPECT_FALSE(applyTileCalibration(pipeline, view, PixelRect32 { 0, 0, 64U, 64U }, badLut));

    FrameSurfaceView tinyView { std::span<uint32_t>(pixels.data(), 10U), 128U, 128U, 128U };
    EXPECT_FALSE(applyTileCalibration(pipeline, tinyView, PixelRect32 { 0, 0, 64U, 64U }, lut));
    FrameSurfaceView badStride { std::span<uint32_t>(pixels.data(), pixels.size()), 128U, 128U, 64U };
    EXPECT_FALSE(applyTileCalibration(pipeline, badStride, PixelRect32 { 0, 0, 64U, 64U }, lut));

    EXPECT_FALSE(applyTileCalibration(pipeline, view, PixelRect32 { -64, 0, 64U, 64U }, lut));
    EXPECT_FALSE(applyTileCalibration(pipeline, view, PixelRect32 { 16, 0, 64U, 64U }, lut));
    EXPECT_FALSE(applyTileCalibration(pipeline, view, PixelRect32 { 0, 0, 0U, 64U }, lut));
    EXPECT_FALSE(applyTileCalibration(pipeline, view, PixelRect32 { 0, 0, 128U, 64U }, lut));
    EXPECT_FALSE(applyTileCalibration(pipeline, view, PixelRect32 { 128, 0, 64U, 64U }, lut));
    EXPECT_EQ(pipeline.calibratedTiles(), 0U);
}

} // namespace
