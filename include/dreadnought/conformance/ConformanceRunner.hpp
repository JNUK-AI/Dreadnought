#pragma once

#include "dreadnought/a11y/AccessibleTheme.hpp"
#include "dreadnought/a11y/KeyboardNavigator.hpp"
#include "dreadnought/a11y/OperatorDiagnostics.hpp"
#include "dreadnought/a11y/SemanticSurfaceTree.hpp"
#include "dreadnought/calibrator/OutputCalibrationMap.hpp"
#include "dreadnought/colour/ColourSpace.hpp"
#include "dreadnought/compositor/SwapchainLease.hpp"
#include "dreadnought/driver/OutputRegistry.hpp"
#include "dreadnought/isolation/CapabilityDescriptor.hpp"
#include "dreadnought/proto/Bindings.hpp"
#include "dreadnought/supervision/DisplaySupervisor.hpp"
#include "dreadnought/transport/FrameBatch.hpp"
#include "dreadnought/wm/WmSessionAuthority.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

/// @brief Portable conformance test suite runner verifying independent Dreadnought implementations.
namespace dreadnought::conformance {

/// @brief Total built-in protocol conformance domains executed by `displayconf`.
/// @satisfies REQ-DS-004-04
inline constexpr size_t kConformanceCaseCount = 8U;

/// @brief Protocol verification domain covered by one conformance test case.
/// @satisfies REQ-DS-004-04
enum class ConformanceDomain : uint8_t {
    /// @brief Wire `IDL` header framing and version checks.
    Protocol = 0U,
    /// @brief Capability attenuation and cross-client isolation checks.
    Isolation = 1U,
    /// @brief Single batched `IPC` commit per surface per frame checks.
    Transport = 2U,
    /// @brief Default `sRGB` and per-output calibration table checks.
    Colour = 3U,
    /// @brief Exclusive swapchain locking and tear-free flip checks.
    Compositor = 4U,
    /// @brief Exclusive badge-authenticated window manager session checks.
    WindowManager = 5U,
    /// @brief Bounded exponential-backoff supervision checks.
    Supervision = 6U,
    /// @brief High-contrast zero-motion theme and monochrome diagnostics checks.
    Accessibility = 7U,
    /// @brief Sentinel selecting every conformance domain in sequence.
    All = 255U,
};

/// @brief Zero-argument stateless probe callback returning true on conformance pass.
/// @satisfies REQ-DS-004-04
using ConformanceCheckFn = bool (*)() noexcept;

/// @brief Single portable conformance test descriptor compiled into `displayconf`.
/// @satisfies REQ-DS-004-04
struct ConformanceCase {
    /// @brief Stable conformance case identifier string.
    std::string_view caseId { };
    /// @brief Short British English summary of the checked invariant.
    std::string_view description { };
    /// @brief Protocol domain exercised by this case.
    ConformanceDomain domain { ConformanceDomain::Protocol };
    /// @brief Stateless check callback executed by `ConformanceRunner`.
    ConformanceCheckFn check { nullptr };
};

/// @brief Aggregate outcome produced after executing a conformance suite run.
/// @satisfies REQ-DS-004-04
struct ConformanceReport {
    /// @brief Total selected cases executed in this run.
    uint32_t totalCases { 0U };
    /// @brief Count of executed cases that returned true.
    uint32_t passedCases { 0U };
    /// @brief Count of executed cases that returned false or had null probes.
    uint32_t failedCases { 0U };
    /// @brief Identifier of the first failing case, or empty on full pass.
    std::string_view firstFailedId { };
    /// @brief True when at least one case ran and zero cases failed.
    bool allPassed { false };
};

/// @brief Portable conformance runner identical on host simulation and `VictoriOS` `QEMU`.
/// @satisfies REQ-DS-004-04
class ConformanceRunner final {
public:
    /// @brief Return the eight built-in conformance cases spanning every module.
    /// @return Fixed array of `kConformanceCaseCount` conformance descriptors.
    [[nodiscard]] static constexpr std::array<ConformanceCase, kConformanceCaseCount> defaultCases() noexcept
    {
        return std::array<ConformanceCase, kConformanceCaseCount> { {
            ConformanceCase { "CONF-PROTO-001", "Wire header round-trips single IDL opcode",
                ConformanceDomain::Protocol, &checkProtocolWire },
            ConformanceCase { "CONF-ISO-002", "Capability attenuation enforces subset rights",
                ConformanceDomain::Isolation, &checkIsolationCaps },
            ConformanceCase { "CONF-TRANS-003", "Frame batch emits one IPC message per frame",
                ConformanceDomain::Transport, &checkTransportBatch },
            ConformanceCase { "CONF-COLOUR-004", "Output boots with identity calibration table",
                ConformanceDomain::Colour, &checkColourBootIdentity },
            ConformanceCase { "CONF-COMP-005", "Swapchain rejects overwrite on locked buffer",
                ConformanceDomain::Compositor, &checkCompositorLeases },
            ConformanceCase { "CONF-WM-006", "At most one authenticated WM attaches", ConformanceDomain::WindowManager,
                &checkWmExclusive },
            ConformanceCase { "CONF-SUP-007", "Supervisor backoff caps cleanly at 1600 ms",
                ConformanceDomain::Supervision, &checkSupervisorBackoff },
            ConformanceCase { "CONF-A11Y-008", "High-contrast theme enforces 7:1 zero motion",
                ConformanceDomain::Accessibility, &checkAccessibilityRules },
        } };
    }

    /// @brief Parse a lowercase domain selector string into `ConformanceDomain`.
    /// @param name Domain text (`all`, `protocol`, `isolation`, `transport`, `colour`, `compositor`, `wm`,
    /// `supervision`, `a11y`).
    /// @param outDomain Destination domain written on valid name.
    /// @return True when `name` matches one known conformance domain.
    [[nodiscard]] static constexpr bool parseDomainName(std::string_view name, ConformanceDomain& outDomain) noexcept
    {
        if (name == "all") {
            outDomain = ConformanceDomain::All;
            return true;
        }
        if (name == "protocol") {
            outDomain = ConformanceDomain::Protocol;
            return true;
        }
        if (name == "isolation") {
            outDomain = ConformanceDomain::Isolation;
            return true;
        }
        if (name == "transport") {
            outDomain = ConformanceDomain::Transport;
            return true;
        }
        if (name == "colour") {
            outDomain = ConformanceDomain::Colour;
            return true;
        }
        return parseUpperDomainName(name, outDomain);
    }

    /// @brief Execute every case inside `cases` matching `filter`.
    /// @param cases Span of compiled conformance cases to inspect.
    /// @param filter Domain filter, or `ConformanceDomain::All`.
    /// @return Aggregate `ConformanceReport` recording pass and failure counts.
    [[nodiscard]] constexpr ConformanceReport runCases(
        std::span<const ConformanceCase> cases, ConformanceDomain filter) noexcept
    {
        ConformanceReport report { };
        for (size_t i = 0U; i < cases.size(); ++i) {
            if ((filter != ConformanceDomain::All) && (cases[i].domain != filter)) {
                continue;
            }
            ++report.totalCases;
            const bool ok = (cases[i].check != nullptr) && cases[i].check();
            if (ok) {
                ++report.passedCases;
            } else {
                ++report.failedCases;
                if (report.firstFailedId.empty()) {
                    report.firstFailedId = cases[i].caseId;
                }
            }
        }
        report.allPassed = (report.totalCases > 0U) && (report.failedCases == 0U);
        m_lastReport     = report;
        return report;
    }

    /// @brief Execute all eight built-in conformance cases spanning every domain.
    /// @return Aggregate `ConformanceReport` for the full suite.
    [[nodiscard]] constexpr ConformanceReport runAllCases() noexcept
    {
        const std::array<ConformanceCase, kConformanceCaseCount> cases = defaultCases();
        return runCases(std::span<const ConformanceCase>(cases.data(), cases.size()), ConformanceDomain::All);
    }

    /// @brief Return the report produced by the most recent conformance run.
    /// @return Const reference to `m_lastReport`.
    [[nodiscard]] constexpr const ConformanceReport& lastReport() const noexcept
    {
        return m_lastReport;
    }

private:
    /// @brief Continue parsing domain names for compositor through accessibility.
    /// @param name Domain selector text.
    /// @param outDomain Destination domain enum value.
    /// @return True when `name` matched one known domain.
    [[nodiscard]] static constexpr bool parseUpperDomainName(
        std::string_view name, ConformanceDomain& outDomain) noexcept
    {
        if (name == "compositor") {
            outDomain = ConformanceDomain::Compositor;
            return true;
        }
        if (name == "wm") {
            outDomain = ConformanceDomain::WindowManager;
            return true;
        }
        if (name == "supervision") {
            outDomain = ConformanceDomain::Supervision;
            return true;
        }
        if (name == "a11y") {
            outDomain = ConformanceDomain::Accessibility;
            return true;
        }
        return false;
    }

    /// @brief Verify single-`IDL` wire header encoding and decoding round trip.
    /// @return True when encoded and decoded headers match exactly.
    [[nodiscard]] static bool checkProtocolWire() noexcept
    {
        const proto::DisplayMessageHeader inHdr {
            proto::kDisplayWireMagic,
            proto::kDisplayProtocolVersion,
            0U,
            0U,
            static_cast<uint64_t>(proto::DisplayOp::AttachWindowManager),
            7ULL,
        };
        std::array<uint8_t, proto::kDisplayMessageHeaderBytes> raw { };
        proto::DisplayMessageHeader outHdr { };
        return proto::encodeHeader(inHdr, raw) && proto::decodeHeader(raw, outHdr) && (outHdr.opcode == inHdr.opcode)
            && (outHdr.objectId == inHdr.objectId);
    }

    /// @brief Verify monotonic capability rights attenuation.
    /// @return True when subset attenuation passes and escalation fails.
    [[nodiscard]] static bool checkIsolationCaps() noexcept
    {
        const isolation::CapabilityDescriptor parent = isolation::mintDescriptor(
            0U, 1ULL, 42ULL, isolation::kRightRead | isolation::kRightWrite, isolation::ObjectKind::Surface);
        isolation::CapabilityDescriptor child { };
        return isolation::attenuateRights(parent, isolation::kRightRead, child)
            && (!isolation::attenuateRights(parent, isolation::kRightManage, child));
    }

    /// @brief Verify single-message batched frame commits per frame.
    /// @return True when one frame emits one `IPC` commit and blocks duplicate commits.
    [[nodiscard]] static bool checkTransportBatch() noexcept
    {
        transport::FrameBatch batch { 1U };
        transport::CommittedFrameMessage msg { };
        const bool okBegin  = (batch.beginFrame(1ULL) == transport::BatchCommitStatus::Ok);
        const bool okCmd    = (batch.appendCommand(transport::BatchCommand {
                                   transport::BatchCommandKind::Present, 1U, transport::DamageRect { } })
            == transport::BatchCommitStatus::Ok);
        const bool okCommit = (batch.commitFrame(msg) == transport::BatchCommitStatus::Ok);
        const bool okBlock  = (batch.commitFrame(msg) == transport::BatchCommitStatus::AlreadyCommittedInFrame);
        return okBegin && okCmd && okCommit && okBlock && (msg.ipcMessageCount == 1U);
    }

    /// @brief Verify non-blocking boot identity calibration table registration.
    /// @return True when output `1` boots at generation `1` with identity table.
    [[nodiscard]] static bool checkColourBootIdentity() noexcept
    {
        calibrator::OutputCalibrationMap map { };
        calibrator::CalibrationSnapshot snap { };
        return map.registerOutput(1U) && calibrator::lookupOutputTable(map, 1U, snap) && snap.isBootIdentity
            && (snap.generation == 1ULL);
    }

    /// @brief Verify locked swapchain buffers reject concurrent client writes.
    /// @return True when a `CompositorLocked` buffer blocks duplicate acquisition.
    [[nodiscard]] static bool checkCompositorLeases() noexcept
    {
        compositor::SwapchainLeaseTable table { };
        return (table.registerBuffer(1U) == compositor::LeaseResult::Ok)
            && (compositor::acquireForComposite(table, 1U, 1ULL) == compositor::LeaseResult::Ok)
            && (compositor::acquireForComposite(table, 1U, 2ULL) == compositor::LeaseResult::LockedForComposition);
    }

    /// @brief Verify single-session exclusive window manager authentication.
    /// @return True when one valid badge attaches and a rival badge fails closed.
    [[nodiscard]] static bool checkWmExclusive() noexcept
    {
        wm::WmSessionAuthority auth { 77ULL };
        const isolation::CapabilityDescriptor wmCap    = isolation::mintDescriptor(0U, 1ULL, 77ULL,
            isolation::kRightRead | isolation::kRightWrite | isolation::kRightManage,
            isolation::ObjectKind::WindowManager);
        const isolation::CapabilityDescriptor rivalCap = isolation::mintDescriptor(1U, 2ULL, 88ULL,
            isolation::kRightRead | isolation::kRightWrite | isolation::kRightManage,
            isolation::ObjectKind::WindowManager);
        return (wm::attachWmSession(auth, 77ULL, wmCap) == wm::WmAttachResult::Ok)
            && (wm::attachWmSession(auth, 88ULL, rivalCap) == wm::WmAttachResult::DeniedBadgeMismatch);
    }

    /// @brief Verify bounded exponential backoff caps at `1600 ms`.
    /// @return True when shift `0` yields `100 ms` and shift `8` caps at `1600 ms`.
    [[nodiscard]] static bool checkSupervisorBackoff() noexcept
    {
        return (supervision::DisplaySupervisor::computeBackoffMs(0U) == 100ULL)
            && (supervision::DisplaySupervisor::computeBackoffMs(4U) == 1600ULL)
            && (supervision::DisplaySupervisor::computeBackoffMs(8U) == 1600ULL);
    }

    /// @brief Verify `WCAG` `AAA` high-contrast borders and zero-motion defaults.
    /// @return True when default theme validates with `0 ms` transitions and monochrome output.
    [[nodiscard]] static bool checkAccessibilityRules() noexcept
    {
        const a11y::AccessibleTheme theme { };
        const a11y::FormattedDiagnostic diag
            = a11y::OperatorDiagnostics::evaluateCommand("theme", a11y::MonochromeEnvInput { "1", "1", false });
        return a11y::AccessibleTheme::validateProfile(theme.activeProfile()) && (theme.effectiveTransitionMs() == 0U)
            && diag.monochrome && (diag.exitCode == 0);
    }

    /// @brief Most recent aggregate conformance suite report.
    ConformanceReport m_lastReport { };
};

/// @brief Delegate full eight-domain conformance execution to `runner`.
/// @param runner Active conformance suite runner instance.
/// @return Aggregate `ConformanceReport` covering all eight domains.
/// @satisfies REQ-DS-004-04
[[nodiscard]] constexpr ConformanceReport runAllCases(ConformanceRunner& runner) noexcept
{
    return runner.runAllCases();
}

} // namespace dreadnought::conformance
