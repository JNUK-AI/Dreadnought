#include "dreadnought/a11y/AccessibleTheme.hpp"
#include "dreadnought/a11y/KeyboardNavigator.hpp"
#include "dreadnought/a11y/OperatorDiagnostics.hpp"
#include "dreadnought/a11y/SemanticSurfaceTree.hpp"
#include "dreadnought/conformance/ConformanceRunner.hpp"
#include "dreadnought/isolation/CapabilityDescriptor.hpp"
#include "dreadnought/isolation/InputFocusRouter.hpp"
#include "dreadnought/proto/OutputGeometryWire.hpp"
#include "dreadnought/transport/SubRegionArena.hpp"
#include "dreadnought/wm/MonitorWorkspaceMap.hpp"
#include "dreadnought/wm/SsdRenderer.hpp"
#include "dreadnought/wm/SurfaceRolePolicy.hpp"

#include <array>
#include <cstdint>
#include <gtest/gtest.h>
#include <span>
#include <string_view>
#include <vector>

namespace {

using dreadnought::a11y::AccessibleTheme;
using dreadnought::a11y::contrastRatioMilli;
using dreadnought::a11y::DiagnosticCode;
using dreadnought::a11y::dispatchNavCommand;
using dreadnought::a11y::exitCodeForDiagnostic;
using dreadnought::a11y::exportSnapshotForReader;
using dreadnought::a11y::formatPlainDiagnostic;
using dreadnought::a11y::FormattedDiagnostic;
using dreadnought::a11y::KeyboardNavigator;
using dreadnought::a11y::kMaxNavigableSurfaces;
using dreadnought::a11y::kMaxSemanticNodes;
using dreadnought::a11y::kMinHighContrastMilli;
using dreadnought::a11y::kMinKeyboardExtentPx;
using dreadnought::a11y::MonochromeEnvInput;
using dreadnought::a11y::NavActionKind;
using dreadnought::a11y::NavCommand;
using dreadnought::a11y::NavResult;
using dreadnought::a11y::OperatorDiagnostics;
using dreadnought::a11y::parseMonochromeEnv;
using dreadnought::a11y::relativeLuminanceMilli;
using dreadnought::a11y::SemanticExportStatus;
using dreadnought::a11y::SemanticSnapshot;
using dreadnought::a11y::SemanticSurfaceTree;
using dreadnought::a11y::ThemeMode;
using dreadnought::a11y::ThemeProfile;
using dreadnought::conformance::ConformanceCase;
using dreadnought::conformance::ConformanceDomain;
using dreadnought::conformance::ConformanceReport;
using dreadnought::conformance::ConformanceRunner;
using dreadnought::conformance::kConformanceCaseCount;
using dreadnought::conformance::runAllCases;
using dreadnought::isolation::CapabilityDescriptor;
using dreadnought::isolation::InputEventKind;
using dreadnought::isolation::InputFocusRouter;
using dreadnought::isolation::kRightManage;
using dreadnought::isolation::kRightRead;
using dreadnought::isolation::mintDescriptor;
using dreadnought::isolation::ObjectKind;
using dreadnought::isolation::RawInputEvent;
using dreadnought::proto::PixelRect32;
using dreadnought::transport::ArenaSlice;
using dreadnought::transport::SubRegionArena;
using dreadnought::wm::MonitorWorkspaceMap;
using dreadnought::wm::renderDecorationSlice;
using dreadnought::wm::SsdDecorationTarget;
using dreadnought::wm::SsdRenderer;
using dreadnought::wm::SurfaceRole;

constexpr uint64_t kReaderBadge = 0xA1170001ULL;
constexpr uint64_t kRogueBadge  = 0xBADBAD00ULL;

bool alwaysFailProbe() noexcept
{
    return false;
}

bool alwaysPassProbe() noexcept
{
    return true;
}

bool containsAnsiEscape(std::string_view text) noexcept
{
    for (size_t i = 0U; i < text.size(); ++i) {
        if (static_cast<uint8_t>(text[i]) == 0x1BU) {
            return true;
        }
    }
    return false;
}

TEST(Phase008Unit, KeyboardNavigatorFocusWorkspaceMoveAndResize)
{
    const PixelRect32 screen { 0, 0, 1920U, 1080U };
    KeyboardNavigator nav { };
    InputFocusRouter focusRouter { };
    MonitorWorkspaceMap workspaces { };
    ASSERT_TRUE(workspaces.bindMonitor(1U, 1U));

    EXPECT_FALSE(nav.bindSurface(0U, 1U, PixelRect32 { 0, 0, 100U, 100U }));
    EXPECT_FALSE(nav.bindSurface(1U, 1U, PixelRect32 { 0, 0, 16U, 16U }));
    ASSERT_TRUE(nav.bindSurface(10U, 1U, PixelRect32 { 100, 100, 640U, 480U }));
    ASSERT_TRUE(nav.bindSurface(10U, 1U, PixelRect32 { 120, 100, 640U, 480U }));
    ASSERT_TRUE(nav.bindSurface(20U, 1U, PixelRect32 { 300, 200, 800U, 600U }));
    EXPECT_EQ(nav.surfaceCount(), 2U);

    EXPECT_FALSE(dispatchNavCommand(
        nav, NavCommand { NavActionKind::MoveSurface, 1U, 1U, 10, 10, screen }, focusRouter, workspaces)
            .accepted);
    const NavResult prevInit = dispatchNavCommand(
        nav, NavCommand { NavActionKind::FocusPrev, 1U, 1U, 0, 0, screen }, focusRouter, workspaces);
    EXPECT_TRUE(prevInit.accepted);
    EXPECT_EQ(prevInit.focusedSurfaceId, 20U);

    const NavResult nextWrap = dispatchNavCommand(
        nav, NavCommand { NavActionKind::FocusNext, 1U, 1U, 0, 0, screen }, focusRouter, workspaces);
    EXPECT_TRUE(nextWrap.accepted);
    EXPECT_EQ(nextWrap.focusedSurfaceId, 10U);

    const NavResult moved = dispatchNavCommand(
        nav, NavCommand { NavActionKind::MoveSurface, 1U, 1U, -500, 2000, screen }, focusRouter, workspaces);
    EXPECT_TRUE(moved.accepted);
    EXPECT_EQ(moved.updatedBounds.x, 0);
    EXPECT_EQ(moved.updatedBounds.y, 600);

    const NavResult resized = dispatchNavCommand(
        nav, NavCommand { NavActionKind::ResizeSurface, 1U, 1U, -5000, 5000, screen }, focusRouter, workspaces);
    EXPECT_TRUE(resized.accepted);
    EXPECT_EQ(resized.updatedBounds.width, kMinKeyboardExtentPx);
    EXPECT_EQ(resized.updatedBounds.height, 480U);

    const NavResult badMove = dispatchNavCommand(nav,
        NavCommand { NavActionKind::MoveSurface, 1U, 1U, 10, 10, PixelRect32 { 0, 0, 10U, 10U } }, focusRouter,
        workspaces);
    EXPECT_FALSE(badMove.accepted);

    const NavResult badWs = dispatchNavCommand(
        nav, NavCommand { NavActionKind::SwitchWorkspace, 99U, 2U, 0, 0, screen }, focusRouter, workspaces);
    EXPECT_FALSE(badWs.accepted);

    const NavResult wsOk = dispatchNavCommand(
        nav, NavCommand { NavActionKind::SwitchWorkspace, 1U, 4U, 0, 0, screen }, focusRouter, workspaces);
    EXPECT_TRUE(wsOk.accepted);
    EXPECT_EQ(wsOk.activeWorkspace, 4U);

    PixelRect32 queried { };
    ASSERT_TRUE(nav.querySurfaceBounds(10U, queried));
    EXPECT_EQ(queried.width, kMinKeyboardExtentPx);
    EXPECT_FALSE(nav.querySurfaceBounds(99U, queried));
    EXPECT_FALSE(nav.unbindSurface(99U));
    EXPECT_TRUE(nav.unbindSurface(10U));
    EXPECT_EQ(nav.surfaceCount(), 1U);
    EXPECT_GE(nav.dispatchedCount(), 5ULL);

    const PixelRect32 tinyOut { 0, 0, 10U, 10U };
    const PixelRect32 sample { 10, 10, 100U, 100U };
    EXPECT_EQ(KeyboardNavigator::applyClampedMove(sample, 5, 5, tinyOut).width, 100U);
    EXPECT_EQ(KeyboardNavigator::applyClampedResize(sample, 5, 5, tinyOut).width, 100U);
    const PixelRect32 overflowOut { 2147483640, 0, 100U, 100U };
    EXPECT_EQ(KeyboardNavigator::applyClampedMove(sample, 5, 5, overflowOut).x, 10);
    EXPECT_EQ(KeyboardNavigator::applyClampedResize(sample, 5, 5, overflowOut).width, 100U);
}

TEST(Phase008Unit, AccessibleThemeContrastMathsAndZeroMotionValidation)
{
    EXPECT_EQ(relativeLuminanceMilli(0xFF000000U), 0U);
    EXPECT_EQ(relativeLuminanceMilli(0xFFFFFFFFU), 1000U);
    EXPECT_EQ(contrastRatioMilli(0xFFFFFFFFU, 0xFF000000U), 21000U);
    EXPECT_EQ(contrastRatioMilli(0xFF444444U, 0xFF444444U), 1000U);

    AccessibleTheme theme { };
    EXPECT_EQ(theme.revision(), 1ULL);
    EXPECT_EQ(theme.effectiveTransitionMs(), 0U);
    EXPECT_TRUE(AccessibleTheme::validateProfile(theme.activeProfile()));

    ThemeProfile invalidZeroBorder          = AccessibleTheme::makeHighContrastProfile();
    invalidZeroBorder.metrics.borderWidthPx = 0U;
    EXPECT_FALSE(theme.applyProfile(invalidZeroBorder));

    ThemeProfile invalidMotion         = AccessibleTheme::makeHighContrastProfile();
    invalidMotion.transitionDurationMs = 150U;
    EXPECT_FALSE(theme.applyProfile(invalidMotion));

    ThemeProfile lowContrast         = AccessibleTheme::makeHighContrastProfile();
    lowContrast.metrics.borderColour = 0xFF111111U;
    EXPECT_FALSE(theme.applyProfile(lowContrast));
    EXPECT_EQ(theme.rejectedCount(), 3ULL);

    ThemeProfile standard { };
    standard.mode                        = ThemeMode::Standard;
    standard.metrics.borderWidthPx       = 2U;
    standard.metrics.titleHeightPx       = 28U;
    standard.metrics.borderColour        = 0xFFCBD5E1U;
    standard.metrics.activeTitleColour   = 0xFF0F172AU;
    standard.metrics.inactiveTitleColour = 0xFF1E293BU;
    standard.metrics.closeColour         = 0xFFEF4444U;
    standard.metrics.buttonSizePx        = 20U;
    standard.transitionDurationMs        = 120U;
    standard.reducedMotion               = false;
    ASSERT_TRUE(theme.applyProfile(standard));
    EXPECT_EQ(theme.effectiveTransitionMs(), 120U);

    theme.enableHighContrastZeroMotion();
    EXPECT_EQ(theme.effectiveTransitionMs(), 0U);
    EXPECT_EQ(theme.activeProfile().mode, ThemeMode::HighContrastZeroMotion);
    EXPECT_EQ(theme.revision(), 3ULL);
}

TEST(Phase008Unit, SemanticSurfaceTreeAuthorisationAndTitleSanitisation)
{
    SemanticSurfaceTree unconfigured { };
    const CapabilityDescriptor readCap = mintDescriptor(0U, 1ULL, kReaderBadge, kRightRead, ObjectKind::Surface);
    SemanticSnapshot snap { };
    EXPECT_EQ(
        exportSnapshotForReader(unconfigured, kReaderBadge, readCap, snap), SemanticExportStatus::DeniedUnconfigured);

    SemanticSurfaceTree tree { kReaderBadge };
    EXPECT_FALSE(tree.upsertSurface(0U, SurfaceRole::Toplevel, PixelRect32 { 0, 0, 100U, 100U }, "bad"));
    EXPECT_FALSE(tree.upsertSurface(3U, SurfaceRole::Invalid, PixelRect32 { 0, 0, 100U, 100U }, "bad"));
    EXPECT_FALSE(tree.upsertSurface(3U, static_cast<SurfaceRole>(99U), PixelRect32 { 0, 0, 100U, 100U }, "bad"));
    ASSERT_TRUE(tree.upsertSurface(1U, SurfaceRole::Toplevel, PixelRect32 { 0, 0, 800U, 600U }, "Bridge"));
    ASSERT_TRUE(tree.upsertSurface(1U, SurfaceRole::Dialog, PixelRect32 { 10, 10, 640U, 480U }, "Bridge\x1b[31m!"));
    ASSERT_TRUE(tree.upsertSurface(2U, SurfaceRole::Popup, PixelRect32 { 20, 20, 200U, 120U }, "Menu"));
    tree.setFocusedSurface(1U);
    EXPECT_EQ(tree.nodeCount(), 2U);

    ASSERT_EQ(exportSnapshotForReader(tree, kReaderBadge, readCap, snap), SemanticExportStatus::Ok);
    EXPECT_EQ(snap.version, 1ULL);
    EXPECT_EQ(snap.count, 2U);
    EXPECT_EQ(snap.pixelBytesExposed, 0ULL);
    EXPECT_TRUE(snap.nodes[0].focused);
    EXPECT_EQ(snap.nodes[0].role, SurfaceRole::Dialog);
    const std::string_view title(snap.nodes[0].title.data(), snap.nodes[0].titleLength);
    EXPECT_EQ(title, "Bridge!");
    EXPECT_FALSE(containsAnsiEscape(title));
    EXPECT_EQ(tree.exportCount(), 1ULL);

    EXPECT_FALSE(tree.removeSurface(99U));
    EXPECT_TRUE(tree.removeSurface(1U));
    EXPECT_EQ(tree.nodeCount(), 1U);
}

TEST(Phase008Unit, OperatorDiagnosticsMonochromeFlagsAndExitCodes)
{
    EXPECT_TRUE(parseMonochromeEnv(MonochromeEnvInput { "1", "", true }));
    EXPECT_TRUE(parseMonochromeEnv(MonochromeEnvInput { "", "1", true }));
    EXPECT_TRUE(parseMonochromeEnv(MonochromeEnvInput { "", "", false }));
    EXPECT_FALSE(parseMonochromeEnv(MonochromeEnvInput { "", "", true }));

    const FormattedDiagnostic help
        = OperatorDiagnostics::evaluateCommand("--help", MonochromeEnvInput { "1", "", false });
    EXPECT_EQ(help.exitCode, 0);
    EXPECT_FALSE(help.writeToStderr);
    EXPECT_TRUE(help.monochrome);

    const FormattedDiagnostic status
        = OperatorDiagnostics::evaluateCommand("status", MonochromeEnvInput { "", "1", true });
    EXPECT_EQ(status.exitCode, 0);
    EXPECT_TRUE(status.monochrome);

    const FormattedDiagnostic outputs
        = OperatorDiagnostics::evaluateCommand("outputs", MonochromeEnvInput { "", "", true });
    EXPECT_EQ(outputs.exitCode, 0);
    EXPECT_FALSE(outputs.monochrome);

    const FormattedDiagnostic theme
        = OperatorDiagnostics::evaluateCommand("theme", MonochromeEnvInput { "1", "1", false });
    EXPECT_EQ(theme.exitCode, 0);

    const FormattedDiagnostic shortcuts
        = OperatorDiagnostics::evaluateCommand("shortcuts", MonochromeEnvInput { "1", "1", false });
    EXPECT_EQ(shortcuts.exitCode, 0);

    const FormattedDiagnostic bad
        = OperatorDiagnostics::evaluateCommand("bogus", MonochromeEnvInput { "1", "1", false });
    EXPECT_EQ(bad.code, DiagnosticCode::InvalidUsage);
    EXPECT_EQ(bad.exitCode, 2);
    EXPECT_TRUE(bad.writeToStderr);
}

TEST(Phase008Unit, ConformanceRunnerDomainsAndFailureReporting)
{
    ConformanceDomain domain { ConformanceDomain::All };
    EXPECT_TRUE(ConformanceRunner::parseDomainName("all", domain));
    EXPECT_TRUE(ConformanceRunner::parseDomainName("protocol", domain));
    EXPECT_TRUE(ConformanceRunner::parseDomainName("isolation", domain));
    EXPECT_TRUE(ConformanceRunner::parseDomainName("transport", domain));
    EXPECT_TRUE(ConformanceRunner::parseDomainName("colour", domain));
    EXPECT_TRUE(ConformanceRunner::parseDomainName("compositor", domain));
    EXPECT_TRUE(ConformanceRunner::parseDomainName("wm", domain));
    EXPECT_TRUE(ConformanceRunner::parseDomainName("supervision", domain));
    EXPECT_TRUE(ConformanceRunner::parseDomainName("a11y", domain));
    EXPECT_FALSE(ConformanceRunner::parseDomainName("unknown", domain));

    ConformanceRunner runner { };
    const auto cases                 = ConformanceRunner::defaultCases();
    const ConformanceReport filtered = runner.runCases(cases, ConformanceDomain::Colour);
    EXPECT_TRUE(filtered.allPassed);
    EXPECT_EQ(filtered.totalCases, 1U);
    EXPECT_EQ(filtered.passedCases, 1U);
    EXPECT_EQ(runner.lastReport().totalCases, 1U);
}

TEST(Phase008Integration, HighContrastThemeDrivesSsdRendererAndConformanceSuite)
{
    AccessibleTheme theme { };
    ASSERT_TRUE(theme.activeProfile().metrics.borderWidthPx >= 3U);
    SubRegionArena arena { };
    ASSERT_TRUE(arena.init(1U, 65536U));
    ArenaSlice slice { };
    ASSERT_TRUE(SsdRenderer::allocateChromeSlice(arena, 256U, theme.activeProfile().metrics, slice));
    std::vector<uint32_t> pixels(256U * theme.activeProfile().metrics.titleHeightPx, 0U);
    SsdDecorationTarget target { 256U, theme.activeProfile().metrics.titleHeightPx, true, slice, pixels };
    SsdRenderer renderer { };
    ASSERT_TRUE(renderDecorationSlice(renderer, target, theme.activeProfile().metrics));
    EXPECT_EQ(pixels[0], theme.activeProfile().metrics.borderColour);

    ConformanceRunner runner { };
    const ConformanceReport report = runAllCases(runner);
    EXPECT_TRUE(report.allPassed);
    EXPECT_EQ(report.passedCases, kConformanceCaseCount);
}

TEST(Phase008Integration, KeyboardNavigationUpdatesSemanticTreeAndDiagnostics)
{
    const PixelRect32 screen { 0, 0, 1920U, 1080U };
    KeyboardNavigator nav { };
    InputFocusRouter focusRouter { };
    MonitorWorkspaceMap workspaces { };
    ASSERT_TRUE(workspaces.bindMonitor(1U, 1U));
    ASSERT_TRUE(nav.bindSurface(10U, 1U, PixelRect32 { 50, 50, 640U, 480U }));
    ASSERT_TRUE(nav.bindSurface(20U, 1U, PixelRect32 { 200, 150, 800U, 600U }));

    const NavResult focused = dispatchNavCommand(
        nav, NavCommand { NavActionKind::FocusNext, 1U, 1U, 0, 0, screen }, focusRouter, workspaces);
    ASSERT_TRUE(focused.accepted);

    SemanticSurfaceTree semantic { kReaderBadge };
    ASSERT_TRUE(semantic.upsertSurface(10U, SurfaceRole::Toplevel, focused.updatedBounds, "Console"));
    semantic.setFocusedSurface(focused.focusedSurfaceId);
    SemanticSnapshot snap { };
    ASSERT_EQ(exportSnapshotForReader(semantic, kReaderBadge,
                  mintDescriptor(0U, 1ULL, kReaderBadge, kRightRead, ObjectKind::Surface), snap),
        SemanticExportStatus::Ok);
    EXPECT_TRUE(snap.nodes[0].focused);
    EXPECT_EQ(snap.pixelBytesExposed, 0ULL);

    const FormattedDiagnostic status
        = OperatorDiagnostics::evaluateCommand("status", MonochromeEnvInput { "1", "1", false });
    EXPECT_EQ(status.exitCode, 0);
}

TEST(Phase008System, PointerFreeMultiWorkspaceDesktopSessionEndToEnd)
{
    const PixelRect32 screen { 0, 0, 1920U, 1080U };
    KeyboardNavigator nav { };
    InputFocusRouter focusRouter { };
    MonitorWorkspaceMap workspaces { };
    ASSERT_TRUE(workspaces.bindMonitor(1U, 1U));
    ASSERT_TRUE(nav.bindSurface(1U, 1U, PixelRect32 { 10, 10, 800U, 600U }));
    ASSERT_TRUE(nav.bindSurface(2U, 1U, PixelRect32 { 100, 100, 800U, 600U }));

    ASSERT_TRUE(
        dispatchNavCommand(nav, NavCommand { NavActionKind::FocusNext, 1U, 1U, 0, 0, screen }, focusRouter, workspaces)
            .accepted);
    const NavResult ws2 = dispatchNavCommand(
        nav, NavCommand { NavActionKind::SwitchWorkspace, 1U, 2U, 0, 0, screen }, focusRouter, workspaces);
    ASSERT_TRUE(ws2.accepted);
    EXPECT_EQ(workspaces.activeWorkspaceFor(1U), 2U);

    const NavResult moved = dispatchNavCommand(
        nav, NavCommand { NavActionKind::MoveSurface, 1U, 2U, 100, 50, screen }, focusRouter, workspaces);
    EXPECT_EQ(moved.updatedBounds.x, 110);
    EXPECT_EQ(moved.updatedBounds.y, 60);

    const NavResult resized = dispatchNavCommand(
        nav, NavCommand { NavActionKind::ResizeSurface, 1U, 2U, 200, 100, screen }, focusRouter, workspaces);
    EXPECT_EQ(resized.updatedBounds.width, 1000U);
    EXPECT_EQ(resized.updatedBounds.height, 700U);
}

TEST(Phase008System, FullEightDomainConformanceSuitePassesEndToEnd)
{
    ConformanceRunner runner { };
    const ConformanceReport report = runAllCases(runner);
    EXPECT_TRUE(report.allPassed);
    EXPECT_EQ(report.totalCases, 8U);
    EXPECT_EQ(report.passedCases, 8U);
    EXPECT_EQ(report.failedCases, 0U);
    EXPECT_TRUE(report.firstFailedId.empty());
}

TEST(Phase008Security, UnauthorisedSemanticReaderAndSpoofedCapabilitiesFailClosed)
{
    SemanticSurfaceTree tree { kReaderBadge };
    ASSERT_TRUE(tree.upsertSurface(1U, SurfaceRole::Toplevel, PixelRect32 { 0, 0, 640U, 480U }, "Secret"));
    SemanticSnapshot snap { };

    const CapabilityDescriptor rogueCap = mintDescriptor(0U, 1ULL, kRogueBadge, kRightRead, ObjectKind::Surface);
    const CapabilityDescriptor weakCap  = mintDescriptor(0U, 1ULL, kReaderBadge, kRightManage, ObjectKind::Surface);
    EXPECT_EQ(exportSnapshotForReader(tree, kRogueBadge, rogueCap, snap), SemanticExportStatus::DeniedBadgeMismatch);
    EXPECT_EQ(exportSnapshotForReader(tree, 0ULL, rogueCap, snap), SemanticExportStatus::DeniedBadgeMismatch);
    EXPECT_EQ(
        exportSnapshotForReader(tree, kReaderBadge, weakCap, snap), SemanticExportStatus::DeniedInvalidCapability);
    EXPECT_EQ(snap.count, 0U);
    EXPECT_EQ(snap.pixelBytesExposed, 0ULL);
    EXPECT_EQ(tree.deniedCount(), 3ULL);
}

TEST(Phase008Security, ControlCharacterInjectionInTitlesAndDiagnosticsStrippedCleanly)
{
    SemanticSurfaceTree tree { kReaderBadge };
    ASSERT_TRUE(tree.upsertSurface(5U, SurfaceRole::Toplevel, PixelRect32 { 0, 0, 320U, 240U }, "A\x1b[2JB\r\n\tC"));
    SemanticSnapshot snap { };
    ASSERT_EQ(exportSnapshotForReader(
                  tree, kReaderBadge, mintDescriptor(0U, 1ULL, kReaderBadge, kRightRead, ObjectKind::Surface), snap),
        SemanticExportStatus::Ok);
    EXPECT_EQ(std::string_view(snap.nodes[0].title.data(), snap.nodes[0].titleLength), "ABC");

    const FormattedDiagnostic diag = formatPlainDiagnostic(DiagnosticCode::InvalidUsage, "bad\x1b[31m\ninput", true);
    const std::string_view text(diag.text.data(), diag.length);
    EXPECT_FALSE(containsAnsiEscape(text));
    EXPECT_EQ(text, "[ERROR] dreadnoughtctl: bad[31minput");
}

TEST(Phase008Fault, FailingConformanceProbeAndNullCheckFailClosedWithCaseId)
{
    const std::array<ConformanceCase, 3U> mixed { {
        ConformanceCase { "PASS-1", "Passes cleanly", ConformanceDomain::Protocol, &alwaysPassProbe },
        ConformanceCase { "FAIL-1", "Reports failure", ConformanceDomain::Isolation, &alwaysFailProbe },
        ConformanceCase { "NULL-1", "Missing probe", ConformanceDomain::Transport, nullptr },
    } };
    ConformanceRunner runner { };
    const ConformanceReport report = runner.runCases(mixed, ConformanceDomain::All);
    EXPECT_FALSE(report.allPassed);
    EXPECT_EQ(report.totalCases, 3U);
    EXPECT_EQ(report.passedCases, 1U);
    EXPECT_EQ(report.failedCases, 2U);
    EXPECT_EQ(report.firstFailedId, "FAIL-1");
}

TEST(Phase008Fault, NavigatorAndSemanticTreeCapacityAndEmptyWorkspaceRecover)
{
    KeyboardNavigator nav { };
    InputFocusRouter focusRouter { };
    MonitorWorkspaceMap workspaces { };
    EXPECT_FALSE(dispatchNavCommand(nav,
        NavCommand { NavActionKind::FocusNext, 1U, 1U, 0, 0, PixelRect32 { 0, 0, 1920U, 1080U } }, focusRouter,
        workspaces)
            .accepted);
    for (size_t i = 0U; i < kMaxNavigableSurfaces; ++i) {
        ASSERT_TRUE(nav.bindSurface(static_cast<uint32_t>(i + 1U), 1U, PixelRect32 { 0, 0, 64U, 64U }));
    }
    EXPECT_FALSE(nav.bindSurface(999U, 1U, PixelRect32 { 0, 0, 64U, 64U }));

    SemanticSurfaceTree tree { kReaderBadge };
    for (size_t i = 0U; i < kMaxSemanticNodes; ++i) {
        ASSERT_TRUE(tree.upsertSurface(
            static_cast<uint32_t>(i + 1U), SurfaceRole::Toplevel, PixelRect32 { 0, 0, 64U, 64U }, "Win"));
    }
    EXPECT_FALSE(tree.upsertSurface(999U, SurfaceRole::Toplevel, PixelRect32 { 0, 0, 64U, 64U }, "Overflow"));
}

TEST(Phase008Usability, OperatorSubcommandsAndHelpEmitActionableBritishEnglish)
{
    const MonochromeEnvInput env { "1", "1", false };
    const FormattedDiagnostic usage = OperatorDiagnostics::evaluateCommand("--help", env);
    EXPECT_EQ(std::string_view(usage.text.data(), usage.length),
        "Usage: dreadnoughtctl <status|outputs|theme|shortcuts|--help>");
    EXPECT_EQ(usage.exitCode, 0);

    const FormattedDiagnostic err = OperatorDiagnostics::evaluateCommand("nonsense", env);
    EXPECT_EQ(err.exitCode, 2);
    EXPECT_TRUE(err.writeToStderr);
    EXPECT_NE(std::string_view(err.text.data(), err.length).find("dreadnoughtctl --help"), std::string_view::npos);
}

TEST(Phase008Usability, DeterministicExitCodesMapInjectivelyAcrossAllDiagnosticStates)
{
    EXPECT_EQ(exitCodeForDiagnostic(DiagnosticCode::Ok), 0);
    EXPECT_EQ(exitCodeForDiagnostic(DiagnosticCode::InvalidUsage), 2);
    EXPECT_EQ(exitCodeForDiagnostic(DiagnosticCode::UnauthorisedSession), 3);
    EXPECT_EQ(exitCodeForDiagnostic(DiagnosticCode::OutputUnavailable), 4);
    EXPECT_EQ(exitCodeForDiagnostic(DiagnosticCode::ServiceDisconnected), 5);
    EXPECT_EQ(exitCodeForDiagnostic(DiagnosticCode::ConformanceFailure), 6);
}

TEST(Phase008Accessibility, NoColorAndNoColourSuppressAllAnsiEscapesAcrossOutputs)
{
    const std::array<std::string_view, 6U> cmds { "--help", "status", "outputs", "theme", "shortcuts", "invalid" };
    for (size_t i = 0U; i < cmds.size(); ++i) {
        const FormattedDiagnostic d1
            = OperatorDiagnostics::evaluateCommand(cmds[i], MonochromeEnvInput { "1", "", true });
        const FormattedDiagnostic d2
            = OperatorDiagnostics::evaluateCommand(cmds[i], MonochromeEnvInput { "", "1", true });
        EXPECT_TRUE(d1.monochrome);
        EXPECT_TRUE(d2.monochrome);
        EXPECT_FALSE(containsAnsiEscape(std::string_view(d1.text.data(), d1.length)));
        EXPECT_FALSE(containsAnsiEscape(std::string_view(d2.text.data(), d2.length)));
    }
}

TEST(Phase008Accessibility, HighContrastProfileMeetsSevenToOneWcagAaaWithZeroAnimation)
{
    const AccessibleTheme theme { };
    const ThemeProfile& active = theme.activeProfile();
    const uint32_t ratio       = contrastRatioMilli(active.metrics.borderColour, active.metrics.activeTitleColour);
    EXPECT_GE(ratio, kMinHighContrastMilli);
    EXPECT_EQ(theme.effectiveTransitionMs(), 0U);
    EXPECT_TRUE(active.reducedMotion);
}

TEST(Phase008Accessibility, CompleteWindowManagementWorkflowRequiresZeroPointerEvents)
{
    const PixelRect32 screen { 0, 0, 1920U, 1080U };
    KeyboardNavigator nav { };
    InputFocusRouter focusRouter { };
    MonitorWorkspaceMap workspaces { };
    ASSERT_TRUE(workspaces.bindMonitor(1U, 1U));
    ASSERT_TRUE(nav.bindSurface(10U, 1U, PixelRect32 { 0, 0, 640U, 480U }));
    ASSERT_TRUE(nav.bindSurface(20U, 1U, PixelRect32 { 100, 100, 640U, 480U }));

    ASSERT_TRUE(
        dispatchNavCommand(nav, NavCommand { NavActionKind::FocusNext, 1U, 1U, 0, 0, screen }, focusRouter, workspaces)
            .accepted);
    ASSERT_TRUE(focusRouter.routeRawEvent(RawInputEvent { InputEventKind::KeyDown, 17U, 0, 0 }).delivered);
    const NavResult switched = dispatchNavCommand(
        nav, NavCommand { NavActionKind::FocusNext, 1U, 1U, 0, 0, screen }, focusRouter, workspaces);
    EXPECT_EQ(switched.focusedSurfaceId, 20U);
    EXPECT_EQ(switched.releasedKeyCount, 1U);
    EXPECT_TRUE(dispatchNavCommand(
        nav, NavCommand { NavActionKind::SwitchWorkspace, 1U, 5U, 0, 0, screen }, focusRouter, workspaces)
            .accepted);
    EXPECT_TRUE(dispatchNavCommand(
        nav, NavCommand { NavActionKind::MoveSurface, 1U, 5U, 50, 50, screen }, focusRouter, workspaces)
            .accepted);
    EXPECT_TRUE(dispatchNavCommand(
        nav, NavCommand { NavActionKind::ResizeSurface, 1U, 5U, 100, 100, screen }, focusRouter, workspaces)
            .accepted);
}

} // namespace
