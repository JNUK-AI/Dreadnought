#include "dreadnought/a11y/AccessibleTheme.hpp"
#include "dreadnought/a11y/KeyboardNavigator.hpp"
#include "dreadnought/a11y/OperatorDiagnostics.hpp"
#include "dreadnought/a11y/SemanticSurfaceTree.hpp"
#include "dreadnought/conformance/ConformanceRunner.hpp"
#include "dreadnought/isolation/CapabilityDescriptor.hpp"
#include "dreadnought/isolation/InputFocusRouter.hpp"
#include "dreadnought/proto/OutputGeometryWire.hpp"
#include "dreadnought/wm/MonitorWorkspaceMap.hpp"
#include "dreadnought/wm/SurfaceRolePolicy.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace {

int32_t readI32(const uint8_t* data, size_t size, size_t offset) noexcept
{
    if ((offset + 4U) > size) {
        return 0;
    }
    const uint32_t raw = static_cast<uint32_t>(data[offset]) | (static_cast<uint32_t>(data[offset + 1U]) << 8U)
        | (static_cast<uint32_t>(data[offset + 2U]) << 16U) | (static_cast<uint32_t>(data[offset + 3U]) << 24U);
    return static_cast<int32_t>(raw);
}

} // namespace

/// @brief Bounded libFuzzer entry point exercising keyboard nav, themes, semantic tree, and CLI parsing.
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    if (size < 16U) {
        return 0;
    }

    const dreadnought::proto::PixelRect32 screen { 0, 0, 1920U, 1080U };
    const dreadnought::proto::PixelRect32 initial {
        readI32(data, size, 0U) % 2000,
        readI32(data, size, 4U) % 2000,
        (static_cast<uint32_t>(data[8]) * 8U) + 32U,
        (static_cast<uint32_t>(data[9]) * 8U) + 32U,
    };
    const auto moved = dreadnought::a11y::KeyboardNavigator::applyClampedMove(
        initial, readI32(data, size, 8U), readI32(data, size, 12U), screen);
    assert((moved.x >= screen.x) && (moved.y >= screen.y));
    assert((moved.width >= dreadnought::a11y::kMinKeyboardExtentPx)
        && (moved.height >= dreadnought::a11y::kMinKeyboardExtentPx));
    assert((static_cast<int64_t>(moved.x) + moved.width) <= 1920LL);
    assert((static_cast<int64_t>(moved.y) + moved.height) <= 1080LL);

    const auto resized = dreadnought::a11y::KeyboardNavigator::applyClampedResize(
        initial, readI32(data, size, 4U), readI32(data, size, 10U), screen);
    assert((resized.width >= dreadnought::a11y::kMinKeyboardExtentPx)
        && (resized.height >= dreadnought::a11y::kMinKeyboardExtentPx));
    assert((static_cast<int64_t>(resized.x) + resized.width) <= 1920LL);
    assert((static_cast<int64_t>(resized.y) + resized.height) <= 1080LL);

    dreadnought::a11y::AccessibleTheme theme { };
    dreadnought::a11y::ThemeProfile profile = dreadnought::a11y::AccessibleTheme::makeHighContrastProfile();
    profile.metrics.borderColour            = static_cast<uint32_t>(readI32(data, size, 0U)) | 0xFF000000U;
    profile.metrics.activeTitleColour       = static_cast<uint32_t>(readI32(data, size, 4U)) | 0xFF000000U;
    profile.transitionDurationMs            = static_cast<uint32_t>(data[14]);
    static_cast<void>(theme.applyProfile(profile));
    if (profile.mode == dreadnought::a11y::ThemeMode::HighContrastZeroMotion) {
        assert(theme.activeProfile().transitionDurationMs == 0U);
    }

    const std::string_view rawText(reinterpret_cast<const char*>(data), size);
    dreadnought::a11y::SemanticSurfaceTree tree { 99ULL };
    assert(!tree.upsertSurface(static_cast<uint32_t>(data[0]) + 1U,
        static_cast<dreadnought::wm::SurfaceRole>(5U + (data[1] % 20U)),
        dreadnought::proto::PixelRect32 { 0, 0, 640U, 480U }, rawText));
    assert(tree.upsertSurface(static_cast<uint32_t>(data[0]) + 1U, dreadnought::wm::SurfaceRole::Toplevel,
        dreadnought::proto::PixelRect32 { 0, 0, 640U, 480U }, rawText));
    dreadnought::a11y::SemanticSnapshot snap { };
    const auto readerCap = dreadnought::isolation::mintDescriptor(
        0U, 1ULL, 99ULL, dreadnought::isolation::kRightRead, dreadnought::isolation::ObjectKind::Surface);
    const auto expStatus
        = dreadnought::a11y::exportSnapshotForReader(tree, static_cast<uint64_t>(data[1]), readerCap, snap);
    if (expStatus == dreadnought::a11y::SemanticExportStatus::Ok) {
        assert(snap.pixelBytesExposed == 0ULL);
        for (size_t i = 0U; i < snap.nodes[0].titleLength; ++i) {
            const uint8_t ch = static_cast<uint8_t>(snap.nodes[0].title[i]);
            assert((ch >= 0x20U) && (ch <= 0x7EU));
        }
    }

    static_cast<void>(
        dreadnought::a11y::OperatorDiagnostics::evaluateCommand(rawText.substr(0U, (size < 16U) ? size : 16U),
            dreadnought::a11y::MonochromeEnvInput { (data[15] & 1U) != 0U ? "1" : "", "", (data[15] & 2U) != 0U }));

    dreadnought::isolation::InputFocusRouter focusRouter { };
    dreadnought::wm::MonitorWorkspaceMap workspaces { };
    assert(workspaces.bindMonitor(1U, 1U));
    dreadnought::a11y::KeyboardNavigator navigator { };
    assert(navigator.bindSurface(static_cast<uint32_t>(data[0]) + 1U, 1U, moved, 1U));
    const auto navResult = dreadnought::a11y::dispatchNavCommand(navigator,
        dreadnought::a11y::NavCommand { dreadnought::a11y::NavActionKind::FocusNext, 1U, 1U, 0, 0, screen },
        focusRouter, workspaces);
    assert(navResult.accepted);
    assert(navResult.focusedSurfaceId == (static_cast<uint32_t>(data[0]) + 1U));

    dreadnought::conformance::ConformanceDomain domain { dreadnought::conformance::ConformanceDomain::All };
    static_cast<void>(dreadnought::conformance::ConformanceRunner::parseDomainName(
        rawText.substr(0U, (size < 12U) ? size : 12U), domain));
    return 0;
}
