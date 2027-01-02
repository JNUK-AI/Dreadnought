#include "dreadnought/calibrator/CalibrationAuthority.hpp"
#include "dreadnought/calibrator/CalibrationTableStore.hpp"
#include "dreadnought/calibrator/OutputCalibrationMap.hpp"
#include "dreadnought/compositor/BackbufferCompositor.hpp"
#include "dreadnought/compositor/MultiOutputClipper.hpp"
#include "dreadnought/compositor/OutputTimeline.hpp"
#include "dreadnought/compositor/ResizeLatch.hpp"
#include "dreadnought/compositor/SwapchainLease.hpp"
#include "dreadnought/compositor/VBlankScheduler.hpp"
#include "dreadnought/driver/FramebufferDriver.hpp"

#include <chrono>
#include <cstdint>
#include <gtest/gtest.h>
#include <span>
#include <vector>

namespace {

using dreadnought::calibrator::bindOutputTable;
using dreadnought::calibrator::CalibrationAuthority;
using dreadnought::calibrator::CalibrationSnapshot;
using dreadnought::calibrator::CalibratorCredentials;
using dreadnought::calibrator::lookupOutputTable;
using dreadnought::calibrator::makeIdentityTable;
using dreadnought::calibrator::OutputCalibrationMap;
using dreadnought::colour::CalibrationLut;
using dreadnought::colour::kCalibrationTilePx;
using dreadnought::colour::PixelEncodingKind;
using dreadnought::compositor::acquireForComposite;
using dreadnought::compositor::advanceOutputClock;
using dreadnought::compositor::BackbufferCompositor;
using dreadnought::compositor::BackbufferTarget;
using dreadnought::compositor::ClippedTileBatch;
using dreadnought::compositor::clipSurfaceToOutput;
using dreadnought::compositor::CompositedFrame;
using dreadnought::compositor::compositeDirtyTiles;
using dreadnought::compositor::DirtyTileBatchInput;
using dreadnought::compositor::evaluateLatch;
using dreadnought::compositor::FlipRequest;
using dreadnought::compositor::FlipScheduleMode;
using dreadnought::compositor::FlipScheduleStatus;
using dreadnought::compositor::kHungResizeGraceMs;
using dreadnought::compositor::kMaxSwapchainBuffers;
using dreadnought::compositor::kMaxTimelineOutputs;
using dreadnought::compositor::LatchedFrameGeometry;
using dreadnought::compositor::LatchState;
using dreadnought::compositor::LeaseResult;
using dreadnought::compositor::LeaseState;
using dreadnought::compositor::MultiOutputClipper;
using dreadnought::compositor::onVBlankTick;
using dreadnought::compositor::OutputClipViewport;
using dreadnought::compositor::OutputClockConfig;
using dreadnought::compositor::OutputClockState;
using dreadnought::compositor::OutputTimeline;
using dreadnought::compositor::promoteToScanout;
using dreadnought::compositor::ResizeLatch;
using dreadnought::compositor::ResizeProposal;
using dreadnought::compositor::retireOnVBlank;
using dreadnought::compositor::scheduleFlip;
using dreadnought::compositor::SurfaceLayerView;
using dreadnought::compositor::SwapchainLeaseTable;
using dreadnought::compositor::VBlankScheduler;
using dreadnought::driver::DriverStatus;
using dreadnought::driver::FlipMode;
using dreadnought::driver::FlipResult;
using dreadnought::driver::FramebufferDriver;
using dreadnought::driver::kUserspaceRingCpl;
using dreadnought::driver::LinearFramebufferInfo;
using dreadnought::driver::OutputModeConfig;
using dreadnought::driver::ScanoutBackend;
using dreadnought::isolation::CapabilityDescriptor;
using dreadnought::isolation::kRightManage;
using dreadnought::isolation::kRightRead;
using dreadnought::isolation::kRightWrite;
using dreadnought::isolation::mintDescriptor;
using dreadnought::isolation::ObjectKind;
using dreadnought::proto::OutputModeWire;
using dreadnought::proto::PixelRect32;

constexpr uint64_t kCalibratorBadge = 0xCA11B005ULL;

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

class FaultingBackend final : public ScanoutBackend {
public:
    explicit FaultingBackend(FlipResult nextResult) noexcept
        : m_nextResult(nextResult)
    {
    }

    [[nodiscard]] FlipResult configureMode(const OutputModeConfig& config) noexcept override
    {
        m_mode = config;
        return FlipResult::Ok;
    }

    [[nodiscard]] FlipResult presentBackbuffer(std::span<const uint8_t>) noexcept override
    {
        return m_nextResult;
    }

    [[nodiscard]] OutputModeConfig activeMode() const noexcept override
    {
        return m_mode;
    }

    [[nodiscard]] uint64_t presentCount() const noexcept override
    {
        return 0ULL;
    }

private:
    FlipResult m_nextResult { FlipResult::DeviceFault };
    OutputModeConfig m_mode { };
};

std::span<const uint8_t> pixelBytes(const std::vector<uint32_t>& pixels) noexcept
{
    const std::span<const std::byte> bytes = std::as_bytes(std::span<const uint32_t>(pixels.data(), pixels.size()));
    return std::span<const uint8_t>(static_cast<const uint8_t*>(static_cast<const void*>(bytes.data())), bytes.size());
}

bool initDriver(
    FramebufferDriver& driver, uint32_t outputId, uint32_t w, uint32_t h, FlipMode mode, std::vector<uint8_t>& backing)
{
    backing.assign(static_cast<size_t>(w) * static_cast<size_t>(h) * 4U, 0U);
    OutputModeConfig cfg { OutputModeWire { outputId, w, h, w * 4U, 60U, 1000U }, mode };
    LinearFramebufferInfo info { cfg, kUserspaceRingCpl, std::span<uint8_t>(backing.data(), backing.size()) };
    return driver.initialise(info) == DriverStatus::Ok;
}

TEST(Phase005Unit, SwapchainLeaseLifecycleAndCapacity)
{
    SwapchainLeaseTable table { };
    EXPECT_EQ(table.registerBuffer(0U), LeaseResult::InvalidBuffer);
    EXPECT_EQ(table.unregisterBuffer(0U), LeaseResult::InvalidBuffer);
    EXPECT_EQ(table.acquireForComposite(99U, 1ULL), LeaseResult::InvalidBuffer);
    EXPECT_EQ(table.promoteToScanout(99U), LeaseResult::InvalidBuffer);
    EXPECT_EQ(table.retireOnVBlank(99U, 1ULL), LeaseResult::InvalidBuffer);
    EXPECT_EQ(table.abortCompositeLease(99U), LeaseResult::InvalidBuffer);
    EXPECT_EQ(table.queryState(0U), LeaseState::Unregistered);
    EXPECT_EQ(table.queryState(99U), LeaseState::Unregistered);

    ASSERT_EQ(table.registerBuffer(1U), LeaseResult::Ok);
    EXPECT_EQ(table.registerBuffer(1U), LeaseResult::InvalidTransition);
    EXPECT_EQ(table.promoteToScanout(1U), LeaseResult::InvalidTransition);
    EXPECT_EQ(table.retireOnVBlank(1U, 1ULL), LeaseResult::InvalidTransition);
    EXPECT_EQ(table.abortCompositeLease(1U), LeaseResult::InvalidTransition);
    EXPECT_EQ(table.acquireForComposite(1U, 0ULL), LeaseResult::InvalidBuffer);

    ASSERT_EQ(acquireForComposite(table, 1U, 10ULL), LeaseResult::Ok);
    EXPECT_EQ(table.queryState(1U), LeaseState::CompositorLocked);
    EXPECT_EQ(table.unregisterBuffer(1U), LeaseResult::LockedForComposition);
    ASSERT_EQ(table.abortCompositeLease(1U), LeaseResult::Ok);
    EXPECT_EQ(table.queryState(1U), LeaseState::ClientWritable);

    ASSERT_EQ(acquireForComposite(table, 1U, 11ULL), LeaseResult::Ok);
    ASSERT_EQ(promoteToScanout(table, 1U), LeaseResult::Ok);
    EXPECT_EQ(table.unregisterBuffer(1U), LeaseResult::LockedForScanout);
    EXPECT_EQ(table.retireOnVBlank(1U, 0ULL), LeaseResult::InvalidBuffer);
    ASSERT_EQ(retireOnVBlank(table, 1U, 1ULL), LeaseResult::Ok);
    EXPECT_EQ(table.retiredCount(), 1ULL);
    ASSERT_EQ(table.unregisterBuffer(1U), LeaseResult::Ok);

    for (uint32_t id = 1U; id <= static_cast<uint32_t>(kMaxSwapchainBuffers); ++id) {
        ASSERT_EQ(table.registerBuffer(id), LeaseResult::Ok);
    }
    EXPECT_EQ(table.activeBufferCount(), static_cast<uint32_t>(kMaxSwapchainBuffers));
    EXPECT_EQ(table.registerBuffer(33U), LeaseResult::CapacityExhausted);
}

TEST(Phase005Unit, OffscreenBackbufferBlendAndCalibration)
{
    constexpr uint32_t kDim = 64U;
    std::vector<uint32_t> back(kDim * kDim, 0xFF102030U);
    std::vector<uint32_t> live(kDim * kDim, 0xFFAA5500U);
    std::vector<uint32_t> opaquePx(kDim * kDim, 0xFF204060U);
    std::vector<uint32_t> transPx(kDim * kDim, 0x80C00000U);
    transPx[0] = 0xFF00FF00U;
    transPx[1] = 0x000000FFU;
    std::vector<uint32_t> tenBitPx(kDim * kDim, (2U << 30U) | (512U << 20U) | (256U << 10U) | 128U);

    const std::vector<SurfaceLayerView> layers {
        SurfaceLayerView { std::span<const uint32_t>(opaquePx.data(), opaquePx.size()), kDim, kDim, kDim, 0, 0,
            PixelEncodingKind::A8R8G8B8, true },
        SurfaceLayerView { std::span<const uint32_t>(transPx.data(), transPx.size()), kDim, kDim, kDim, 0, 0,
            PixelEncodingKind::A8R8G8B8, false },
        SurfaceLayerView { std::span<const uint32_t>(tenBitPx.data(), tenBitPx.size()), 4U, 4U, 4U, 4, 4,
            PixelEncodingKind::A2R10G10B10, false },
    };
    const std::vector<PixelRect32> tiles { PixelRect32 { 0, 0, kDim, kDim } };
    const CalibrationSnapshot cal { 1ULL, true, makeIdentityTable() };
    const DirtyTileBatchInput input {
        std::span<const SurfaceLayerView>(layers.data(), layers.size()),
        std::span<const PixelRect32>(tiles.data(), tiles.size()),
        &cal,
        1ULL,
    };

    BackbufferCompositor comp { };
    BackbufferTarget target { 1U, std::span<uint32_t>(back.data(), back.size()), live.data(), kDim, kDim, kDim };
    CompositedFrame frame { };
    ASSERT_TRUE(compositeDirtyTiles(comp, target, input, frame));
    EXPECT_TRUE(frame.offscreenStaged);
    EXPECT_TRUE(frame.calibratedBeforeScanout);
    EXPECT_TRUE(frame.readyForVBlankFlip);
    EXPECT_EQ(comp.completedFrames(), 1ULL);
    EXPECT_EQ(live[0], 0xFFAA5500U);
    EXPECT_EQ(back[0], 0xFF00FF00U);
    EXPECT_EQ(back[1], 0xFF204060U);

    std::vector<SurfaceLayerView> invalidLayers {
        SurfaceLayerView {
            std::span<const uint32_t>(opaquePx.data(), 4U), kDim, kDim, kDim, 0, 0, PixelEncodingKind::A8R8G8B8, true },
    };
    DirtyTileBatchInput badInput = input;
    badInput.layers              = std::span<const SurfaceLayerView>(invalidLayers.data(), invalidLayers.size());
    EXPECT_FALSE(compositeDirtyTiles(comp, target, badInput, frame));

    DirtyTileBatchInput nullCal = input;
    nullCal.calibration         = nullptr;
    EXPECT_FALSE(compositeDirtyTiles(comp, target, nullCal, frame));

    BackbufferTarget badTarget = target;
    badTarget.bufferId         = 0U;
    EXPECT_FALSE(compositeDirtyTiles(comp, badTarget, input, frame));
}

TEST(Phase005Unit, VBlankSchedulerAndResizeLatchTransitions)
{
    SwapchainLeaseTable leases { };
    ASSERT_EQ(leases.registerBuffer(1U), LeaseResult::Ok);
    ASSERT_EQ(leases.registerBuffer(2U), LeaseResult::Ok);
    FramebufferDriver driver { };
    std::vector<uint8_t> fb { };
    ASSERT_TRUE(initDriver(driver, 1U, 64U, 64U, FlipMode::VBlankAtomic, fb));

    VBlankScheduler sched { };
    std::vector<uint32_t> framePx(64U * 64U, 0xFF112233U);
    const std::span<const uint8_t> bytes = pixelBytes(framePx);
    EXPECT_EQ(onVBlankTick(sched, 1ULL, leases, driver), FlipScheduleStatus::NoPendingFlip);
    EXPECT_EQ(onVBlankTick(sched, 1ULL, leases, driver), FlipScheduleStatus::InvalidBufferOrBackend);

    CompositedFrame unready { 1U, 1ULL, 1ULL, 1U, false, false, false };
    EXPECT_EQ(scheduleFlip(sched, leases, FlipRequest { unready, bytes, FlipScheduleMode::VBlankSynchronised }),
        FlipScheduleStatus::FrameNotCalibrated);
    CompositedFrame ready { 1U, 1ULL, 1ULL, 1U, true, true, true };
    EXPECT_EQ(scheduleFlip(sched, leases, FlipRequest { ready, bytes, FlipScheduleMode::AsyncImmediateForbidden }),
        FlipScheduleStatus::AsyncTearingRejected);
    EXPECT_EQ(sched.rejectedAsyncFlips(), 1ULL);
    EXPECT_EQ(scheduleFlip(sched, leases,
                  FlipRequest { ready, std::span<const uint8_t> { }, FlipScheduleMode::VBlankSynchronised }),
        FlipScheduleStatus::InvalidBufferOrBackend);
    EXPECT_EQ(scheduleFlip(sched, leases, FlipRequest { ready, bytes, FlipScheduleMode::VBlankSynchronised }),
        FlipScheduleStatus::InvalidBufferOrBackend);

    ASSERT_EQ(acquireForComposite(leases, 1U, 1ULL), LeaseResult::Ok);
    ASSERT_EQ(scheduleFlip(sched, leases, FlipRequest { ready, bytes, FlipScheduleMode::VBlankSynchronised }),
        FlipScheduleStatus::Ok);
    EXPECT_EQ(scheduleFlip(sched, leases, FlipRequest { ready, bytes, FlipScheduleMode::VBlankSynchronised }),
        FlipScheduleStatus::InvalidBufferOrBackend);
    EXPECT_TRUE(sched.hasPendingFlip());
    ASSERT_EQ(onVBlankTick(sched, 2ULL, leases, driver), FlipScheduleStatus::Ok);
    EXPECT_EQ(sched.activeScanoutBufferId(), 1U);
    EXPECT_EQ(sched.lastVBlankSequence(), 2ULL);
    EXPECT_EQ(sched.committedFlips(), 1ULL);

    ASSERT_EQ(acquireForComposite(leases, 2U, 2ULL), LeaseResult::Ok);
    CompositedFrame ready2 { 2U, 2ULL, 1ULL, 1U, true, true, true };
    ASSERT_EQ(scheduleFlip(sched, leases, FlipRequest { ready2, bytes, FlipScheduleMode::VBlankSynchronised }),
        FlipScheduleStatus::Ok);
    ASSERT_EQ(onVBlankTick(sched, 3ULL, leases, driver), FlipScheduleStatus::Ok);
    EXPECT_EQ(leases.queryState(1U), LeaseState::ClientWritable);
    EXPECT_EQ(leases.queryState(2U), LeaseState::ScanoutLocked);

    ResizeLatch latch { };
    EXPECT_FALSE(latch.initialiseGeometry(0ULL, 800U, 600U));
    ASSERT_TRUE(latch.initialiseGeometry(1ULL, 800U, 600U));
    EXPECT_FALSE(latch.cancelPendingProposal());
    EXPECT_EQ(evaluateLatch(latch, 10ULL).state, LatchState::Steady);
    EXPECT_FALSE(latch.proposeResize(ResizeProposal { 1ULL, 900U, 700U, 10ULL }));
    ASSERT_TRUE(latch.proposeResize(ResizeProposal { 2ULL, 900U, 700U, 10ULL }));
    EXPECT_FALSE(latch.proposeResize(ResizeProposal { 2ULL, 1000U, 800U, 15ULL }));
    EXPECT_TRUE(latch.hasPendingProposal());
    EXPECT_FALSE(latch.acknowledgeClientResize(99ULL));
    ASSERT_TRUE(latch.cancelPendingProposal());
    EXPECT_FALSE(latch.hasPendingProposal());
    ASSERT_TRUE(latch.proposeResize(ResizeProposal { 3ULL, 1024U, 768U, 20ULL }));
    ASSERT_TRUE(latch.acknowledgeClientResize(3ULL));
    EXPECT_FALSE(latch.cancelPendingProposal());
    EXPECT_TRUE(latch.hasPendingProposal());
}

TEST(Phase005Unit, OutputTimelineAndMultiOutputClipperBounds)
{
    OutputTimeline timeline { };
    bool fired = false;
    EXPECT_FALSE(timeline.configureOutput(OutputClockConfig { 0U, 60U, 1U, 2U }, 0ULL));
    EXPECT_FALSE(timeline.configureOutput(OutputClockConfig { 1U, 60U, 1U, 1U }, 0ULL));
    EXPECT_FALSE(timeline.configureOutput(OutputClockConfig { 1U, 10U, 1U, 2U }, 0ULL));
    EXPECT_FALSE(timeline.removeOutput(1U));
    EXPECT_FALSE(advanceOutputClock(timeline, 1U, 100ULL, fired));
    EXPECT_EQ(timeline.stagingBackbufferId(1U), 0U);
    OutputClockState state { };
    EXPECT_FALSE(timeline.queryClock(1U, state));

    ASSERT_TRUE(timeline.configureOutput(OutputClockConfig { 1U, 60U, 10U, 11U }, 0ULL));
    EXPECT_FALSE(timeline.configureOutput(OutputClockConfig { 1U, 60U, 12U, 13U }, 0ULL));
    EXPECT_FALSE(timeline.configureOutput(OutputClockConfig { 2U, 120U, 11U, 13U }, 0ULL));
    ASSERT_TRUE(timeline.configureOutput(OutputClockConfig { 2U, 120U, 20U, 21U }, 0ULL));
    for (uint32_t i = 3U; i <= static_cast<uint32_t>(kMaxTimelineOutputs); ++i) {
        ASSERT_TRUE(timeline.configureOutput(OutputClockConfig { i, 60U, i * 10U, (i * 10U) + 1U }, 0ULL));
    }
    EXPECT_FALSE(timeline.configureOutput(OutputClockConfig { 9U, 60U, 90U, 91U }, 0ULL));
    EXPECT_EQ(timeline.activeOutputCount(), static_cast<uint32_t>(kMaxTimelineOutputs));
    ASSERT_TRUE(timeline.removeOutput(8U));
    EXPECT_EQ(timeline.stagingBackbufferId(1U), 10U);
    ASSERT_TRUE(timeline.queryClock(2U, state));
    EXPECT_EQ(state.refreshHz, 120U);

    MultiOutputClipper clipper { };
    const OutputClipViewport out1 { 1U, PixelRect32 { 0, 0, 1920U, 1080U }, 1920U, 1080U, 1000U, 1ULL };
    const OutputClipViewport out2 { 2U, PixelRect32 { 1920, 0, 1920U, 1080U }, 3840U, 2160U, 2000U, 2ULL };
    ClippedTileBatch batch { };
    EXPECT_FALSE(clipSurfaceToOutput(clipper, PixelRect32 { 0, 0, 0U, 100U }, out1, batch));
    EXPECT_FALSE(clipSurfaceToOutput(clipper, PixelRect32 { 0, 0, 100U, 100U },
        OutputClipViewport { 0U, out1.logicalBounds, 1920U, 1080U, 1000U, 1ULL }, batch));

    ASSERT_TRUE(clipSurfaceToOutput(clipper, PixelRect32 { 4000, 0, 200U, 200U }, out1, batch));
    EXPECT_FALSE(batch.intersects);
    PixelRect32 tile { };
    EXPECT_FALSE(MultiOutputClipper::tileAt(batch, 0U, tile));

    ASSERT_TRUE(clipSurfaceToOutput(clipper, PixelRect32 { 1800, 100, 300U, 200U }, out2, batch));
    EXPECT_TRUE(batch.intersects);
    EXPECT_EQ(batch.scaleMilli, 2000U);
    EXPECT_EQ(batch.calibrationGeneration, 2ULL);
    EXPECT_GT(batch.tileCount, 0U);
    ASSERT_TRUE(MultiOutputClipper::tileAt(batch, 0U, tile));
    EXPECT_EQ(tile.width, 64U);
    EXPECT_EQ(clipper.clippedBatches(), 1ULL);
    ClippedTileBatch rejectedBatch { };
    EXPECT_FALSE(clipSurfaceToOutput(clipper, PixelRect32 { 0, 0, 100U, 100U },
        OutputClipViewport { 1U, PixelRect32 { 2147483600, 0, 100U, 100U }, 1920U, 1080U, 1000U, 1ULL },
        rejectedBatch));
}

TEST(Phase005Integration, MixedRefresh60HzAnd120HzIndependentFlips)
{
    OutputTimeline timeline { };
    ASSERT_TRUE(timeline.configureOutput(OutputClockConfig { 1U, 60U, 1U, 2U }, 0ULL));
    ASSERT_TRUE(timeline.configureOutput(OutputClockConfig { 2U, 120U, 3U, 4U }, 0ULL));

    SwapchainLeaseTable leases { };
    for (uint32_t id = 1U; id <= 4U; ++id) {
        ASSERT_EQ(leases.registerBuffer(id), LeaseResult::Ok);
    }

    FramebufferDriver drv1 { };
    FramebufferDriver drv2 { };
    std::vector<uint8_t> fb1 { };
    std::vector<uint8_t> fb2 { };
    ASSERT_TRUE(initDriver(drv1, 1U, 64U, 64U, FlipMode::VBlankAtomic, fb1));
    ASSERT_TRUE(initDriver(drv2, 2U, 64U, 64U, FlipMode::VBlankAtomic, fb2));

    VBlankScheduler s1 { };
    VBlankScheduler s2 { };
    std::vector<uint32_t> px(64U * 64U, 0xFF336699U);
    const std::span<const uint8_t> bytes = pixelBytes(px);

    uint64_t ticks1 = 0ULL;
    uint64_t ticks2 = 0ULL;
    for (uint64_t ms = 1ULL; ms <= 100ULL; ++ms) {
        const uint64_t nowNs = ms * 1000000ULL;
        bool fired1          = false;
        bool fired2          = false;
        ASSERT_TRUE(advanceOutputClock(timeline, 1U, nowNs, fired1));
        ASSERT_TRUE(advanceOutputClock(timeline, 2U, nowNs, fired2));
        if (fired1) {
            ++ticks1;
            const uint32_t buf = timeline.stagingBackbufferId(1U);
            ASSERT_EQ(acquireForComposite(leases, buf, ticks1), LeaseResult::Ok);
            ASSERT_EQ(scheduleFlip(s1, leases,
                          FlipRequest { CompositedFrame { buf, ticks1, 1ULL, 1U, true, true, true }, bytes,
                              FlipScheduleMode::VBlankSynchronised }),
                FlipScheduleStatus::Ok);
            ASSERT_EQ(onVBlankTick(s1, ticks1, leases, drv1), FlipScheduleStatus::Ok);
        }
        if (fired2) {
            ++ticks2;
            const uint32_t buf = timeline.stagingBackbufferId(2U);
            ASSERT_EQ(acquireForComposite(leases, buf, ticks2), LeaseResult::Ok);
            ASSERT_EQ(scheduleFlip(s2, leases,
                          FlipRequest { CompositedFrame { buf, ticks2, 1ULL, 1U, true, true, true }, bytes,
                              FlipScheduleMode::VBlankSynchronised }),
                FlipScheduleStatus::Ok);
            ASSERT_EQ(onVBlankTick(s2, ticks2, leases, drv2), FlipScheduleStatus::Ok);
        }
    }
    EXPECT_EQ(ticks1, 6ULL);
    EXPECT_EQ(ticks2, 12ULL);
    EXPECT_EQ(drv1.presentCount(), 6ULL);
    EXPECT_EQ(drv2.presentCount(), 12ULL);
}

TEST(Phase005Integration, SpanningSurfaceClippedWithPerOutputScaleAndCalibration)
{
    CalibrationAuthority auth { kCalibratorBadge };
    const CapabilityDescriptor cap
        = mintDescriptor(1U, 1ULL, kCalibratorBadge, kRightRead | kRightWrite | kRightManage, ObjectKind::Calibrator);
    CalibratorCredentials creds { kCalibratorBadge, cap };
    OutputCalibrationMap calMap { };
    ASSERT_TRUE(calMap.registerOutput(1U));
    CalibrationLut warm = makeIdentityTable();
    for (size_t i = 0U; i < warm.vcgtRed.size(); ++i) {
        const uint32_t v = static_cast<uint32_t>(i) + 20U;
        warm.vcgtRed[i]  = (v > 255U) ? 255U : static_cast<uint8_t>(v);
    }
    ASSERT_TRUE(bindOutputTable(calMap, 2U, auth, creds, warm));

    CalibrationSnapshot snap1 { };
    CalibrationSnapshot snap2 { };
    ASSERT_TRUE(lookupOutputTable(calMap, 1U, snap1));
    ASSERT_TRUE(lookupOutputTable(calMap, 2U, snap2));

    MultiOutputClipper clipper { };
    const OutputClipViewport vp1 { 1U, PixelRect32 { 0, 0, 128U, 128U }, 128U, 128U, 1000U, snap1.generation };
    const OutputClipViewport vp2 { 2U, PixelRect32 { 128, 0, 128U, 128U }, 256U, 256U, 2000U, snap2.generation };
    ClippedTileBatch b1 { };
    ClippedTileBatch b2 { };
    const PixelRect32 spanning { 64, 0, 128U, 64U };
    ASSERT_TRUE(clipSurfaceToOutput(clipper, spanning, vp1, b1));
    ASSERT_TRUE(clipSurfaceToOutput(clipper, spanning, vp2, b2));
    EXPECT_TRUE(b1.intersects);
    EXPECT_TRUE(b2.intersects);

    std::vector<uint32_t> back1(128U * 128U, 0xFF404040U);
    std::vector<uint32_t> back2(256U * 256U, 0xFF404040U);
    std::vector<uint32_t> src(64U * 64U, 0xFF404040U);
    std::vector<SurfaceLayerView> l1 { SurfaceLayerView {
        std::span<const uint32_t>(src.data(), src.size()), 64U, 64U, 64U, 64, 0, PixelEncodingKind::A8R8G8B8, true } };
    std::vector<SurfaceLayerView> l2 { SurfaceLayerView {
        std::span<const uint32_t>(src.data(), src.size()), 64U, 64U, 64U, 0, 0, PixelEncodingKind::A8R8G8B8, true } };
    PixelRect32 t1 { };
    PixelRect32 t2 { };
    ASSERT_TRUE(MultiOutputClipper::tileAt(b1, 0U, t1));
    ASSERT_TRUE(MultiOutputClipper::tileAt(b2, 0U, t2));
    std::vector<PixelRect32> tiles1 { t1 };
    std::vector<PixelRect32> tiles2 { t2 };

    BackbufferCompositor comp { };
    CompositedFrame f1 { };
    CompositedFrame f2 { };
    BackbufferTarget tgt1 { 1U, std::span<uint32_t>(back1.data(), back1.size()), nullptr, 128U, 128U, 128U };
    BackbufferTarget tgt2 { 2U, std::span<uint32_t>(back2.data(), back2.size()), nullptr, 256U, 256U, 256U };
    ASSERT_TRUE(compositeDirtyTiles(comp, tgt1,
        DirtyTileBatchInput { std::span<const SurfaceLayerView>(l1.data(), l1.size()),
            std::span<const PixelRect32>(tiles1.data(), tiles1.size()), &snap1, 1ULL },
        f1));
    ASSERT_TRUE(compositeDirtyTiles(comp, tgt2,
        DirtyTileBatchInput { std::span<const SurfaceLayerView>(l2.data(), l2.size()),
            std::span<const PixelRect32>(tiles2.data(), tiles2.size()), &snap2, 1ULL },
        f2));
    EXPECT_EQ(back1[64U], 0xFF404040U);
    EXPECT_EQ(back2[0U], 0xFF544040U);
}

TEST(Phase005System, ThousandVBlankTicksZeroTearingChecksums)
{
    constexpr uint32_t kDim = 64U;
    SwapchainLeaseTable leases { };
    ASSERT_EQ(leases.registerBuffer(1U), LeaseResult::Ok);
    ASSERT_EQ(leases.registerBuffer(2U), LeaseResult::Ok);

    FramebufferDriver atomicDrv { };
    std::vector<uint8_t> fb { };
    ASSERT_TRUE(initDriver(atomicDrv, 1U, kDim, kDim, FlipMode::VBlankAtomic, fb));

    BackbufferCompositor comp { };
    VBlankScheduler sched { };
    const CalibrationSnapshot cal { 1ULL, true, makeIdentityTable() };
    const std::vector<PixelRect32> tiles { PixelRect32 { 0, 0, kDim, kDim } };
    std::vector<uint32_t> bufA(kDim * kDim, 0xFF112233U);
    std::vector<uint32_t> bufB(kDim * kDim, 0xFF445566U);
    std::vector<uint32_t> src(kDim * kDim, 0xFF112233U);

    uint64_t tornFrames = 0ULL;
    for (uint64_t tick = 1ULL; tick <= 1000ULL; ++tick) {
        const uint32_t pattern      = ((tick & 1ULL) == 1ULL) ? 0xFF112233U : 0xFF445566U;
        const uint32_t bufId        = ((tick & 1ULL) == 1ULL) ? 1U : 2U;
        std::vector<uint32_t>& back = ((tick & 1ULL) == 1ULL) ? bufA : bufB;
        std::fill(src.begin(), src.end(), pattern);
        const std::vector<SurfaceLayerView> layers {
            SurfaceLayerView { std::span<const uint32_t>(src.data(), src.size()), kDim, kDim, kDim, 0, 0,
                PixelEncodingKind::A8R8G8B8, true },
        };
        ASSERT_EQ(acquireForComposite(leases, bufId, tick), LeaseResult::Ok);
        BackbufferTarget target { bufId, std::span<uint32_t>(back.data(), back.size()), nullptr, kDim, kDim, kDim };
        CompositedFrame frame { };
        ASSERT_TRUE(compositeDirtyTiles(comp, target,
            DirtyTileBatchInput { std::span<const SurfaceLayerView>(layers.data(), layers.size()),
                std::span<const PixelRect32>(tiles.data(), tiles.size()), &cal, tick },
            frame));
        ASSERT_EQ(
            scheduleFlip(sched, leases, FlipRequest { frame, pixelBytes(back), FlipScheduleMode::VBlankSynchronised }),
            FlipScheduleStatus::Ok);
        ASSERT_EQ(onVBlankTick(sched, tick, leases, atomicDrv), FlipScheduleStatus::Ok);

        const uint32_t* const scanoutPx = static_cast<const uint32_t*>(static_cast<const void*>(fb.data()));
        const uint32_t first            = scanoutPx[0];
        for (size_t i = 1U; i < static_cast<size_t>(kDim * kDim); ++i) {
            if (scanoutPx[i] != first) {
                ++tornFrames;
                break;
            }
        }
    }
    EXPECT_EQ(tornFrames, 0ULL);
    EXPECT_EQ(atomicDrv.presentCount(), 1000ULL);
}

TEST(Phase005System, ResizeCoLatchEndToEndWithDecorations)
{
    ResizeLatch latch { };
    ASSERT_TRUE(latch.initialiseGeometry(1ULL, 640U, 480U));
    ASSERT_TRUE(latch.proposeResize(ResizeProposal { 2ULL, 800U, 600U, 10ULL }));

    LatchedFrameGeometry held = evaluateLatch(latch, 50ULL);
    EXPECT_EQ(held.serial, 1ULL);
    EXPECT_EQ(held.widthPx, 640U);
    EXPECT_EQ(held.state, LatchState::AwaitingClientAck);
    EXPECT_FALSE(held.mattePaddingActive);

    ASSERT_TRUE(latch.acknowledgeClientResize(2ULL));
    LatchedFrameGeometry latched = evaluateLatch(latch, 55ULL);
    EXPECT_EQ(latched.serial, 2ULL);
    EXPECT_EQ(latched.widthPx, 800U);
    EXPECT_EQ(latched.heightPx, 600U);
    EXPECT_EQ(latched.state, LatchState::CoLatchedAck);
    EXPECT_FALSE(latched.mattePaddingActive);
    EXPECT_EQ(latch.latchedGeometry().serial, 2ULL);
}

TEST(Phase005Perf, FullHdAnd4kQuarterDirtyCompositorBudget)
{
    const CalibrationSnapshot cal { 1ULL, true, makeIdentityTable() };
    BackbufferCompositor comp { };
    const double budgetMs = (kOptimisedBuild && (!kSanitiserActive)) ? 16.6 : 500.0;

    {
        constexpr uint32_t kW = 1920U;
        constexpr uint32_t kH = 1080U;
        std::vector<uint32_t> back(static_cast<size_t>(kW) * kH, 0xFF102030U);
        std::vector<uint32_t> bg(static_cast<size_t>(kW) * kH, 0xFF204060U);
        std::vector<uint32_t> overlay(256U * 256U, 0x80C08040U);
        std::vector<SurfaceLayerView> layers {
            SurfaceLayerView {
                std::span<const uint32_t>(bg.data(), bg.size()), kW, kH, kW, 0, 0, PixelEncodingKind::A8R8G8B8, true },
            SurfaceLayerView { std::span<const uint32_t>(overlay.data(), overlay.size()), 256U, 256U, 256U, 128, 128,
                PixelEncodingKind::A8R8G8B8, false },
        };
        std::vector<PixelRect32> tiles { };
        for (uint32_t ty = 0U; ty < kH; ty += kCalibrationTilePx) {
            const uint32_t th = ((ty + kCalibrationTilePx) <= kH) ? kCalibrationTilePx : (kH - ty);
            for (uint32_t tx = 0U; tx < kW; tx += kCalibrationTilePx) {
                tiles.push_back(
                    PixelRect32 { static_cast<int32_t>(tx), static_cast<int32_t>(ty), kCalibrationTilePx, th });
            }
        }
        BackbufferTarget target { 1U, std::span<uint32_t>(back.data(), back.size()), nullptr, kW, kH, kW };
        CompositedFrame frame { };
        const std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
        ASSERT_TRUE(compositeDirtyTiles(comp, target,
            DirtyTileBatchInput { std::span<const SurfaceLayerView>(layers.data(), layers.size()),
                std::span<const PixelRect32>(tiles.data(), tiles.size()), &cal, 1ULL },
            frame));
        const std::chrono::steady_clock::time_point t1 = std::chrono::steady_clock::now();
        const double fhdMs                             = std::chrono::duration<double, std::milli>(t1 - t0).count();
        EXPECT_LE(fhdMs, budgetMs);
    }

    {
        constexpr uint32_t kW = 3840U;
        constexpr uint32_t kH = 2160U;
        std::vector<uint32_t> back(static_cast<size_t>(kW) * kH, 0xFF102030U);
        std::vector<uint32_t> win(1920U * 1080U, 0xFF335577U);
        std::vector<SurfaceLayerView> layers {
            SurfaceLayerView { std::span<const uint32_t>(win.data(), win.size()), 1920U, 1080U, 1920U, 0, 0,
                PixelEncodingKind::A8R8G8B8, true },
        };
        std::vector<PixelRect32> tiles { };
        for (uint32_t ty = 0U; ty < 1080U; ty += kCalibrationTilePx) {
            const uint32_t th = ((ty + kCalibrationTilePx) <= 1080U) ? kCalibrationTilePx : (1080U - ty);
            for (uint32_t tx = 0U; tx < 1920U; tx += kCalibrationTilePx) {
                tiles.push_back(
                    PixelRect32 { static_cast<int32_t>(tx), static_cast<int32_t>(ty), kCalibrationTilePx, th });
            }
        }
        BackbufferTarget target { 2U, std::span<uint32_t>(back.data(), back.size()), nullptr, kW, kH, kW };
        CompositedFrame frame { };
        const std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
        ASSERT_TRUE(compositeDirtyTiles(comp, target,
            DirtyTileBatchInput { std::span<const SurfaceLayerView>(layers.data(), layers.size()),
                std::span<const PixelRect32>(tiles.data(), tiles.size()), &cal, 2ULL },
            frame));
        const std::chrono::steady_clock::time_point t1 = std::chrono::steady_clock::now();
        const double uhdMs                             = std::chrono::duration<double, std::milli>(t1 - t0).count();
        EXPECT_LE(uhdMs, budgetMs);
    }
}

TEST(Phase005Security, ActiveCompositeAndScanoutBuffersRejectClientOverwrite)
{
    SwapchainLeaseTable leases { };
    ASSERT_EQ(leases.registerBuffer(7U), LeaseResult::Ok);
    ASSERT_EQ(acquireForComposite(leases, 7U, 1ULL), LeaseResult::Ok);
    EXPECT_EQ(acquireForComposite(leases, 7U, 2ULL), LeaseResult::LockedForComposition);
    ASSERT_EQ(promoteToScanout(leases, 7U), LeaseResult::Ok);
    EXPECT_EQ(acquireForComposite(leases, 7U, 3ULL), LeaseResult::LockedForScanout);
    EXPECT_EQ(leases.rejectedSubmissions(), 2ULL);

    VBlankScheduler sched { };
    std::vector<uint32_t> px(64U * 64U, 0xFF000000U);
    CompositedFrame frame { 7U, 1ULL, 1ULL, 1U, true, true, true };
    EXPECT_EQ(scheduleFlip(sched, leases, FlipRequest { frame, pixelBytes(px), FlipScheduleMode::VBlankSynchronised }),
        FlipScheduleStatus::InvalidBufferOrBackend);
    EXPECT_EQ(
        scheduleFlip(sched, leases, FlipRequest { frame, pixelBytes(px), FlipScheduleMode::AsyncImmediateForbidden }),
        FlipScheduleStatus::AsyncTearingRejected);
}

TEST(Phase005Security, BackbufferAliasingLiveScanoutFailsClosed)
{
    std::vector<uint32_t> shared(64U * 64U, 0xDEADBEEFU);
    std::vector<uint32_t> src(64U * 64U, 0xFF010203U);
    std::vector<SurfaceLayerView> layers {
        SurfaceLayerView {
            std::span<const uint32_t>(src.data(), src.size()), 64U, 64U, 64U, 0, 0, PixelEncodingKind::A8R8G8B8, true },
    };
    std::vector<PixelRect32> tiles { PixelRect32 { 0, 0, 64U, 64U } };
    BackbufferTarget aliased { 1U, std::span<uint32_t>(shared.data(), shared.size()), shared.data(), 64U, 64U, 64U };
    BackbufferCompositor comp { };
    CompositedFrame out { };
    const CalibrationSnapshot calSnap { 1ULL, true, makeIdentityTable() };
    EXPECT_FALSE(compositeDirtyTiles(comp, aliased,
        DirtyTileBatchInput { std::span<const SurfaceLayerView>(layers.data(), layers.size()),
            std::span<const PixelRect32>(tiles.data(), tiles.size()), &calSnap, 1ULL },
        out));
    EXPECT_EQ(shared[0], 0xDEADBEEFU);

    BackbufferTarget midAlias { 1U, std::span<uint32_t>(shared.data(), shared.size()), shared.data() + 100U, 64U, 64U,
        64U };
    EXPECT_FALSE(compositeDirtyTiles(comp, midAlias,
        DirtyTileBatchInput { std::span<const SurfaceLayerView>(layers.data(), layers.size()),
            std::span<const PixelRect32>(tiles.data(), tiles.size()), &calSnap, 1ULL },
        out));

    BackbufferTarget lowerAlias { 1U, std::span<uint32_t>(shared.data() + 100U, shared.size() - 100U), shared.data(),
        64U, 62U, 64U };
    EXPECT_FALSE(compositeDirtyTiles(comp, lowerAlias,
        DirtyTileBatchInput { std::span<const SurfaceLayerView>(layers.data(), layers.size()),
            std::span<const PixelRect32>(tiles.data(), tiles.size()), &calSnap, 1ULL },
        out));

    std::vector<SurfaceLayerView> badEncLayers {
        SurfaceLayerView { std::span<const uint32_t>(src.data(), src.size()), 64U, 64U, 64U, 0, 0,
            static_cast<PixelEncodingKind>(99U), true },
    };
    BackbufferTarget cleanTarget { 1U, std::span<uint32_t>(shared.data(), shared.size()), nullptr, 64U, 64U, 64U };
    EXPECT_FALSE(compositeDirtyTiles(comp, cleanTarget,
        DirtyTileBatchInput { std::span<const SurfaceLayerView>(badEncLayers.data(), badEncLayers.size()),
            std::span<const PixelRect32>(tiles.data(), tiles.size()), &calSnap, 1ULL },
        out));

    std::vector<PixelRect32> dupTiles { PixelRect32 { 0, 0, 64U, 64U }, PixelRect32 { 0, 0, 64U, 64U } };
    EXPECT_FALSE(compositeDirtyTiles(comp, cleanTarget,
        DirtyTileBatchInput { std::span<const SurfaceLayerView>(layers.data(), layers.size()),
            std::span<const PixelRect32>(dupTiles.data(), dupTiles.size()), &calSnap, 1ULL },
        out));
    EXPECT_EQ(shared[0], 0xDEADBEEFU);
}

TEST(Phase005Fault, HungClientResizeExpiresAt100MsToMatteFallback)
{
    ResizeLatch latch { };
    ASSERT_TRUE(latch.initialiseGeometry(10ULL, 500U, 400U));
    ASSERT_TRUE(latch.proposeResize(ResizeProposal { 11ULL, 700U, 500U, 1000ULL }));

    const LatchedFrameGeometry held = evaluateLatch(latch, 1000ULL + kHungResizeGraceMs - 1ULL);
    EXPECT_EQ(held.serial, 10ULL);
    EXPECT_EQ(held.widthPx, 500U);
    EXPECT_EQ(held.state, LatchState::AwaitingClientAck);
    EXPECT_FALSE(held.mattePaddingActive);

    const LatchedFrameGeometry matte = evaluateLatch(latch, 1000ULL + kHungResizeGraceMs);
    EXPECT_EQ(matte.serial, 11ULL);
    EXPECT_EQ(matte.widthPx, 700U);
    EXPECT_EQ(matte.heightPx, 500U);
    EXPECT_EQ(matte.state, LatchState::CoLatchedMatteFallback);
    EXPECT_TRUE(matte.mattePaddingActive);
}

TEST(Phase005Fault, BackendDeviceFaultAndMalformedClipInputsRecover)
{
    SwapchainLeaseTable leases { };
    ASSERT_EQ(leases.registerBuffer(3U), LeaseResult::Ok);
    ASSERT_EQ(acquireForComposite(leases, 3U, 1ULL), LeaseResult::Ok);

    VBlankScheduler sched { };
    std::vector<uint32_t> px(64U * 64U, 0xFF123456U);
    CompositedFrame frame { 3U, 1ULL, 1ULL, 1U, true, true, true };
    ASSERT_EQ(scheduleFlip(sched, leases, FlipRequest { frame, pixelBytes(px), FlipScheduleMode::VBlankSynchronised }),
        FlipScheduleStatus::Ok);

    FaultingBackend faulty { FlipResult::DeviceFault };
    EXPECT_EQ(onVBlankTick(sched, 1ULL, leases, faulty), FlipScheduleStatus::BackendFault);
    EXPECT_EQ(leases.queryState(3U), LeaseState::ClientWritable);
    EXPECT_EQ(sched.committedFlips(), 0ULL);

    std::vector<uint32_t> oobBack(64U * 64U, 0U);
    std::vector<uint32_t> oobSrc(64U * 64U, 0x00112233U);
    std::vector<SurfaceLayerView> oobLayers { SurfaceLayerView {
        std::span<const uint32_t>(oobSrc.data(), oobSrc.size()), 64U, 64U, 64U, 0, 0, PixelEncodingKind::A8R8G8B8,
        true } };
    std::vector<PixelRect32> oobTiles { PixelRect32 { 32, 0, 64U, 64U } };
    BackbufferTarget oobTarget { 1U, std::span<uint32_t>(oobBack.data(), oobBack.size()), nullptr, 64U, 64U, 64U };
    BackbufferCompositor oobComp { };
    CompositedFrame oobFrame { };
    const CalibrationSnapshot oobCal { 1ULL, true, makeIdentityTable() };
    EXPECT_FALSE(compositeDirtyTiles(oobComp, oobTarget,
        DirtyTileBatchInput { std::span<const SurfaceLayerView>(oobLayers.data(), oobLayers.size()),
            std::span<const PixelRect32>(oobTiles.data(), oobTiles.size()), &oobCal, 1ULL },
        oobFrame));

    // Opaque layer with zero alpha byte must still render full alpha 0xFF.
    std::vector<PixelRect32> okTiles { PixelRect32 { 0, 0, 64U, 64U } };
    ASSERT_TRUE(compositeDirtyTiles(oobComp, oobTarget,
        DirtyTileBatchInput { std::span<const SurfaceLayerView>(oobLayers.data(), oobLayers.size()),
            std::span<const PixelRect32>(okTiles.data(), okTiles.size()), &oobCal, 2ULL },
        oobFrame));
    EXPECT_EQ((oobBack[0] >> 24U) & 0xFFU, 0xFFU);
    EXPECT_EQ(oobBack[0], 0xFF112233U);
}

} // namespace
