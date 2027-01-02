#include "dreadnought/calibrator/CalibrationTableStore.hpp"
#include "dreadnought/compositor/BackbufferCompositor.hpp"
#include "dreadnought/compositor/ResizeLatch.hpp"
#include "dreadnought/isolation/CapabilityDescriptor.hpp"
#include "dreadnought/proto/OutputGeometryWire.hpp"
#include "dreadnought/transport/FrameBatch.hpp"
#include "dreadnought/transport/SubRegionArena.hpp"
#include "dreadnought/wm/ConfigureNegotiator.hpp"
#include "dreadnought/wm/HybridWorkspaceTree.hpp"
#include "dreadnought/wm/LayoutTransaction.hpp"
#include "dreadnought/wm/MonitorWorkspaceMap.hpp"
#include "dreadnought/wm/OutputEvacuation.hpp"
#include "dreadnought/wm/OutputLayoutGraph.hpp"
#include "dreadnought/wm/PlacementPolicy.hpp"
#include "dreadnought/wm/SsdRenderer.hpp"
#include "dreadnought/wm/SurfaceRolePolicy.hpp"
#include "dreadnought/wm/WmSessionAuthority.hpp"

#include <array>
#include <chrono>
#include <cstdint>
#include <gtest/gtest.h>
#include <span>
#include <vector>

namespace {

using dreadnought::calibrator::CalibrationSnapshot;
using dreadnought::calibrator::makeIdentityTable;
using dreadnought::colour::PixelEncodingKind;
using dreadnought::compositor::BackbufferCompositor;
using dreadnought::compositor::BackbufferTarget;
using dreadnought::compositor::CompositedFrame;
using dreadnought::compositor::compositeDirtyTiles;
using dreadnought::compositor::DirtyTileBatchInput;
using dreadnought::compositor::kHungResizeGraceMs;
using dreadnought::compositor::LatchedFrameGeometry;
using dreadnought::compositor::LatchState;
using dreadnought::compositor::SurfaceLayerView;
using dreadnought::isolation::CapabilityDescriptor;
using dreadnought::isolation::kRightManage;
using dreadnought::isolation::kRightRead;
using dreadnought::isolation::kRightWrite;
using dreadnought::isolation::mintDescriptor;
using dreadnought::isolation::ObjectKind;
using dreadnought::proto::PixelRect32;
using dreadnought::transport::ArenaSlice;
using dreadnought::transport::BatchCommand;
using dreadnought::transport::BatchCommandKind;
using dreadnought::transport::BatchCommitStatus;
using dreadnought::transport::CommittedFrameMessage;
using dreadnought::transport::DamageRect;
using dreadnought::transport::FrameBatch;
using dreadnought::transport::SubRegionArena;
using dreadnought::wm::AckConfigureEvent;
using dreadnought::wm::attachWmSession;
using dreadnought::wm::computeLayout;
using dreadnought::wm::ConfigureNegotiator;
using dreadnought::wm::ConfigureProposal;
using dreadnought::wm::DecorationMode;
using dreadnought::wm::detachWmSession;
using dreadnought::wm::evacuateDisconnectedOutput;
using dreadnought::wm::EvacuationReport;
using dreadnought::wm::FloatingEntry;
using dreadnought::wm::FocusPolicyMode;
using dreadnought::wm::HybridWorkspaceTree;
using dreadnought::wm::kMaxEvacuatedSurfaces;
using dreadnought::wm::kMaxFloatingSurfaces;
using dreadnought::wm::kMaxLayoutOpsPerTx;
using dreadnought::wm::kMaxLayoutOutputs;
using dreadnought::wm::kMaxNegotiatedSurfaces;
using dreadnought::wm::kMaxSavedPlacements;
using dreadnought::wm::kMaxTiledSurfaces;
using dreadnought::wm::kMaxWorkspaceMonitors;
using dreadnought::wm::kMaxWorkspacesPerMonitor;
using dreadnought::wm::LayoutOp;
using dreadnought::wm::LayoutOpKind;
using dreadnought::wm::LayoutTransaction;
using dreadnought::wm::LayoutTransactionQueue;
using dreadnought::wm::MonitorWorkspaceMap;
using dreadnought::wm::OutputEvacuation;
using dreadnought::wm::OutputLayoutGraph;
using dreadnought::wm::OutputPlacement;
using dreadnought::wm::PlacementOutcome;
using dreadnought::wm::PlacementPolicy;
using dreadnought::wm::PlacementRequest;
using dreadnought::wm::renderDecorationSlice;
using dreadnought::wm::resolveDecorationMode;
using dreadnought::wm::ResolvedPlacement;
using dreadnought::wm::resolveInitialGeometry;
using dreadnought::wm::RoleNegotiationInput;
using dreadnought::wm::SplitAxis;
using dreadnought::wm::SsdButtonKind;
using dreadnought::wm::SsdChromeMetrics;
using dreadnought::wm::SsdDecorationTarget;
using dreadnought::wm::SsdRenderer;
using dreadnought::wm::SurfaceRole;
using dreadnought::wm::SurfaceRolePolicy;
using dreadnought::wm::switchMonitorWorkspace;
using dreadnought::wm::TileNode;
using dreadnought::wm::TrackedWindowPlacement;
using dreadnought::wm::validateContiguousLayout;
using dreadnought::wm::validateMonotonicSerial;
using dreadnought::wm::WmAttachResult;
using dreadnought::wm::WmSessionAuthority;
using dreadnought::wm::WmSessionState;

constexpr uint64_t kWmBadge    = 0x0000D006ULL;
constexpr uint64_t kRivalBadge = 0x0000BAD6ULL;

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

constexpr CapabilityDescriptor makeWmCap(
    uint64_t ownerBadge, uint64_t generation, uint32_t rights = kRightRead | kRightWrite | kRightManage) noexcept
{
    return mintDescriptor(1U, generation, ownerBadge, rights, ObjectKind::WindowManager);
}

TEST(Phase006Unit, WmSessionAuthorityAndLayoutTransactions)
{
    WmSessionAuthority unconfigured { };
    EXPECT_EQ(unconfigured.expectedBadge(), 0ULL);
    EXPECT_EQ(attachWmSession(unconfigured, kWmBadge, makeWmCap(kWmBadge, 1ULL)), WmAttachResult::DeniedUnconfigured);
    EXPECT_FALSE(unconfigured.forceDisconnectOnExit());

    WmSessionAuthority authority { kWmBadge };
    EXPECT_EQ(authority.expectedBadge(), kWmBadge);
    EXPECT_EQ(authority.sessionState(), WmSessionState::Detached);
    EXPECT_EQ(detachWmSession(authority, kWmBadge), WmAttachResult::DeniedNoActiveSession);
    EXPECT_EQ(attachWmSession(authority, 0ULL, makeWmCap(kWmBadge, 1ULL)), WmAttachResult::DeniedBadgeMismatch);
    EXPECT_EQ(attachWmSession(authority, kWmBadge, makeWmCap(kWmBadge, 1ULL, kRightRead)),
        WmAttachResult::DeniedInvalidCapability);
    EXPECT_EQ(attachWmSession(authority, kWmBadge, makeWmCap(kWmBadge, 7ULL)), WmAttachResult::Ok);
    EXPECT_EQ(authority.sessionState(), WmSessionState::Attached);
    EXPECT_TRUE(authority.isAuthorisedSession(kWmBadge, 7ULL));
    EXPECT_FALSE(authority.isAuthorisedSession(kWmBadge, 8ULL));
    EXPECT_FALSE(authority.isAuthorisedSession(kWmBadge, 0ULL));
    EXPECT_EQ(detachWmSession(authority, kRivalBadge), WmAttachResult::DeniedNoActiveSession);
    EXPECT_TRUE(authority.forceDisconnectOnExit());
    EXPECT_EQ(authority.detachCount(), 1U);
    EXPECT_EQ(attachWmSession(authority, kWmBadge, makeWmCap(kWmBadge, 9ULL)), WmAttachResult::Ok);

    LayoutTransactionQueue queue { };
    EXPECT_FALSE(validateMonotonicSerial(0ULL, 0ULL));
    EXPECT_TRUE(validateMonotonicSerial(1ULL, 0ULL));

    LayoutTransaction badTx { };
    EXPECT_FALSE(queue.beginTransaction(0ULL, badTx));
    EXPECT_FALSE(queue.commitTransaction(authority, kWmBadge, 9ULL, badTx));

    LayoutTransaction tx { };
    ASSERT_TRUE(queue.beginTransaction(10ULL, tx));
    EXPECT_FALSE(LayoutTransactionQueue::appendOp(tx, LayoutOp { LayoutOpKind::SetBounds, 0U, 1U, PixelRect32 { } }));
    EXPECT_FALSE(LayoutTransactionQueue::appendOp(tx, LayoutOp { LayoutOpKind::SetBounds, 11U, 1U, PixelRect32 { } }));
    EXPECT_FALSE(
        LayoutTransactionQueue::appendOp(tx, LayoutOp { static_cast<LayoutOpKind>(99U), 11U, 1U, PixelRect32 { } }));
    EXPECT_FALSE(queue.commitTransaction(authority, kWmBadge, 9ULL, tx));
    ASSERT_TRUE(LayoutTransactionQueue::appendOp(
        tx, LayoutOp { LayoutOpKind::SetBounds, 11U, 1U, PixelRect32 { 0, 0, 800U, 600U } }));
    ASSERT_TRUE(
        LayoutTransactionQueue::appendOp(tx, LayoutOp { LayoutOpKind::AssignWorkspace, 11U, 2U, PixelRect32 { } }));
    ASSERT_TRUE(LayoutTransactionQueue::appendOp(tx, LayoutOp { LayoutOpKind::SetFocus, 11U, 2U, PixelRect32 { } }));
    ASSERT_TRUE(
        LayoutTransactionQueue::appendOp(tx, LayoutOp { LayoutOpKind::RaiseSurface, 12U, 2U, PixelRect32 { } }));
    EXPECT_TRUE(queue.commitTransaction(authority, kWmBadge, 9ULL, tx));
    EXPECT_EQ(queue.lastCommittedSerial(), 10ULL);
    EXPECT_EQ(queue.lastFocusedSurfaceId(), 11U);
    EXPECT_EQ(queue.committedCount(), 1ULL);
    EXPECT_GE(queue.rejectedCount(), 2ULL);

    LayoutTransaction fullTx { };
    ASSERT_TRUE(queue.beginTransaction(11ULL, fullTx));
    for (size_t i = 0U; i < kMaxLayoutOpsPerTx; ++i) {
        ASSERT_TRUE(LayoutTransactionQueue::appendOp(
            fullTx, LayoutOp { LayoutOpKind::RaiseSurface, static_cast<uint32_t>(i + 1U), 1U, PixelRect32 { } }));
    }
    EXPECT_FALSE(
        LayoutTransactionQueue::appendOp(fullTx, LayoutOp { LayoutOpKind::RaiseSurface, 999U, 1U, PixelRect32 { } }));
    fullTx.opCount = kMaxLayoutOpsPerTx + 1U;
    EXPECT_FALSE(queue.commitTransaction(authority, kWmBadge, 9ULL, fullTx));

    EXPECT_EQ(detachWmSession(authority, kWmBadge), WmAttachResult::Ok);
    EXPECT_EQ(authority.detachCount(), 2U);
    EXPECT_GE(authority.deniedCount(), 4U);
}

TEST(Phase006Unit, ConfigureNegotiatorAndFocusPolicyToggle)
{
    ConfigureNegotiator neg { };
    EXPECT_EQ(neg.focusPolicyMode(), FocusPolicyMode::ClickToFocus);
    EXPECT_EQ(neg.activeSurfaceCount(), 0U);
    EXPECT_FALSE(neg.registerSurface(0U, 640U, 480U));
    EXPECT_FALSE(neg.registerSurface(1U, 0U, 480U));
    EXPECT_FALSE(neg.unregisterSurface(0U));
    EXPECT_FALSE(neg.unregisterSurface(99U));
    ASSERT_TRUE(neg.registerSurface(1U, 640U, 480U));
    EXPECT_FALSE(neg.registerSurface(1U, 800U, 600U));
    EXPECT_EQ(neg.activeSurfaceCount(), 1U);

    EXPECT_EQ(neg.resolveFocusTarget(1U, false), 0U);
    EXPECT_EQ(neg.resolveFocusTarget(1U, true), 1U);
    EXPECT_EQ(neg.resolveFocusTarget(99U, true), 0U);
    neg.setFocusPolicyMode(FocusPolicyMode::FocusFollowsPointer);
    EXPECT_EQ(neg.focusPolicyMode(), FocusPolicyMode::FocusFollowsPointer);
    neg.setFocusPolicyMode(static_cast<FocusPolicyMode>(99U));
    EXPECT_EQ(neg.focusPolicyMode(), FocusPolicyMode::FocusFollowsPointer);
    EXPECT_EQ(neg.resolveFocusTarget(1U, false), 1U);

    EXPECT_FALSE(neg.issueConfigure(ConfigureProposal { 99U, 2ULL, 800U, 600U, 10ULL }));
    EXPECT_FALSE(neg.issueConfigure(ConfigureProposal { 1U, 1ULL, 800U, 600U, 10ULL }));
    EXPECT_FALSE(neg.receiveAckConfigure(AckConfigureEvent { 1U, 2ULL, 800U, 600U }));
    ASSERT_TRUE(neg.issueConfigure(ConfigureProposal { 1U, 2ULL, 800U, 600U, 10ULL }));
    EXPECT_FALSE(neg.receiveAckConfigure(AckConfigureEvent { 1U, 2ULL, 640U, 480U }));
    EXPECT_FALSE(neg.receiveAckConfigure(AckConfigureEvent { 1U, 3ULL, 800U, 600U }));
    ASSERT_TRUE(neg.receiveAckConfigure(AckConfigureEvent { 1U, 2ULL, 800U, 600U }));

    LatchedFrameGeometry geom { };
    EXPECT_FALSE(neg.evaluateSurfaceLatch(99U, 20ULL, geom));
    ASSERT_TRUE(neg.evaluateSurfaceLatch(1U, 20ULL, geom));
    EXPECT_EQ(geom.state, LatchState::CoLatchedAck);
    EXPECT_EQ(geom.widthPx, 800U);
    EXPECT_EQ(geom.heightPx, 600U);

    EXPECT_TRUE(neg.unregisterSurface(1U));
    EXPECT_EQ(neg.activeSurfaceCount(), 0U);

    for (size_t i = 0U; i < kMaxNegotiatedSurfaces; ++i) {
        ASSERT_TRUE(neg.registerSurface(static_cast<uint32_t>(i + 1U), 320U, 240U));
    }
    EXPECT_FALSE(neg.registerSurface(999U, 320U, 240U));
}

TEST(Phase006Unit, OutputLayoutGraphAndEvacuation)
{
    OutputLayoutGraph graph { };
    const std::array<OutputPlacement, 3U> chain { {
        OutputPlacement { 1U, PixelRect32 { 0, 0, 1920U, 1080U }, 1000U },
        OutputPlacement { 2U, PixelRect32 { 1920, 0, 1920U, 1080U }, 2000U },
        OutputPlacement { 3U, PixelRect32 { 0, 1080, 1280U, 720U }, 1000U },
    } };
    ASSERT_TRUE(graph.applyLayout(chain));
    EXPECT_EQ(graph.outputCount(), 3U);
    EXPECT_EQ(graph.revision(), 1ULL);

    OutputPlacement found { };
    EXPECT_TRUE(graph.findOutput(2U, found));
    EXPECT_EQ(found.scaleMilli, 2000U);
    EXPECT_FALSE(graph.findOutput(99U, found));
    EXPECT_TRUE(graph.outputAt(0U, found));
    EXPECT_EQ(found.outputId, 1U);
    EXPECT_FALSE(graph.outputAt(5U, found));

    OutputPlacement survivor { };
    EXPECT_TRUE(graph.primarySurvivorExcluding(1U, survivor));
    EXPECT_EQ(survivor.outputId, 2U);

    const std::array<OutputPlacement, 1U> single { {
        OutputPlacement { 1U, PixelRect32 { 0, 0, 1920U, 1080U }, 1000U },
    } };
    OutputLayoutGraph singleGraph { };
    ASSERT_TRUE(singleGraph.applyLayout(single));
    EXPECT_FALSE(singleGraph.primarySurvivorExcluding(1U, survivor));

    OutputEvacuation evac { };
    EXPECT_FALSE(
        evac.trackSurface(TrackedWindowPlacement { 0U, 1U, 1U, PixelRect32 { 0, 0, 100U, 100U }, false, true }));
    EXPECT_FALSE(evac.removeSurface(77U));
    ASSERT_TRUE(
        evac.trackSurface(TrackedWindowPlacement { 10U, 2U, 3U, PixelRect32 { 2500, 300, 1200U, 900U }, false, true }));
    ASSERT_TRUE(evac.trackSurface(
        TrackedWindowPlacement { 10U, 2U, 3U, PixelRect32 { 2000, -100, 2400U, 1400U }, false, true }));
    ASSERT_TRUE(
        evac.trackSurface(TrackedWindowPlacement { 11U, 1U, 1U, PixelRect32 { 10, 10, 400U, 300U }, false, true }));
    EXPECT_EQ(evac.activeSurfaceCount(), 2U);

    EvacuationReport report { };
    EXPECT_FALSE(evacuateDisconnectedOutput(evac, 0U, graph, report));
    EXPECT_FALSE(report.zeroStranded);
    ASSERT_TRUE(evacuateDisconnectedOutput(evac, 2U, graph, report));
    EXPECT_TRUE(report.zeroStranded);
    EXPECT_EQ(report.targetOutputId, 1U);
    EXPECT_EQ(report.migratedCount, 1U);
    EXPECT_EQ(report.parkedCount, 0U);

    TrackedWindowPlacement migrated { };
    ASSERT_TRUE(evac.querySurface(10U, migrated));
    EXPECT_EQ(migrated.outputId, 1U);
    EXPECT_FALSE(migrated.parkedHeadless);
    EXPECT_EQ(migrated.bounds.width, 1920U);
    EXPECT_EQ(migrated.bounds.height, 1080U);
    EXPECT_FALSE(evac.querySurface(999U, migrated));

    EXPECT_TRUE(evac.removeSurface(11U));
    EXPECT_EQ(evac.activeSurfaceCount(), 1U);

    EvacuationReport headless { };
    ASSERT_TRUE(evacuateDisconnectedOutput(evac, 1U, singleGraph, headless));
    EXPECT_TRUE(headless.zeroStranded);
    EXPECT_EQ(headless.targetOutputId, 0U);
    EXPECT_EQ(headless.parkedCount, 1U);
    EXPECT_EQ(evac.restoreParkedToOutput(OutputPlacement { 0U, PixelRect32 { 0, 0, 100U, 100U }, 1000U }), 0U);
    EXPECT_EQ(evac.restoreParkedToOutput(OutputPlacement { 5U, PixelRect32 { 100, 100, 1280U, 720U }, 1000U }), 1U);
    ASSERT_TRUE(evac.querySurface(10U, migrated));
    EXPECT_EQ(migrated.outputId, 5U);
    EXPECT_FALSE(migrated.parkedHeadless);

    for (size_t i = 0U; i < kMaxEvacuatedSurfaces; ++i) {
        static_cast<void>(evac.trackSurface(TrackedWindowPlacement {
            static_cast<uint32_t>(i + 1U), 5U, 1U, PixelRect32 { 0, 0, 64U, 64U }, false, true }));
    }
    EXPECT_FALSE(
        evac.trackSurface(TrackedWindowPlacement { 999U, 5U, 1U, PixelRect32 { 0, 0, 64U, 64U }, false, true }));
}

TEST(Phase006Unit, HybridWorkspaceTreeAndMonitorWorkspaceMap)
{
    HybridWorkspaceTree tree { };
    EXPECT_FALSE(computeLayout(tree, PixelRect32 { 0, 0, 16U, 16U }));
    EXPECT_FALSE(computeLayout(tree, PixelRect32 { 0, 0, 32768U, 1080U }));
    EXPECT_FALSE(computeLayout(tree, PixelRect32 { 2147483600, 0, 128U, 128U }));
    EXPECT_EQ(HybridWorkspaceTree::clampSplit(1U, 500U), 1U);
    EXPECT_EQ(HybridWorkspaceTree::clampSplit(2U, 100U), 1U);
    EXPECT_EQ(HybridWorkspaceTree::clampSplit(10U, 1000U), 9U);
    EXPECT_EQ(HybridWorkspaceTree::clampSplit(1000U, 999U), 999U);
    EXPECT_TRUE(computeLayout(tree, PixelRect32 { 0, 0, 1920U, 1080U }));
    EXPECT_EQ(tree.layoutVersion(), 1ULL);

    EXPECT_FALSE(tree.insertTiled(0U, SplitAxis::Vertical, 500U));
    EXPECT_FALSE(tree.insertTiled(1U, static_cast<SplitAxis>(99U), 500U));
    EXPECT_FALSE(tree.insertTiled(1U, SplitAxis::Vertical, 50U));
    EXPECT_EQ(HybridWorkspaceTree::clampSplit(40000000U, 500U), 20000000U);
    EXPECT_FALSE(tree.insertTiled(1U, SplitAxis::Vertical, 950U));
    ASSERT_TRUE(tree.insertTiled(1U, SplitAxis::Vertical, 500U));
    EXPECT_FALSE(tree.insertTiled(1U, SplitAxis::Vertical, 500U));
    ASSERT_TRUE(tree.insertTiled(2U, SplitAxis::Horizontal, 400U));
    ASSERT_TRUE(tree.insertTiled(3U, SplitAxis::Vertical, 600U));
    EXPECT_EQ(tree.tiledCount(), 3U);

    ASSERT_TRUE(computeLayout(tree, PixelRect32 { 0, 0, 1920U, 1080U }));
    TileNode n0 { };
    TileNode n1 { };
    TileNode n2 { };
    ASSERT_TRUE(tree.tiledNodeAt(0U, n0));
    ASSERT_TRUE(tree.tiledNodeAt(1U, n1));
    ASSERT_TRUE(tree.tiledNodeAt(2U, n2));
    TileNode unused { };
    EXPECT_FALSE(tree.tiledNodeAt(9U, unused));
    EXPECT_EQ(n0.bounds.width, 639U);
    EXPECT_EQ(n1.bounds.height, 432U);
    EXPECT_EQ(n2.bounds.width, 1281U);
    EXPECT_EQ(n2.bounds.height, 648U);

    EXPECT_FALSE(tree.removeTiled(99U));
    EXPECT_TRUE(tree.removeTiled(2U));
    EXPECT_EQ(tree.tiledCount(), 2U);

    HybridWorkspaceTree horiz3 { };
    ASSERT_TRUE(horiz3.insertTiled(1U, SplitAxis::Horizontal, 500U));
    ASSERT_TRUE(horiz3.insertTiled(2U, SplitAxis::Vertical, 500U));
    ASSERT_TRUE(horiz3.insertTiled(3U, SplitAxis::Vertical, 500U));
    ASSERT_TRUE(computeLayout(horiz3, PixelRect32 { 0, 0, 1920U, 1080U }));
    TileNode h0 { };
    ASSERT_TRUE(horiz3.tiledNodeAt(0U, h0));
    EXPECT_EQ(h0.bounds.width, 1920U);
    EXPECT_LT(h0.bounds.height, 1080U);

    HybridWorkspaceTree horiz4 { };
    ASSERT_TRUE(horiz4.insertTiled(1U, SplitAxis::Horizontal, 500U));
    ASSERT_TRUE(horiz4.insertTiled(2U, SplitAxis::Vertical, 500U));
    ASSERT_TRUE(horiz4.insertTiled(3U, SplitAxis::Vertical, 500U));
    ASSERT_TRUE(horiz4.insertTiled(4U, SplitAxis::Vertical, 500U));
    ASSERT_TRUE(computeLayout(horiz4, PixelRect32 { 0, 0, 1920U, 1080U }));
    TileNode q0 { };
    ASSERT_TRUE(horiz4.tiledNodeAt(0U, q0));
    EXPECT_EQ(q0.bounds.width, 960U);
    EXPECT_EQ(q0.bounds.height, 540U);

    EXPECT_FALSE(tree.floatingLayer().insertFloating(0U, PixelRect32 { 0, 0, 100U, 100U }));
    EXPECT_FALSE(tree.floatingLayer().raiseToFront(55U));
    EXPECT_FALSE(tree.floatingLayer().removeFloating(55U));
    ASSERT_TRUE(tree.floatingLayer().insertFloating(20U, PixelRect32 { 10, 10, 200U, 150U }));
    ASSERT_TRUE(tree.floatingLayer().insertFloating(21U, PixelRect32 { 50, 50, 220U, 180U }));
    ASSERT_TRUE(tree.floatingLayer().insertFloating(20U, PixelRect32 { 12, 12, 210U, 160U }));
    EXPECT_EQ(tree.floatingLayer().count(), 2U);

    FloatingEntry top { };
    EXPECT_FALSE(tree.floatingLayer().entryAt(5U, top));
    ASSERT_TRUE(tree.floatingLayer().entryAt(1U, top));
    EXPECT_EQ(top.surfaceId, 20U);
    EXPECT_TRUE(tree.floatingLayer().removeFloating(21U));
    EXPECT_EQ(tree.floatingLayer().count(), 1U);

    const HybridWorkspaceTree& constTree = tree;
    EXPECT_EQ(constTree.floatingLayer().count(), 1U);

    for (size_t i = 0U; i < kMaxFloatingSurfaces; ++i) {
        static_cast<void>(
            tree.floatingLayer().insertFloating(static_cast<uint32_t>(100U + i), PixelRect32 { 0, 0, 64U, 64U }));
    }
    EXPECT_FALSE(tree.floatingLayer().insertFloating(999U, PixelRect32 { 0, 0, 64U, 64U }));

    MonitorWorkspaceMap wsMap { };
    EXPECT_FALSE(wsMap.bindMonitor(0U, 1U));
    EXPECT_FALSE(wsMap.bindMonitor(1U, 0U));
    EXPECT_FALSE(wsMap.bindMonitor(1U, kMaxWorkspacesPerMonitor + 1U));
    ASSERT_TRUE(wsMap.bindMonitor(1U, 1U));
    EXPECT_FALSE(wsMap.bindMonitor(1U, 2U));
    ASSERT_TRUE(wsMap.bindMonitor(2U, 4U));
    EXPECT_EQ(wsMap.boundMonitorCount(), 2U);
    EXPECT_EQ(wsMap.activeWorkspaceFor(0U), 0U);
    EXPECT_EQ(wsMap.previousWorkspaceFor(99U), 0U);
    EXPECT_FALSE(switchMonitorWorkspace(wsMap, 99U, 2U));
    EXPECT_FALSE(switchMonitorWorkspace(wsMap, 1U, 0U));
    ASSERT_TRUE(switchMonitorWorkspace(wsMap, 1U, 3U));
    ASSERT_TRUE(switchMonitorWorkspace(wsMap, 1U, 3U));
    EXPECT_EQ(wsMap.activeWorkspaceFor(1U), 3U);
    EXPECT_EQ(wsMap.previousWorkspaceFor(1U), 1U);
    EXPECT_EQ(wsMap.activeWorkspaceFor(2U), 4U);
    EXPECT_EQ(wsMap.totalSwitches(), 1ULL);
    EXPECT_FALSE(wsMap.unbindMonitor(99U));
    EXPECT_TRUE(wsMap.unbindMonitor(2U));
    EXPECT_EQ(wsMap.boundMonitorCount(), 1U);

    for (size_t i = 0U; i < kMaxWorkspaceMonitors; ++i) {
        static_cast<void>(wsMap.bindMonitor(static_cast<uint32_t>(10U + i), 1U));
    }
    EXPECT_FALSE(wsMap.bindMonitor(999U, 1U));
}

TEST(Phase006Unit, PlacementPolicySsdRendererAndSurfaceRolePolicy)
{
    PlacementPolicy policy { };
    const PixelRect32 output { 100, 50, 1920U, 1080U };
    EXPECT_FALSE(policy.recordSavedPlacement(0ULL, 1U, PixelRect32 { 0, 0, 100U, 100U }));
    EXPECT_FALSE(policy.removeSavedPlacement(123ULL));
    ASSERT_TRUE(policy.recordSavedPlacement(42ULL, 3U, PixelRect32 { 50, 10, 2400U, 1200U }));
    ASSERT_TRUE(policy.recordSavedPlacement(42ULL, 4U, PixelRect32 { 50, 2000, 2400U, 1200U }));
    EXPECT_EQ(policy.savedCount(), 1U);

    const ResolvedPlacement restored
        = resolveInitialGeometry(policy, PlacementRequest { 42ULL, output, 800U, 600U, false, false, PixelRect32 { } });
    EXPECT_EQ(restored.outcome, PlacementOutcome::RestoredSaved);
    EXPECT_EQ(restored.workspaceId, 4U);
    EXPECT_EQ(restored.bounds.x, 100);
    EXPECT_EQ(restored.bounds.y, 50);
    EXPECT_EQ(restored.bounds.width, 1920U);
    EXPECT_EQ(restored.bounds.height, 1080U);
    EXPECT_EQ(policy.restoredCount(), 1ULL);

    const ResolvedPlacement centred
        = resolveInitialGeometry(policy, PlacementRequest { 77ULL, output, 800U, 600U, false, false, PixelRect32 { } });
    EXPECT_EQ(centred.outcome, PlacementOutcome::DefaultCentred);
    EXPECT_EQ(centred.bounds.x, 660);
    EXPECT_EQ(centred.bounds.y, 290);

    const ResolvedPlacement wmGlobal = resolveInitialGeometry(
        policy, PlacementRequest { 77ULL, output, 800U, 600U, true, true, PixelRect32 { 5000, -200, 640U, 480U } });
    EXPECT_EQ(wmGlobal.outcome, PlacementOutcome::AcceptedWmGlobal);
    EXPECT_EQ(wmGlobal.bounds.x, 1380);
    EXPECT_EQ(wmGlobal.bounds.y, 50);

    const ResolvedPlacement badGlobal = resolveInitialGeometry(
        policy, PlacementRequest { 77ULL, output, 800U, 600U, true, true, PixelRect32 { 0, 0, 0U, 480U } });
    EXPECT_EQ(badGlobal.outcome, PlacementOutcome::RejectedInvalidRequest);

    const ResolvedPlacement badReq = resolveInitialGeometry(
        policy, PlacementRequest { 77ULL, PixelRect32 { 0, 0, 0U, 100U }, 800U, 600U, false, false, PixelRect32 { } });
    EXPECT_EQ(badReq.outcome, PlacementOutcome::RejectedInvalidRequest);

    EXPECT_TRUE(policy.removeSavedPlacement(42ULL));
    EXPECT_EQ(policy.savedCount(), 0U);
    for (size_t i = 0U; i < kMaxSavedPlacements; ++i) {
        ASSERT_TRUE(policy.recordSavedPlacement(static_cast<uint64_t>(i + 1U), 1U, PixelRect32 { 0, 0, 64U, 64U }));
    }
    EXPECT_FALSE(policy.recordSavedPlacement(999ULL, 1U, PixelRect32 { 0, 0, 64U, 64U }));

    SsdChromeMetrics metrics { };
    EXPECT_EQ(SsdRenderer::hitTestChrome(500U, 5U, 400U, metrics), SsdButtonKind::None);
    EXPECT_EQ(SsdRenderer::hitTestChrome(390U, 10U, 400U, metrics), SsdButtonKind::Close);
    EXPECT_EQ(SsdRenderer::hitTestChrome(370U, 10U, 400U, metrics), SsdButtonKind::Maximise);
    EXPECT_EQ(SsdRenderer::hitTestChrome(350U, 10U, 400U, metrics), SsdButtonKind::Minimise);
    EXPECT_EQ(SsdRenderer::hitTestChrome(100U, 10U, 400U, metrics), SsdButtonKind::TitleDrag);
    EXPECT_EQ(SsdRenderer::hitTestChrome(10U, 10U, 40U, metrics), SsdButtonKind::TitleDrag);
    EXPECT_EQ(SsdRenderer::hitTestChrome(30U, 10U, 40U, metrics), SsdButtonKind::Close);
    SsdChromeMetrics overflowMetrics { };
    overflowMetrics.buttonSizePx = 0x80000000U;
    EXPECT_EQ(SsdRenderer::hitTestChrome(5U, 5U, 400U, overflowMetrics), SsdButtonKind::TitleDrag);

    SurfaceRolePolicy rolePolicy { };
    EXPECT_EQ(resolveDecorationMode(rolePolicy, RoleNegotiationInput { SurfaceRole::Toplevel, false, false }),
        DecorationMode::ServerSideDecorated);
    EXPECT_EQ(resolveDecorationMode(rolePolicy, RoleNegotiationInput { SurfaceRole::Dialog, false, true }),
        DecorationMode::ServerSideDecorated);
    EXPECT_EQ(resolveDecorationMode(rolePolicy, RoleNegotiationInput { SurfaceRole::Popup, true, false }),
        DecorationMode::NoDecorations);
    EXPECT_EQ(resolveDecorationMode(rolePolicy, RoleNegotiationInput { SurfaceRole::Borderless, true, false }),
        DecorationMode::NoDecorations);
    EXPECT_EQ(resolveDecorationMode(rolePolicy, RoleNegotiationInput { SurfaceRole::Fullscreen, true, false }),
        DecorationMode::NoDecorations);
    EXPECT_EQ(resolveDecorationMode(rolePolicy, RoleNegotiationInput { SurfaceRole::Invalid, false, false }),
        DecorationMode::RejectedRole);
    EXPECT_EQ(resolveDecorationMode(rolePolicy, RoleNegotiationInput { static_cast<SurfaceRole>(99U), true, false }),
        DecorationMode::RejectedRole);
    EXPECT_EQ(rolePolicy.ssdCount(), 2ULL);
    EXPECT_EQ(rolePolicy.borderlessCount(), 3ULL);
    EXPECT_EQ(rolePolicy.rejectedCount(), 2ULL);
}

TEST(Phase006Integration, LayoutTransactionsDriveConfigureAndResizeLatch)
{
    WmSessionAuthority authority { kWmBadge };
    ASSERT_EQ(attachWmSession(authority, kWmBadge, makeWmCap(kWmBadge, 3ULL)), WmAttachResult::Ok);

    LayoutTransactionQueue txQueue { };
    LayoutTransaction tx { };
    ASSERT_TRUE(txQueue.beginTransaction(1ULL, tx));
    ASSERT_TRUE(LayoutTransactionQueue::appendOp(
        tx, LayoutOp { LayoutOpKind::SetBounds, 7U, 1U, PixelRect32 { 0, 0, 1280U, 720U } }));
    ASSERT_TRUE(txQueue.commitTransaction(authority, kWmBadge, 3ULL, tx));

    ConfigureNegotiator negotiator { };
    ASSERT_TRUE(negotiator.registerSurface(7U, 640U, 480U));
    ASSERT_TRUE(negotiator.issueConfigure(ConfigureProposal { 7U, 2ULL, 1280U, 720U, 100ULL }));

    LatchedFrameGeometry held { };
    ASSERT_TRUE(negotiator.evaluateSurfaceLatch(7U, 120ULL, held));
    EXPECT_EQ(held.widthPx, 640U);
    EXPECT_EQ(held.heightPx, 480U);

    ASSERT_TRUE(negotiator.receiveAckConfigure(AckConfigureEvent { 7U, 2ULL, 1280U, 720U }));
    LatchedFrameGeometry committed { };
    ASSERT_TRUE(negotiator.evaluateSurfaceLatch(7U, 130ULL, committed));
    EXPECT_EQ(committed.state, LatchState::CoLatchedAck);
    EXPECT_EQ(committed.serial, 2ULL);
    EXPECT_EQ(committed.widthPx, 1280U);
    EXPECT_EQ(committed.heightPx, 720U);
}

TEST(Phase006Integration, SsdChromeInSubRegionArenaCompositesWithClientSurface)
{
    constexpr uint32_t kWidth       = 128U;
    constexpr uint32_t kTitleHeight = 28U;
    constexpr uint32_t kTotalHeight = 128U;

    SubRegionArena arena { };
    ASSERT_TRUE(arena.init(1U, 65536U));
    SsdChromeMetrics metrics { };
    metrics.titleHeightPx = kTitleHeight;
    ArenaSlice slice { };
    ASSERT_TRUE(SsdRenderer::allocateChromeSlice(arena, kWidth, metrics, slice));

    std::vector<uint32_t> chromePixels(static_cast<size_t>(kWidth) * static_cast<size_t>(kTitleHeight), 0U);
    SsdDecorationTarget target { kWidth, kTitleHeight, true, slice, chromePixels };
    SsdRenderer renderer { };
    ASSERT_TRUE(renderDecorationSlice(renderer, target, metrics));
    EXPECT_EQ(renderer.renderedSlices(), 1ULL);
    EXPECT_EQ(chromePixels[0], metrics.borderColour);

    std::vector<uint32_t> clientPixels(
        static_cast<size_t>(kWidth) * static_cast<size_t>(kTotalHeight - kTitleHeight), 0xFF224466U);
    std::vector<uint32_t> backbuffer(static_cast<size_t>(kWidth) * static_cast<size_t>(kTotalHeight), 0U);
    std::vector<uint32_t> scanoutGuard(static_cast<size_t>(kWidth) * static_cast<size_t>(kTotalHeight), 0U);

    const std::array<SurfaceLayerView, 2U> layers { {
        SurfaceLayerView { chromePixels, kWidth, kTitleHeight, kWidth, 0, 0, PixelEncodingKind::A8R8G8B8, true },
        SurfaceLayerView { clientPixels, kWidth, kTotalHeight - kTitleHeight, kWidth, 0,
            static_cast<int32_t>(kTitleHeight), PixelEncodingKind::A8R8G8B8, true },
    } };
    const std::array<PixelRect32, 4U> tiles { {
        PixelRect32 { 0, 0, 64U, 64U },
        PixelRect32 { 64, 0, 64U, 64U },
        PixelRect32 { 0, 64, 64U, 64U },
        PixelRect32 { 64, 64, 64U, 64U },
    } };
    const CalibrationSnapshot snapshot { 1ULL, true, makeIdentityTable() };
    BackbufferTarget bbTarget { 1U, backbuffer, scanoutGuard.data(), kWidth, kTotalHeight, kWidth };
    const DirtyTileBatchInput batch { layers, tiles, &snapshot, 1ULL };
    CompositedFrame frame { };
    BackbufferCompositor compositor { };
    ASSERT_TRUE(compositeDirtyTiles(compositor, bbTarget, batch, frame));
    EXPECT_TRUE(frame.readyForVBlankFlip);
    EXPECT_EQ(frame.tilesProcessed, 4U);
    EXPECT_NE(backbuffer[0], 0U);
}

TEST(Phase006System, MultiMonitorHotUnplugEvacuationAndWorkspaceIsolation)
{
    OutputLayoutGraph layout { };
    const std::array<OutputPlacement, 2U> dual { {
        OutputPlacement { 1U, PixelRect32 { 0, 0, 1920U, 1080U }, 1000U },
        OutputPlacement { 2U, PixelRect32 { 1920, 0, 1280U, 720U }, 1000U },
    } };
    ASSERT_TRUE(layout.applyLayout(dual));

    MonitorWorkspaceMap wsMap { };
    ASSERT_TRUE(wsMap.bindMonitor(1U, 1U));
    ASSERT_TRUE(wsMap.bindMonitor(2U, 5U));
    ASSERT_TRUE(switchMonitorWorkspace(wsMap, 2U, 7U));
    EXPECT_EQ(wsMap.activeWorkspaceFor(1U), 1U);
    EXPECT_EQ(wsMap.activeWorkspaceFor(2U), 7U);

    OutputEvacuation evac { };
    ASSERT_TRUE(
        evac.trackSurface(TrackedWindowPlacement { 101U, 1U, 1U, PixelRect32 { 100, 100, 600U, 400U }, false, true }));
    ASSERT_TRUE(
        evac.trackSurface(TrackedWindowPlacement { 202U, 2U, 7U, PixelRect32 { 2000, 200, 800U, 600U }, false, true }));
    ASSERT_TRUE(
        evac.trackSurface(TrackedWindowPlacement { 203U, 2U, 7U, PixelRect32 { 2200, 100, 640U, 480U }, false, true }));

    EvacuationReport report { };
    ASSERT_TRUE(evacuateDisconnectedOutput(evac, 2U, layout, report));
    EXPECT_TRUE(report.zeroStranded);
    EXPECT_EQ(report.targetOutputId, 1U);
    EXPECT_EQ(report.migratedCount, 2U);
    EXPECT_EQ(report.parkedCount, 0U);
    ASSERT_TRUE(wsMap.unbindMonitor(2U));

    TrackedWindowPlacement p202 { };
    ASSERT_TRUE(evac.querySurface(202U, p202));
    EXPECT_EQ(p202.outputId, 1U);
    EXPECT_LE(static_cast<uint32_t>(p202.bounds.x) + p202.bounds.width, 1920U);
    EXPECT_LE(static_cast<uint32_t>(p202.bounds.y) + p202.bounds.height, 1080U);
}

TEST(Phase006System, FrozenClientSsdRemainsResponsiveDuring100MsResizeGrace)
{
    ConfigureNegotiator negotiator { };
    ASSERT_TRUE(negotiator.registerSurface(9U, 800U, 600U));
    ASSERT_TRUE(negotiator.issueConfigure(ConfigureProposal { 9U, 2ULL, 1024U, 768U, 500ULL }));

    SubRegionArena arena { };
    ASSERT_TRUE(arena.init(2U, 131072U));
    SsdChromeMetrics metrics { };
    ArenaSlice slice { };
    ASSERT_TRUE(SsdRenderer::allocateChromeSlice(arena, 800U, metrics, slice));
    std::vector<uint32_t> chromePixels(800U * metrics.titleHeightPx, 0U);
    SsdDecorationTarget target { 800U, metrics.titleHeightPx, false, slice, chromePixels };
    SsdRenderer renderer { };
    ASSERT_TRUE(renderDecorationSlice(renderer, target, metrics));
    EXPECT_EQ(SsdRenderer::hitTestChrome(790U, 10U, 800U, metrics), SsdButtonKind::Close);
    EXPECT_EQ(chromePixels[(metrics.titleHeightPx / 2U) * 800U + 100U], metrics.inactiveTitleColour);

    LatchedFrameGeometry duringGrace { };
    ASSERT_TRUE(negotiator.evaluateSurfaceLatch(9U, 500ULL + kHungResizeGraceMs - 1ULL, duringGrace));
    EXPECT_EQ(duringGrace.widthPx, 800U);
    EXPECT_EQ(duringGrace.heightPx, 600U);

    LatchedFrameGeometry afterGrace { };
    ASSERT_TRUE(negotiator.evaluateSurfaceLatch(9U, 500ULL + kHungResizeGraceMs, afterGrace));
    EXPECT_EQ(afterGrace.state, LatchState::CoLatchedMatteFallback);
    EXPECT_TRUE(afterGrace.mattePaddingActive);
    EXPECT_EQ(afterGrace.widthPx, 1024U);
    EXPECT_EQ(afterGrace.heightPx, 768U);
}

TEST(Phase006Perf, RetileSixtyFourSurfacesWithinFrameBudget)
{
    HybridWorkspaceTree tree { };
    for (size_t i = 0U; i < kMaxTiledSurfaces; ++i) {
        const SplitAxis axis = ((i & 1U) == 0U) ? SplitAxis::Vertical : SplitAxis::Horizontal;
        ASSERT_TRUE(tree.insertTiled(static_cast<uint32_t>(i + 1U), axis, 500U));
    }
    for (size_t i = 0U; i < 16U; ++i) {
        ASSERT_TRUE(tree.floatingLayer().insertFloating(
            static_cast<uint32_t>(100U + i), PixelRect32 { static_cast<int32_t>(i * 20U), 40, 400U, 300U }));
    }

    const PixelRect32 uhd { 0, 0, 3840U, 2160U };
    const auto start = std::chrono::steady_clock::now();
    ASSERT_TRUE(computeLayout(tree, uhd));
    const auto end        = std::chrono::steady_clock::now();
    const double wallMs   = std::chrono::duration<double, std::milli>(end - start).count();
    const double budgetMs = (kOptimisedBuild && (!kSanitiserActive)) ? 16.6 : 500.0;
    EXPECT_LE(wallMs, budgetMs);
    EXPECT_EQ(tree.tiledCount(), kMaxTiledSurfaces);
    EXPECT_EQ(tree.floatingLayer().count(), 16U);
    for (size_t i = 0U; i < kMaxTiledSurfaces; ++i) {
        TileNode node { };
        ASSERT_TRUE(tree.tiledNodeAt(i, node));
        EXPECT_EQ(node.bounds.width, 480U);
        EXPECT_EQ(node.bounds.height, 270U);
    }

    WmSessionAuthority wmAuthority { kWmBadge };
    ASSERT_EQ(attachWmSession(wmAuthority, kWmBadge, makeWmCap(kWmBadge, 1ULL)), WmAttachResult::Ok);
    const uint64_t wmDeniedBefore   = wmAuthority.deniedCount();
    const uint32_t wmDetachesBefore = wmAuthority.detachCount();
    uint32_t totalIpcMsgs           = 0U;
    FrameBatch batch { 1U };
    for (uint64_t seq = 1ULL; seq <= 60ULL; ++seq) {
        ASSERT_EQ(batch.beginFrame(seq), BatchCommitStatus::Ok);
        ASSERT_EQ(batch.appendCommand(BatchCommand { BatchCommandKind::AttachBuffer, 1U, DamageRect { } }),
            BatchCommitStatus::Ok);
        ASSERT_EQ(
            batch.appendCommand(BatchCommand { BatchCommandKind::Present, 1U, DamageRect { } }), BatchCommitStatus::Ok);
        CommittedFrameMessage msg { };
        ASSERT_EQ(batch.commitFrame(msg), BatchCommitStatus::Ok);
        totalIpcMsgs += msg.ipcMessageCount;
    }
    EXPECT_EQ(totalIpcMsgs, 60U);
    EXPECT_EQ(wmAuthority.deniedCount(), wmDeniedBefore);
    EXPECT_EQ(wmAuthority.detachCount(), wmDetachesBefore);
}

TEST(Phase006Security, RivalWmAttachAndReplayedTransactionSerialsFailClosed)
{
    WmSessionAuthority authority { kWmBadge };
    ASSERT_EQ(attachWmSession(authority, kWmBadge, makeWmCap(kWmBadge, 5ULL)), WmAttachResult::Ok);
    EXPECT_EQ(
        attachWmSession(authority, kRivalBadge, makeWmCap(kRivalBadge, 6ULL)), WmAttachResult::DeniedBadgeMismatch);
    EXPECT_EQ(attachWmSession(authority, kWmBadge, makeWmCap(kWmBadge, 6ULL)), WmAttachResult::DeniedAlreadyAttached);

    LayoutTransactionQueue queue { };
    LayoutTransaction tx { };
    ASSERT_TRUE(queue.beginTransaction(5ULL, tx));
    ASSERT_TRUE(LayoutTransactionQueue::appendOp(tx, LayoutOp { LayoutOpKind::SetFocus, 1U, 1U, PixelRect32 { } }));
    EXPECT_FALSE(queue.commitTransaction(authority, kRivalBadge, 5ULL, tx));
    EXPECT_TRUE(queue.commitTransaction(authority, kWmBadge, 5ULL, tx));

    LayoutTransaction replay { };
    replay.serial  = 5ULL;
    replay.opCount = 1U;
    EXPECT_FALSE(queue.commitTransaction(authority, kWmBadge, 5ULL, replay));
    EXPECT_EQ(queue.lastCommittedSerial(), 5ULL);
    EXPECT_EQ(queue.rejectedCount(), 2ULL);
}

TEST(Phase006Security, UnprivilegedClientGlobalWarpAndSpoofedCsdFailClosed)
{
    PlacementPolicy policy { };
    const PixelRect32 output { 0, 0, 1920U, 1080U };
    const ResolvedPlacement warp = resolveInitialGeometry(
        policy, PlacementRequest { 10ULL, output, 800U, 600U, true, false, PixelRect32 { 0, 0, 800U, 600U } });
    EXPECT_EQ(warp.outcome, PlacementOutcome::DeniedClientGlobalRequest);
    EXPECT_EQ(policy.deniedGlobalRequests(), 1ULL);

    SurfaceRolePolicy rolePolicy { };
    EXPECT_EQ(resolveDecorationMode(rolePolicy, RoleNegotiationInput { SurfaceRole::Toplevel, true, true }),
        DecorationMode::ServerSideDecorated);
    EXPECT_EQ(resolveDecorationMode(rolePolicy, RoleNegotiationInput { SurfaceRole::Popup, false, true }),
        DecorationMode::ServerSideDecorated);
    EXPECT_EQ(rolePolicy.ssdCount(), 2ULL);
    EXPECT_EQ(rolePolicy.borderlessCount(), 0ULL);
}

TEST(Phase006Fault, DisjointOverlappingAndCornerTouchLayoutsRetainPriorGraph)
{
    OutputLayoutGraph graph { };
    const std::array<OutputPlacement, 2U> valid { {
        OutputPlacement { 1U, PixelRect32 { 0, 0, 1920U, 1080U }, 1000U },
        OutputPlacement { 2U, PixelRect32 { 1920, 0, 1920U, 1080U }, 1000U },
    } };
    ASSERT_TRUE(graph.applyLayout(valid));

    const std::array<OutputPlacement, 2U> disjoint { {
        OutputPlacement { 1U, PixelRect32 { 0, 0, 1920U, 1080U }, 1000U },
        OutputPlacement { 2U, PixelRect32 { 3000, 0, 1920U, 1080U }, 1000U },
    } };
    const std::array<OutputPlacement, 2U> overlap { {
        OutputPlacement { 1U, PixelRect32 { 0, 0, 1920U, 1080U }, 1000U },
        OutputPlacement { 2U, PixelRect32 { 1000, 0, 1920U, 1080U }, 1000U },
    } };
    const std::array<OutputPlacement, 2U> cornerTouch { {
        OutputPlacement { 1U, PixelRect32 { 0, 0, 1920U, 1080U }, 1000U },
        OutputPlacement { 2U, PixelRect32 { 1920, 1080, 1920U, 1080U }, 1000U },
    } };
    const std::array<OutputPlacement, 2U> duplicateId { {
        OutputPlacement { 1U, PixelRect32 { 0, 0, 1920U, 1080U }, 1000U },
        OutputPlacement { 1U, PixelRect32 { 1920, 0, 1920U, 1080U }, 1000U },
    } };
    const std::array<OutputPlacement, 1U> badMeta { {
        OutputPlacement { 0U, PixelRect32 { 0, 0, 1920U, 1080U }, 1000U },
    } };

    EXPECT_FALSE(validateContiguousLayout(std::span<const OutputPlacement> { }));
    EXPECT_FALSE(graph.applyLayout(disjoint));
    EXPECT_FALSE(graph.applyLayout(overlap));
    EXPECT_FALSE(graph.applyLayout(cornerTouch));
    EXPECT_FALSE(graph.applyLayout(duplicateId));
    EXPECT_FALSE(graph.applyLayout(badMeta));
    EXPECT_EQ(graph.revision(), 1ULL);
    EXPECT_EQ(graph.outputCount(), 2U);
    EXPECT_TRUE(kMaxLayoutOutputs == 8U);
}

TEST(Phase006Fault, ArenaExhaustionAndOrphanProposalCancellationRecover)
{
    SubRegionArena arena { };
    ASSERT_TRUE(arena.init(3U, 4096U));
    SsdChromeMetrics metrics { };
    ArenaSlice slice { };
    EXPECT_FALSE(SsdRenderer::allocateChromeSlice(arena, 0U, metrics, slice));
    EXPECT_FALSE(SsdRenderer::allocateChromeSlice(arena, 40000U, metrics, slice));
    EXPECT_FALSE(SsdRenderer::allocateChromeSlice(arena, 1024U, metrics, slice));

    SsdRenderer renderer { };
    std::vector<uint32_t> tiny(4U, 0U);
    SsdDecorationTarget invalidTarget { 10U, 10U, true, ArenaSlice { }, tiny };
    EXPECT_FALSE(renderDecorationSlice(renderer, invalidTarget, metrics));
    ArenaSlice active { };
    ASSERT_TRUE(SsdRenderer::allocateChromeSlice(arena, 16U, metrics, active));
    SsdDecorationTarget shortTarget { 16U, metrics.titleHeightPx, true, active, tiny };
    EXPECT_FALSE(renderDecorationSlice(renderer, shortTarget, metrics));

    ConfigureNegotiator negotiator { };
    ASSERT_TRUE(negotiator.registerSurface(1U, 640U, 480U));
    ASSERT_TRUE(negotiator.registerSurface(2U, 800U, 600U));
    ASSERT_TRUE(negotiator.issueConfigure(ConfigureProposal { 1U, 2ULL, 1024U, 768U, 10ULL }));
    EXPECT_EQ(negotiator.cancelAllPendingProposals(), 1U);
    EXPECT_EQ(negotiator.cancelAllPendingProposals(), 0U);
    LatchedFrameGeometry geom { };
    ASSERT_TRUE(negotiator.evaluateSurfaceLatch(1U, 500ULL, geom));
    EXPECT_EQ(geom.state, LatchState::Steady);
    EXPECT_EQ(geom.widthPx, 640U);
    EXPECT_EQ(geom.heightPx, 480U);
}

} // namespace
