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

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    if (size < 16U) {
        return 0;
    }

    const dreadnought::proto::PixelRect32 screen { 0, 0, 1920U, 1080U };
    const dreadnought::proto::PixelRect32 initial {
        readI32(data, size, 0U) % 2000,
        readI32(data, size, 4U) % 2000,
        static_cast<uint32_t>(data[8]) * 8U,
        static_cast<uint32_t>(data[9]) * 8U,
    };
    static_cast<void>(dreadnought::a11y::KeyboardNavigator::applyClampedMove(
        initial, readI32(data, size, 8U), readI32(data, size, 12U), screen));
    static_cast<void>(dreadnought::a11y::KeyboardNavigator::applyClampedResize(
        initial, readI32(data, size, 4U), readI32(data, size, 10U), screen));

    dreadnought::a11y::AccessibleTheme theme { };
    dreadnought::a11y::ThemeProfile profile = dreadnought::a11y::AccessibleTheme::makeHighContrastProfile();
    profile.metrics.borderColour            = static_cast<uint32_t>(readI32(data, size, 0U)) | 0xFF000000U;
    profile.metrics.activeTitleColour       = static_cast<uint32_t>(readI32(data, size, 4U)) | 0xFF000000U;
    profile.transitionDurationMs            = static_cast<uint32_t>(data[14]);
    static_cast<void>(
        dreadnought::a11y::contrastRatioMilli(profile.metrics.borderColour, profile.metrics.activeTitleColour));
    static_cast<void>(theme.applyProfile(profile));

    const std::string_view rawText(reinterpret_cast<const char*>(data), size);
    dreadnought::a11y::SemanticSurfaceTree tree { 99ULL };
    static_cast<void>(tree.upsertSurface(static_cast<uint32_t>(data[0]) + 1U, dreadnought::wm::SurfaceRole::Toplevel,
        dreadnought::proto::PixelRect32 { 0, 0, 640U, 480U }, rawText));
    dreadnought::a11y::SemanticSnapshot snap { };
    static_cast<void>(dreadnought::a11y::exportSnapshotForReader(tree, static_cast<uint64_t>(data[1]),
        dreadnought::isolation::CapabilityDescriptor {
            0U, 1ULL, 99ULL, dreadnought::isolation::kRightRead, dreadnought::isolation::ObjectKind::Surface },
        snap));

    static_cast<void>(
        dreadnought::a11y::OperatorDiagnostics::evaluateCommand(rawText.substr(0U, (size < 16U) ? size : 16U),
            dreadnought::a11y::MonochromeEnvInput { (data[15] & 1U) != 0U ? "1" : "", "", (data[15] & 2U) != 0U }));

    dreadnought::conformance::ConformanceDomain domain { dreadnought::conformance::ConformanceDomain::All };
    static_cast<void>(dreadnought::conformance::ConformanceRunner::parseDomainName(
        rawText.substr(0U, (size < 12U) ? size : 12U), domain));

    return 0;
}
