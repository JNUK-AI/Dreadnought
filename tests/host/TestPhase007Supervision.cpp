#include "dreadnought/calibrator/CalibrationAuthority.hpp"
#include "dreadnought/calibrator/CalibrationTableStore.hpp"
#include "dreadnought/calibrator/OutputCalibrationMap.hpp"
#include "dreadnought/colour/CalibrationPipeline.hpp"
#include "dreadnought/colour/PixelEncoding.hpp"
#include "dreadnought/compositor/BackbufferCompositor.hpp"
#include "dreadnought/compositor/ResizeLatch.hpp"
#include "dreadnought/compositor/SwapchainLease.hpp"
#include "dreadnought/compositor/VBlankScheduler.hpp"
#include "dreadnought/driver/FramebufferDriver.hpp"
#include "dreadnought/isolation/CapabilityDescriptor.hpp"
#include "dreadnought/isolation/InputFocusRouter.hpp"
#include "dreadnought/proto/OutputGeometryWire.hpp"
#include "dreadnought/supervision/CalibrationRetentionGuard.hpp"
#include "dreadnought/supervision/DisplaySupervisor.hpp"
#include "dreadnought/supervision/OrphanTransactionCleaner.hpp"
#include "dreadnought/supervision/SessionSurvivalTable.hpp"
#include "dreadnought/supervision/WmSnapshotHandshake.hpp"
#include "dreadnought/wm/ConfigureNegotiator.hpp"
#include "dreadnought/wm/OutputLayoutGraph.hpp"
#include "dreadnought/wm/WmSessionAuthority.hpp"

#include <array>
#include <cstdint>
#include <gtest/gtest.h>
#include <span>
#include <vector>

namespace {

using dreadnought::calibrator::bindOutputTable;
using dreadnought::calibrator::CalibrationAuthority;
using dreadnought::calibrator::CalibrationSnapshot;
using dreadnought::calibrator::CalibratorCredentials;
using dreadnought::calibrator::clearOutputTable;
using dreadnought::calibrator::kMaxCalibratedOutputs;
using dreadnought::calibrator::lookupOutputTable;
using dreadnought::calibrator::makeIdentityTable;
using dreadnought::calibrator::OutputCalibrationMap;
using dreadnought::colour::CalibrationLut;
using dreadnought::colour::PixelEncodingKind;
using dreadnought::compositor::acquireForComposite;
using dreadnought::compositor::BackbufferCompositor;
using dreadnought::compositor::BackbufferTarget;
using dreadnought::compositor::CompositedFrame;
using dreadnought::compositor::compositeDirtyTiles;
using dreadnought::compositor::DirtyTileBatchInput;
using dreadnought::compositor::FlipRequest;
using dreadnought::compositor::FlipScheduleMode;
using dreadnought::compositor::FlipScheduleStatus;
using dreadnought::compositor::LatchedFrameGeometry;
using dreadnought::compositor::LatchState;
using dreadnought::compositor::LeaseResult;
using dreadnought::compositor::onVBlankTick;
using dreadnought::compositor::scheduleFlip;
using dreadnought::compositor::SurfaceLayerView;
using dreadnought::compositor::SwapchainLeaseTable;
using dreadnought::compositor::VBlankScheduler;
using dreadnought::driver::FlipResult;
using dreadnought::driver::OutputModeConfig;
using dreadnought::driver::ScanoutBackend;
using dreadnought::isolation::CapabilityDescriptor;
using dreadnought::isolation::FocusDelivery;
using dreadnought::isolation::InputEventKind;
using dreadnought::isolation::InputFocusRouter;
using dreadnought::isolation::kRightManage;
using dreadnought::isolation::kRightRead;
using dreadnought::isolation::kRightWrite;
using dreadnought::isolation::mintDescriptor;
using dreadnought::isolation::ObjectKind;
using dreadnought::isolation::RawInputEvent;
using dreadnought::proto::PixelRect32;
using dreadnought::supervision::beginSnapshot;
using dreadnought::supervision::CalibrationRetentionGuard;
using dreadnought::supervision::CleanupSummary;
using dreadnought::supervision::commitAdoption;
using dreadnought::supervision::DisplaySupervisor;
using dreadnought::supervision::HandshakePhase;
using dreadnought::supervision::kBaseBackoffMs;
using dreadnought::supervision::kMaxRestartAttempts;
using dreadnought::supervision::kMaxSurvivingSurfaces;
using dreadnought::supervision::OrphanTransactionCleaner;
using dreadnought::supervision::PinnedOutputCalibration;
using dreadnought::supervision::preserveOnWmDisconnect;
using dreadnought::supervision::reconcileAfterWmExit;
using dreadnought::supervision::requestSupervisedRestart;
using dreadnought::supervision::RestartSchedule;
using dreadnought::supervision::retainOnCalibratorExit;
using dreadnought::supervision::RetentionSummary;
using dreadnought::supervision::ServiceLifecycleState;
using dreadnought::supervision::SessionSnapshot;
using dreadnought::supervision::SessionSurvivalTable;
using dreadnought::supervision::SnapshotAuthContext;
using dreadnought::supervision::SnapshotWorldView;
using dreadnought::supervision::SupervisedRole;
using dreadnought::supervision::SupervisedSlotState;
using dreadnought::supervision::SupervisorDecision;
using dreadnought::supervision::SurvivingSurfaceRecord;
using dreadnought::supervision::WmDisconnectSummary;
using dreadnought::supervision::WmSnapshotHandshake;
using dreadnought::wm::attachWmSession;
using dreadnought::wm::ConfigureNegotiator;
using dreadnought::wm::ConfigureProposal;
using dreadnought::wm::OutputLayoutGraph;
using dreadnought::wm::OutputPlacement;
using dreadnought::wm::WmAttachResult;
using dreadnought::wm::WmSessionAuthority;

constexpr uint64_t kSupervisorBadge = 0x10170001ULL;
constexpr uint64_t kDisplayBadge    = 0x10170006ULL;
constexpr uint64_t kWmBadge         = 0x10170007ULL;
constexpr uint64_t kCalBadge        = 0x10170008ULL;
constexpr uint64_t kClientBadgeA    = 0x00C10001ULL;
constexpr uint64_t kClientBadgeB    = 0x00C10002ULL;
constexpr uint64_t kRogueBadge      = 0x00BADBADULL;

constexpr CapabilityDescriptor makeCap(
    uint32_t slot, uint64_t gen, uint64_t owner, uint32_t rights, ObjectKind kind = ObjectKind::Surface) noexcept
{
    return mintDescriptor(slot, gen, owner, rights, kind);
}

class CountingBackend final : public ScanoutBackend {
public:
    [[nodiscard]] FlipResult configureMode(const OutputModeConfig& config) noexcept override
    {
        m_mode = config;
        return FlipResult::Ok;
    }

    [[nodiscard]] FlipResult presentBackbuffer(std::span<const uint8_t>) noexcept override
    {
        ++m_flips;
        return FlipResult::Ok;
    }

    [[nodiscard]] OutputModeConfig activeMode() const noexcept override
    {
        return m_mode;
    }

    [[nodiscard]] uint64_t presentCount() const noexcept override
    {
        return m_flips;
    }

private:
    OutputModeConfig m_mode { };
    uint64_t m_flips { 0ULL };
};

TEST(Phase007Unit, DisplaySupervisorBadgeAuthSlotsAndExponentialBackoff)
{
    DisplaySupervisor unconfigured { };
    const CapabilityDescriptor supCap = makeCap(0U, 1ULL, kSupervisorBadge, kRightManage, ObjectKind::Output);
    EXPECT_EQ(requestSupervisedRestart(unconfigured, kSupervisorBadge, supCap, SupervisedRole::Display).decision,
        SupervisorDecision::DeniedUnconfigured);
    SupervisedSlotState emptySlot { };
    EXPECT_FALSE(unconfigured.inspectSlot(SupervisedRole::Display, emptySlot));
    EXPECT_FALSE(unconfigured.markHealthyAfterRecovery(kSupervisorBadge, supCap, SupervisedRole::Display));

    DisplaySupervisor dupBadges { kSupervisorBadge, kDisplayBadge, kDisplayBadge, kCalBadge };
    EXPECT_FALSE(dupBadges.inspectSlot(SupervisedRole::Display, emptySlot));

    DisplaySupervisor supervisor { kSupervisorBadge, kDisplayBadge, kWmBadge, kCalBadge };
    EXPECT_EQ(DisplaySupervisor::computeBackoffMs(0U), kBaseBackoffMs);
    EXPECT_EQ(DisplaySupervisor::computeBackoffMs(1U), 200ULL);
    EXPECT_EQ(DisplaySupervisor::computeBackoffMs(2U), 400ULL);
    EXPECT_EQ(DisplaySupervisor::computeBackoffMs(3U), 800ULL);
    EXPECT_EQ(DisplaySupervisor::computeBackoffMs(4U), 1600ULL);
    EXPECT_EQ(DisplaySupervisor::computeBackoffMs(9U), 1600ULL);

    EXPECT_EQ(requestSupervisedRestart(supervisor, kSupervisorBadge, supCap, static_cast<SupervisedRole>(99U)).decision,
        SupervisorDecision::DeniedInvalidRole);
    EXPECT_FALSE(supervisor.inspectSlot(static_cast<SupervisedRole>(99U), emptySlot));

    const RestartSchedule r1 = requestSupervisedRestart(supervisor, kSupervisorBadge, supCap, SupervisedRole::Display);
    EXPECT_EQ(r1.decision, SupervisorDecision::Scheduled);
    EXPECT_EQ(r1.attemptNumber, 1U);
    EXPECT_EQ(r1.backoffDelayMs, 100ULL);
    EXPECT_EQ(r1.nextState, ServiceLifecycleState::BackoffPending);

    SupervisedSlotState slot { };
    ASSERT_TRUE(supervisor.inspectSlot(SupervisedRole::Display, slot));
    EXPECT_EQ(slot.serviceBadge, kDisplayBadge);
    EXPECT_EQ(slot.totalRestarts, 1U);
    EXPECT_EQ(slot.lastBackoffMs, 100ULL);
    EXPECT_EQ(supervisor.totalRestarts(), 1U);

    EXPECT_FALSE(supervisor.markHealthyAfterRecovery(kRogueBadge, supCap, SupervisedRole::Display));
    EXPECT_TRUE(supervisor.markHealthyAfterRecovery(kSupervisorBadge, supCap, SupervisedRole::Display));
    ASSERT_TRUE(supervisor.inspectSlot(SupervisedRole::Display, slot));
    EXPECT_EQ(slot.state, ServiceLifecycleState::Running);
    EXPECT_EQ(slot.consecutiveAttempts, 0U);
    EXPECT_EQ(slot.lastBackoffMs, 0ULL);
    EXPECT_GE(supervisor.deniedCount(), 2U);
}

TEST(Phase007Unit, SessionSurvivalTablePreservesClientCapabilitiesAndGeometry)
{
    SessionSurvivalTable table { };
    const CapabilityDescriptor capA = makeCap(0U, 10ULL, kClientBadgeA, kRightRead | kRightWrite);
    const CapabilityDescriptor capB = makeCap(1U, 11ULL, kClientBadgeB, kRightRead | kRightWrite);
    const CapabilityDescriptor badCap { };

    EXPECT_FALSE(table.recordClientSurface(
        SurvivingSurfaceRecord { 0U, capA, 1U, 1U, PixelRect32 { 0, 0, 640U, 480U }, 1ULL, 1U, 1U, false, true }));
    EXPECT_FALSE(table.recordClientSurface(
        SurvivingSurfaceRecord { 1U, badCap, 1U, 1U, PixelRect32 { 0, 0, 640U, 480U }, 1ULL, 1U, 1U, false, true }));
    ASSERT_TRUE(table.recordClientSurface(
        SurvivingSurfaceRecord { 10U, capA, 4U, 2U, PixelRect32 { 10, 20, 800U, 600U }, 3ULL, 1U, 2U, false, true }));
    ASSERT_TRUE(table.recordClientSurface(
        SurvivingSurfaceRecord { 10U, capA, 4U, 2U, PixelRect32 { 12, 22, 800U, 600U }, 4ULL, 1U, 2U, false, true }));
    ASSERT_TRUE(table.recordClientSurface(
        SurvivingSurfaceRecord { 11U, capB, 5U, 1U, PixelRect32 { 100, 50, 640U, 480U }, 2ULL, 1U, 1U, false, true }));
    EXPECT_FALSE(table.recordClientSurface(
        SurvivingSurfaceRecord { 10U, capB, 4U, 2U, PixelRect32 { 12, 22, 800U, 600U }, 5ULL, 1U, 2U, false, true }));
    EXPECT_EQ(table.activeCount(), 2U);

    EXPECT_FALSE(table.updateLatchedGeometry(0U, 5ULL, PixelRect32 { 0, 0, 100U, 100U }, 1U));
    EXPECT_FALSE(table.updateLatchedGeometry(99U, 5ULL, PixelRect32 { 0, 0, 100U, 100U }, 1U));
    ASSERT_TRUE(table.updateLatchedGeometry(10U, 6ULL, PixelRect32 { 0, 0, 1024U, 768U }, 3U));

    WmSessionAuthority wmAuth { kWmBadge };
    ASSERT_EQ(attachWmSession(wmAuth, kWmBadge,
                  makeCap(2U, 5ULL, kWmBadge, kRightRead | kRightWrite | kRightManage, ObjectKind::WindowManager)),
        WmAttachResult::Ok);
    const WmDisconnectSummary summary = preserveOnWmDisconnect(table, wmAuth);
    EXPECT_TRUE(summary.wmDetachedCleanly);
    EXPECT_EQ(summary.preservedSurfaceCount, 2U);
    EXPECT_EQ(summary.disconnectEpoch, 1ULL);
    EXPECT_EQ(table.disconnectEpoch(), 1ULL);

    SurvivingSurfaceRecord rec { };
    ASSERT_TRUE(table.findSurface(10U, rec));
    EXPECT_TRUE(rec.survivedWmExit);
    EXPECT_EQ(rec.capability.generation, 10ULL);
    EXPECT_EQ(rec.sharedRegionId, 4U);
    EXPECT_EQ(rec.frontBufferId, 3U);
    EXPECT_EQ(rec.lastLatchedSerial, 6ULL);
    EXPECT_EQ(rec.lastLatchedBounds.width, 1024U);
    EXPECT_FALSE(table.findSurface(999U, rec));
    EXPECT_FALSE(table.recordAt(9U, rec));

    EXPECT_FALSE(table.removeClientSurface(999U));
    EXPECT_TRUE(table.removeClientSurface(10U));
    EXPECT_EQ(table.activeCount(), 1U);
    ASSERT_TRUE(table.recordAt(0U, rec));
    EXPECT_EQ(rec.surfaceId, 11U);
}

TEST(Phase007Unit, OrphanTransactionCleanerCancelsProposalsAndReanchorsFocus)
{
    const std::array<uint32_t, 3U> liveIds { 0U, 11U, 22U };
    EXPECT_EQ(OrphanTransactionCleaner::selectFallbackFocus(22U, liveIds), 22U);
    EXPECT_EQ(OrphanTransactionCleaner::selectFallbackFocus(99U, liveIds), 11U);
    EXPECT_EQ(OrphanTransactionCleaner::selectFallbackFocus(99U, std::span<const uint32_t> { }), 0U);

    ConfigureNegotiator negotiator { };
    ASSERT_TRUE(negotiator.registerSurface(11U, 640U, 480U));
    ASSERT_TRUE(negotiator.registerSurface(22U, 800U, 600U));
    ASSERT_TRUE(negotiator.issueConfigure(ConfigureProposal { 11U, 2ULL, 1024U, 768U, 50ULL }));

    SessionSurvivalTable survival { };
    const CapabilityDescriptor cap11 = makeCap(0U, 1ULL, kClientBadgeA, kRightRead);
    ASSERT_TRUE(survival.recordClientSurface(
        SurvivingSurfaceRecord { 11U, cap11, 1U, 1U, PixelRect32 { 0, 0, 640U, 480U }, 1ULL, 1U, 1U, false, true }));

    InputFocusRouter focusRouter { };
    static_cast<void>(focusRouter.setFocusedSurface(77U));
    const FocusDelivery keyPress = focusRouter.routeRawEvent(RawInputEvent { InputEventKind::KeyDown, 30U, 0, 0 });
    ASSERT_TRUE(keyPress.delivered);

    OrphanTransactionCleaner cleaner { };
    const CleanupSummary summary = reconcileAfterWmExit(cleaner, negotiator, focusRouter, survival);
    EXPECT_EQ(summary.cancelledProposals, 1U);
    EXPECT_EQ(summary.priorFocusSurfaceId, 77U);
    EXPECT_EQ(summary.resolvedFocusSurfaceId, 11U);
    EXPECT_EQ(summary.releasedKeyCount, 1U);
    EXPECT_TRUE(summary.focusChanged);
    EXPECT_EQ(focusRouter.focusedSurface(), 11U);
    EXPECT_EQ(cleaner.cleanupRuns(), 1ULL);
    EXPECT_EQ(cleaner.totalCancelledProposals(), 1ULL);

    const CleanupSummary stable = reconcileAfterWmExit(cleaner, negotiator, focusRouter, survival);
    EXPECT_FALSE(stable.focusChanged);
    EXPECT_EQ(stable.cancelledProposals, 0U);
    EXPECT_EQ(stable.releasedKeyCount, 0U);
}

TEST(Phase007Unit, WmSnapshotHandshakeAtomicSealAndAdoption)
{
    OutputLayoutGraph layout { };
    const std::array<OutputPlacement, 2U> dual { {
        OutputPlacement { 1U, PixelRect32 { 0, 0, 1920U, 1080U }, 1000U },
        OutputPlacement { 2U, PixelRect32 { 1920, 0, 1280U, 720U }, 1000U },
    } };
    ASSERT_TRUE(layout.applyLayout(dual));

    SessionSurvivalTable survival { };
    ASSERT_TRUE(survival.recordClientSurface(SurvivingSurfaceRecord { 10U, makeCap(0U, 1ULL, kClientBadgeA, kRightRead),
        1U, 1U, PixelRect32 { 0, 0, 800U, 600U }, 1ULL, 1U, 1U, true, true }));

    WmSessionAuthority authority { kWmBadge };
    const CapabilityDescriptor wmCap
        = makeCap(2U, 3ULL, kWmBadge, kRightRead | kRightWrite | kRightManage, ObjectKind::WindowManager);
    ASSERT_EQ(attachWmSession(authority, kWmBadge, wmCap), WmAttachResult::Ok);

    WmSnapshotHandshake handshake { };
    EXPECT_EQ(handshake.phase(), HandshakePhase::Idle);
    SessionSnapshot snapshot { };
    const SnapshotAuthContext auth { kWmBadge, 3ULL, 10U };
    const SnapshotWorldView world { &layout, &survival };
    ASSERT_TRUE(beginSnapshot(handshake, authority, auth, world, snapshot));
    EXPECT_TRUE(snapshot.sealed);
    EXPECT_EQ(snapshot.snapshotVersion, 1ULL);
    EXPECT_EQ(snapshot.outputCount, 2U);
    EXPECT_EQ(snapshot.surfaceCount, 1U);
    EXPECT_EQ(snapshot.focusedSurfaceId, 10U);
    EXPECT_EQ(handshake.phase(), HandshakePhase::SnapshotSealed);

    ASSERT_TRUE(commitAdoption(handshake, authority, kWmBadge, 3ULL, snapshot.snapshotVersion));
    EXPECT_EQ(handshake.phase(), HandshakePhase::Adopted);
    EXPECT_EQ(handshake.adoptedVersion(), 1ULL);
    EXPECT_EQ(handshake.adoptionCount(), 1ULL);

    handshake.resetOnWmDisconnect();
    EXPECT_EQ(handshake.phase(), HandshakePhase::Idle);
}

TEST(Phase007Unit, CalibrationRetentionGuardPinsTablesAcrossCalibratorRestarts)
{
    OutputCalibrationMap calMap { };
    ASSERT_TRUE(calMap.registerOutput(1U));
    ASSERT_TRUE(calMap.registerOutput(2U));
    CalibrationAuthority calAuth { kCalBadge };
    const CalibratorCredentials creds { kCalBadge,
        makeCap(3U, 1ULL, kCalBadge, kRightWrite | kRightManage, ObjectKind::Calibrator) };
    const CalibrationLut customTable = makeIdentityTable();
    ASSERT_TRUE(bindOutputTable(calMap, 1U, calAuth, creds, customTable));

    CalibrationRetentionGuard guard { };
    EXPECT_FALSE(guard.pinCommittedOutput(calMap, 99U));
    ASSERT_TRUE(guard.pinCommittedOutput(calMap, 1U));
    ASSERT_TRUE(guard.pinCommittedOutput(calMap, 1U));
    ASSERT_TRUE(guard.pinCommittedOutput(calMap, 2U));
    EXPECT_EQ(guard.pinnedCount(), 2U);

    PinnedOutputCalibration pin1 { };
    ASSERT_TRUE(guard.inspectPinnedOutput(1U, pin1));
    EXPECT_EQ(pin1.pinnedGeneration, 2ULL);
    EXPECT_FALSE(pin1.isBootIdentity);
    EXPECT_FALSE(guard.inspectPinnedOutput(99U, pin1));

    const RetentionSummary summary = retainOnCalibratorExit(guard, calMap);
    EXPECT_EQ(summary.retainedOutputCount, 2U);
    EXPECT_EQ(summary.calibratorDisconnectEpoch, 1ULL);
    EXPECT_TRUE(summary.allGenerationsIntact);
    EXPECT_EQ(guard.disconnectEpoch(), 1ULL);
    EXPECT_TRUE(guard.verifyRetentionAfterRestart(calMap));

    EXPECT_FALSE(guard.unpinDisconnectedOutput(99U));
    EXPECT_TRUE(guard.unpinDisconnectedOutput(2U));
    EXPECT_EQ(guard.pinnedCount(), 1U);

    ASSERT_TRUE(clearOutputTable(calMap, 1U));
    EXPECT_FALSE(guard.verifyRetentionAfterRestart(calMap));
    const RetentionSummary broken = retainOnCalibratorExit(guard, calMap);
    EXPECT_FALSE(broken.allGenerationsIntact);

    // Updating output 1 to a non-identity LUT before exit must refresh the pinned payload.
    CalibrationLut warmLut = makeIdentityTable();
    warmLut.vcgtRed[10]    = 42U;
    ASSERT_TRUE(bindOutputTable(calMap, 1U, calAuth, creds, warmLut));
    ASSERT_TRUE(guard.pinCommittedOutput(calMap, 1U));
    CalibrationLut hotterLut = makeIdentityTable();
    hotterLut.vcgtRed[10]    = 99U;
    ASSERT_TRUE(bindOutputTable(calMap, 1U, calAuth, creds, hotterLut));
    EXPECT_TRUE(retainOnCalibratorExit(guard, calMap).allGenerationsIntact);
    ASSERT_TRUE(clearOutputTable(calMap, 1U));
    EXPECT_EQ(guard.restorePinnedOutputs(calMap, calAuth, creds), 1U);
    CalibrationSnapshot restored { };
    ASSERT_TRUE(lookupOutputTable(calMap, 1U, restored));
    EXPECT_EQ(restored.table.vcgtRed[10], 99U);
}

TEST(Phase007Integration, HotSwapReplacementWmAdoptsLiveSurfacesWithZeroStaleSerials)
{
    WmSessionAuthority wmAuth { kWmBadge };
    ASSERT_EQ(attachWmSession(wmAuth, kWmBadge,
                  makeCap(1U, 1ULL, kWmBadge, kRightRead | kRightWrite | kRightManage, ObjectKind::WindowManager)),
        WmAttachResult::Ok);

    OutputLayoutGraph layout { };
    const std::array<OutputPlacement, 1U> single { {
        OutputPlacement { 1U, PixelRect32 { 0, 0, 1920U, 1080U }, 1000U },
    } };
    ASSERT_TRUE(layout.applyLayout(single));

    SessionSurvivalTable survival { };
    ASSERT_TRUE(survival.recordClientSurface(
        SurvivingSurfaceRecord { 101U, makeCap(0U, 7ULL, kClientBadgeA, kRightRead | kRightWrite), 2U, 1U,
            PixelRect32 { 0, 0, 800U, 600U }, 1ULL, 1U, 1U, false, true }));

    ConfigureNegotiator negotiator { };
    ASSERT_TRUE(negotiator.registerSurface(101U, 800U, 600U));
    ASSERT_TRUE(negotiator.issueConfigure(ConfigureProposal { 101U, 2ULL, 1280U, 720U, 10ULL }));

    InputFocusRouter focusRouter { };
    static_cast<void>(focusRouter.setFocusedSurface(101U));

    const WmDisconnectSummary disc = preserveOnWmDisconnect(survival, wmAuth);
    EXPECT_TRUE(disc.wmDetachedCleanly);
    EXPECT_EQ(disc.preservedSurfaceCount, 1U);

    OrphanTransactionCleaner cleaner { };
    const CleanupSummary clean = reconcileAfterWmExit(cleaner, negotiator, focusRouter, survival);
    EXPECT_EQ(clean.cancelledProposals, 1U);
    EXPECT_EQ(clean.resolvedFocusSurfaceId, 101U);
    EXPECT_FALSE(clean.focusChanged);

    DisplaySupervisor supervisor { kSupervisorBadge, kDisplayBadge, kWmBadge, kCalBadge };
    const CapabilityDescriptor supCap = makeCap(0U, 1ULL, kSupervisorBadge, kRightManage, ObjectKind::Output);
    const RestartSchedule restart
        = requestSupervisedRestart(supervisor, kSupervisorBadge, supCap, SupervisedRole::WindowManager);
    EXPECT_EQ(restart.decision, SupervisorDecision::Scheduled);
    EXPECT_EQ(restart.backoffDelayMs, 100ULL);

    ASSERT_EQ(attachWmSession(wmAuth, kWmBadge,
                  makeCap(1U, 2ULL, kWmBadge, kRightRead | kRightWrite | kRightManage, ObjectKind::WindowManager)),
        WmAttachResult::Ok);
    WmSnapshotHandshake handshake { };
    SessionSnapshot snap { };
    ASSERT_TRUE(beginSnapshot(handshake, wmAuth, SnapshotAuthContext { kWmBadge, 2ULL, focusRouter.focusedSurface() },
        SnapshotWorldView { &layout, &survival }, snap));
    ASSERT_TRUE(commitAdoption(handshake, wmAuth, kWmBadge, 2ULL, snap.snapshotVersion));
    EXPECT_TRUE(supervisor.markHealthyAfterRecovery(kSupervisorBadge, supCap, SupervisedRole::WindowManager));

    LatchedFrameGeometry geom { };
    ASSERT_TRUE(negotiator.evaluateSurfaceLatch(101U, 500ULL, geom));
    EXPECT_EQ(geom.state, LatchState::Steady);
    EXPECT_EQ(geom.widthPx, 800U);
    EXPECT_EQ(geom.heightPx, 600U);
}

TEST(Phase007Integration, CalibratorAndWmRestartsPreserveCalibratedOffscreenComposition)
{
    OutputCalibrationMap calMap { };
    CalibrationAuthority calAuth { kCalBadge };
    const CalibratorCredentials creds { kCalBadge,
        makeCap(4U, 1ULL, kCalBadge, kRightWrite | kRightManage, ObjectKind::Calibrator) };
    ASSERT_TRUE(bindOutputTable(calMap, 1U, calAuth, creds, makeIdentityTable()));

    CalibrationRetentionGuard calGuard { };
    ASSERT_TRUE(calGuard.pinCommittedOutput(calMap, 1U));
    const RetentionSummary ret = retainOnCalibratorExit(calGuard, calMap);
    EXPECT_TRUE(ret.allGenerationsIntact);

    CalibrationSnapshot snap { };
    ASSERT_TRUE(lookupOutputTable(calMap, 1U, snap));
    EXPECT_EQ(snap.generation, 2ULL);

    std::vector<uint32_t> layerPx(64U * 64U, 0xFF336699U);
    std::vector<uint32_t> backbuffer(64U * 64U, 0U);
    std::vector<uint32_t> scanoutGuard(64U * 64U, 0U);
    const std::array<SurfaceLayerView, 1U> layers { {
        SurfaceLayerView { layerPx, 64U, 64U, 64U, 0, 0, PixelEncodingKind::A8R8G8B8, true },
    } };
    const std::array<PixelRect32, 1U> tiles { { PixelRect32 { 0, 0, 64U, 64U } } };
    BackbufferTarget target { 1U, backbuffer, scanoutGuard.data(), 64U, 64U, 64U };
    const DirtyTileBatchInput input { layers, tiles, &snap, 1ULL };
    BackbufferCompositor compositor { };
    CompositedFrame frame { };
    ASSERT_TRUE(compositeDirtyTiles(compositor, target, input, frame));
    EXPECT_EQ(frame.calibrationGeneration, 2ULL);
    EXPECT_TRUE(frame.readyForVBlankFlip);
}

TEST(Phase007System, SixtyHertzTearFreeClientFramesSurviveRepeatedWmCrashes)
{
    WmSessionAuthority wmAuth { kWmBadge };
    DisplaySupervisor supervisor { kSupervisorBadge, kDisplayBadge, kWmBadge, kCalBadge };
    const CapabilityDescriptor supCap = makeCap(0U, 1ULL, kSupervisorBadge, kRightManage, ObjectKind::Output);
    SessionSurvivalTable survival { };
    ASSERT_TRUE(survival.recordClientSurface(
        SurvivingSurfaceRecord { 1U, makeCap(0U, 1ULL, kClientBadgeA, kRightRead | kRightWrite), 1U, 1U,
            PixelRect32 { 0, 0, 64U, 64U }, 1ULL, 1U, 1U, false, true }));

    SwapchainLeaseTable leases { };
    ASSERT_EQ(leases.registerBuffer(1U), LeaseResult::Ok);
    ASSERT_EQ(leases.registerBuffer(2U), LeaseResult::Ok);
    CountingBackend backend { };
    VBlankScheduler scheduler { };
    std::vector<uint32_t> layerPx(64U * 64U, 0xFF4488CCU);
    std::vector<uint32_t> backbuffer(64U * 64U, 0U);
    std::vector<uint32_t> scanoutGuard(64U * 64U, 0U);
    const std::array<SurfaceLayerView, 1U> layers { {
        SurfaceLayerView { layerPx, 64U, 64U, 64U, 0, 0, PixelEncodingKind::A8R8G8B8, true },
    } };
    const std::array<PixelRect32, 1U> tiles { { PixelRect32 { 0, 0, 64U, 64U } } };
    const CalibrationSnapshot calSnap { 1ULL, true, makeIdentityTable() };
    BackbufferCompositor compositor { };

    for (uint64_t tick = 1ULL; tick <= 6ULL; ++tick) {
        if ((tick == 2ULL) || (tick == 4ULL)) {
            ASSERT_EQ(
                attachWmSession(wmAuth, kWmBadge,
                    makeCap(1U, tick, kWmBadge, kRightRead | kRightWrite | kRightManage, ObjectKind::WindowManager)),
                WmAttachResult::Ok);
            const WmDisconnectSummary disc = preserveOnWmDisconnect(survival, wmAuth);
            EXPECT_TRUE(disc.wmDetachedCleanly);
            EXPECT_EQ(disc.preservedSurfaceCount, 1U);
            const RestartSchedule sched
                = requestSupervisedRestart(supervisor, kSupervisorBadge, supCap, SupervisedRole::WindowManager);
            EXPECT_EQ(sched.decision, SupervisorDecision::Scheduled);
        }
        const uint32_t bufId = static_cast<uint32_t>((tick & 1U) + 1U);
        ASSERT_EQ(acquireForComposite(leases, bufId, tick), LeaseResult::Ok);
        BackbufferTarget target { bufId, backbuffer, scanoutGuard.data(), 64U, 64U, 64U };
        CompositedFrame frame { };
        ASSERT_TRUE(
            compositeDirtyTiles(compositor, target, DirtyTileBatchInput { layers, tiles, &calSnap, tick }, frame));
        const std::span<const uint8_t> bytes(
            reinterpret_cast<const uint8_t*>(backbuffer.data()), backbuffer.size() * sizeof(uint32_t));
        EXPECT_EQ(scheduleFlip(scheduler, leases, FlipRequest { frame, bytes, FlipScheduleMode::VBlankSynchronised }),
            FlipScheduleStatus::Ok);
        EXPECT_EQ(onVBlankTick(scheduler, tick, leases, backend), FlipScheduleStatus::Ok);
    }
    EXPECT_EQ(backend.presentCount(), 6ULL);
    EXPECT_EQ(supervisor.totalRestarts(), 2U);
}

TEST(Phase007System, MultiOutputTopologyAndCalibratedTablesSurviveServiceChurn)
{
    OutputLayoutGraph layout { };
    const std::array<OutputPlacement, 2U> dual { {
        OutputPlacement { 1U, PixelRect32 { 0, 0, 1920U, 1080U }, 1000U },
        OutputPlacement { 2U, PixelRect32 { 1920, 0, 3840U, 2160U }, 2000U },
    } };
    ASSERT_TRUE(layout.applyLayout(dual));

    OutputCalibrationMap calMap { };
    CalibrationAuthority calAuth { kCalBadge };
    const CalibratorCredentials creds { kCalBadge,
        makeCap(4U, 1ULL, kCalBadge, kRightWrite | kRightManage, ObjectKind::Calibrator) };
    ASSERT_TRUE(bindOutputTable(calMap, 1U, calAuth, creds, makeIdentityTable()));
    ASSERT_TRUE(bindOutputTable(calMap, 2U, calAuth, creds, makeIdentityTable()));
    ASSERT_TRUE(bindOutputTable(calMap, 2U, calAuth, creds, makeIdentityTable()));

    CalibrationRetentionGuard calGuard { };
    ASSERT_TRUE(calGuard.pinCommittedOutput(calMap, 1U));
    ASSERT_TRUE(calGuard.pinCommittedOutput(calMap, 2U));
    ASSERT_TRUE(retainOnCalibratorExit(calGuard, calMap).allGenerationsIntact);

    SessionSurvivalTable survival { };
    ASSERT_TRUE(survival.recordClientSurface(SurvivingSurfaceRecord { 1U, makeCap(0U, 1ULL, kClientBadgeA, kRightRead),
        1U, 1U, PixelRect32 { 0, 0, 1920U, 1080U }, 1ULL, 1U, 1U, false, true }));
    ASSERT_TRUE(survival.recordClientSurface(SurvivingSurfaceRecord { 2U, makeCap(1U, 2ULL, kClientBadgeB, kRightRead),
        2U, 1U, PixelRect32 { 1920, 0, 1280U, 720U }, 1ULL, 2U, 2U, false, true }));

    WmSessionAuthority wmAuth { kWmBadge };
    ASSERT_EQ(attachWmSession(wmAuth, kWmBadge,
                  makeCap(2U, 9ULL, kWmBadge, kRightRead | kRightWrite | kRightManage, ObjectKind::WindowManager)),
        WmAttachResult::Ok);
    WmSnapshotHandshake handshake { };
    SessionSnapshot snap { };
    ASSERT_TRUE(beginSnapshot(
        handshake, wmAuth, SnapshotAuthContext { kWmBadge, 9ULL, 2U }, SnapshotWorldView { &layout, &survival }, snap));
    EXPECT_EQ(snap.outputCount, 2U);
    EXPECT_EQ(snap.surfaceCount, 2U);
    ASSERT_TRUE(commitAdoption(handshake, wmAuth, kWmBadge, 9ULL, snap.snapshotVersion));
    EXPECT_TRUE(calGuard.verifyRetentionAfterRestart(calMap));
}

TEST(Phase007Security, UnauthenticatedSupervisorRestartAndForgedCapabilityFailClosed)
{
    DisplaySupervisor supervisor { kSupervisorBadge, kDisplayBadge, kWmBadge, kCalBadge };
    const CapabilityDescriptor rogueCap = makeCap(0U, 1ULL, kRogueBadge, kRightManage, ObjectKind::Output);
    const CapabilityDescriptor weakCap  = makeCap(0U, 1ULL, kSupervisorBadge, kRightRead, ObjectKind::Output);
    EXPECT_EQ(requestSupervisedRestart(supervisor, kRogueBadge, rogueCap, SupervisedRole::WindowManager).decision,
        SupervisorDecision::DeniedBadgeMismatch);
    EXPECT_EQ(requestSupervisedRestart(supervisor, 0ULL, weakCap, SupervisedRole::WindowManager).decision,
        SupervisorDecision::DeniedBadgeMismatch);
    EXPECT_EQ(requestSupervisedRestart(supervisor, kSupervisorBadge, weakCap, SupervisedRole::WindowManager).decision,
        SupervisorDecision::DeniedInvalidCapability);
    EXPECT_EQ(supervisor.totalRestarts(), 0U);
    EXPECT_EQ(supervisor.deniedCount(), 3U);
}

TEST(Phase007Security, UnauthenticatedSnapshotAndStaleSessionAdoptionFailClosed)
{
    OutputLayoutGraph layout { };
    const std::array<OutputPlacement, 1U> single { {
        OutputPlacement { 1U, PixelRect32 { 0, 0, 1920U, 1080U }, 1000U },
    } };
    ASSERT_TRUE(layout.applyLayout(single));
    SessionSurvivalTable survival { };
    WmSessionAuthority wmAuth { kWmBadge };
    ASSERT_EQ(attachWmSession(wmAuth, kWmBadge,
                  makeCap(1U, 4ULL, kWmBadge, kRightRead | kRightWrite | kRightManage, ObjectKind::WindowManager)),
        WmAttachResult::Ok);

    WmSnapshotHandshake handshake { };
    SessionSnapshot snap { };
    EXPECT_FALSE(beginSnapshot(handshake, wmAuth, SnapshotAuthContext { kRogueBadge, 4ULL, 0U },
        SnapshotWorldView { &layout, &survival }, snap));
    EXPECT_FALSE(beginSnapshot(
        handshake, wmAuth, SnapshotAuthContext { kWmBadge, 4ULL, 0U }, SnapshotWorldView { nullptr, &survival }, snap));
    EXPECT_FALSE(commitAdoption(handshake, wmAuth, kWmBadge, 4ULL, 1ULL));

    ASSERT_TRUE(beginSnapshot(
        handshake, wmAuth, SnapshotAuthContext { kWmBadge, 4ULL, 0U }, SnapshotWorldView { &layout, &survival }, snap));
    EXPECT_FALSE(commitAdoption(handshake, wmAuth, kRogueBadge, 4ULL, snap.snapshotVersion));
    EXPECT_FALSE(commitAdoption(handshake, wmAuth, kWmBadge, 4ULL, snap.snapshotVersion + 1ULL));
    EXPECT_GE(handshake.rejectedCount(), 5ULL);
}

TEST(Phase007Fault, CrashLoopExhaustsBackoffBudgetAndHaltsInFailedState)
{
    DisplaySupervisor supervisor { kSupervisorBadge, kDisplayBadge, kWmBadge, kCalBadge };
    const CapabilityDescriptor supCap = makeCap(0U, 1ULL, kSupervisorBadge, kRightManage, ObjectKind::Output);
    const std::array<uint64_t, kMaxRestartAttempts> expectedMs { 100ULL, 200ULL, 400ULL, 800ULL, 1600ULL };
    for (uint32_t i = 0U; i < kMaxRestartAttempts; ++i) {
        const RestartSchedule sched
            = requestSupervisedRestart(supervisor, kSupervisorBadge, supCap, SupervisedRole::WindowManager);
        EXPECT_EQ(sched.decision, SupervisorDecision::Scheduled);
        EXPECT_EQ(sched.backoffDelayMs, expectedMs[i]);
    }
    const RestartSchedule exhausted
        = requestSupervisedRestart(supervisor, kSupervisorBadge, supCap, SupervisedRole::WindowManager);
    EXPECT_EQ(exhausted.decision, SupervisorDecision::HaltedBudgetExhausted);
    EXPECT_EQ(exhausted.nextState, ServiceLifecycleState::Failed);
    EXPECT_EQ(exhausted.backoffDelayMs, 0ULL);
    EXPECT_EQ(supervisor.haltedCount(), 1U);
    EXPECT_FALSE(supervisor.markHealthyAfterRecovery(kSupervisorBadge, supCap, SupervisedRole::WindowManager));
    EXPECT_TRUE(supervisor.resetFailedSlot(kSupervisorBadge, supCap, SupervisedRole::WindowManager));
    const RestartSchedule timed
        = requestSupervisedRestart(supervisor, kSupervisorBadge, supCap, SupervisedRole::WindowManager, 1000ULL);
    EXPECT_EQ(timed.decision, SupervisorDecision::Scheduled);
    EXPECT_EQ(
        requestSupervisedRestart(supervisor, kSupervisorBadge, supCap, SupervisedRole::WindowManager, 1050ULL).decision,
        SupervisorDecision::DeniedBackoffActive);
    EXPECT_TRUE(supervisor.markHealthyAfterRecovery(kSupervisorBadge, supCap, SupervisedRole::WindowManager));
    EXPECT_EQ(
        requestSupervisedRestart(supervisor, kSupervisorBadge, supCap, SupervisedRole::WindowManager, UINT64_MAX - 10U)
            .decision,
        SupervisorDecision::Scheduled);
    SupervisedSlotState satSlot { };
    ASSERT_TRUE(supervisor.inspectSlot(SupervisedRole::WindowManager, satSlot));
    EXPECT_EQ(satSlot.nextAllowedRestartMs, UINT64_MAX);
}

TEST(Phase007Fault, ZeroSurvivingSurfacesAndCapacityBoundariesRecoverCleanly)
{
    SessionSurvivalTable survival { };
    for (size_t i = 0U; i < kMaxSurvivingSurfaces; ++i) {
        const uint32_t id = static_cast<uint32_t>(i + 1U);
        ASSERT_TRUE(survival.recordClientSurface(SurvivingSurfaceRecord { id,
            makeCap(static_cast<uint32_t>(i), static_cast<uint64_t>(id), kClientBadgeA, kRightRead), 1U, 1U,
            PixelRect32 { 0, 0, 64U, 64U }, 1ULL, 1U, 1U, false, true }));
    }
    EXPECT_FALSE(
        survival.recordClientSurface(SurvivingSurfaceRecord { 999U, makeCap(0U, 999ULL, kClientBadgeA, kRightRead), 1U,
            1U, PixelRect32 { 0, 0, 64U, 64U }, 1ULL, 1U, 1U, false, true }));

    SessionSurvivalTable empty { };
    ConfigureNegotiator negotiator { };
    InputFocusRouter focusRouter { };
    static_cast<void>(focusRouter.setFocusedSurface(55U));
    OrphanTransactionCleaner cleaner { };
    const CleanupSummary sum = reconcileAfterWmExit(cleaner, negotiator, focusRouter, empty);
    EXPECT_EQ(sum.resolvedFocusSurfaceId, 0U);
    EXPECT_TRUE(sum.focusChanged);
    EXPECT_EQ(focusRouter.focusedSurface(), 0U);

    OutputCalibrationMap calMap { };
    CalibrationRetentionGuard guard { };
    for (size_t i = 0U; i < kMaxCalibratedOutputs; ++i) {
        const uint32_t outId = static_cast<uint32_t>(i + 1U);
        ASSERT_TRUE(calMap.registerOutput(outId));
        ASSERT_TRUE(guard.pinCommittedOutput(calMap, outId));
    }
    EXPECT_EQ(guard.pinnedCount(), kMaxCalibratedOutputs);
}

} // namespace
