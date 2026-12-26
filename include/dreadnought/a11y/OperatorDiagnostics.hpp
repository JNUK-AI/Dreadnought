#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

/// @brief Keyboard navigation, accessible themes, semantic surface trees, and monochrome diagnostics.
namespace dreadnought::a11y {

/// @brief Maximum formatted diagnostic message length in bytes.
/// @satisfies REQ-DS-009-04
inline constexpr size_t kMaxDiagnosticBytes = 256U;

/// @brief Deterministic exit codes returned by operator control diagnostics.
/// @satisfies REQ-DS-009-04
enum class DiagnosticCode : uint8_t {
    /// @brief Command completed cleanly with exit code `0`.
    Ok = 0U,
    /// @brief Unrecognised or malformed command line with exit code `2`.
    InvalidUsage = 2U,
    /// @brief Caller lacked required badge or capability with exit code `3`.
    UnauthorisedSession = 3U,
    /// @brief Requested display output is unavailable with exit code `4`.
    OutputUnavailable = 4U,
    /// @brief Supervised service disconnected with exit code `5`.
    ServiceDisconnected = 5U,
    /// @brief Conformance suite reported failures with exit code `6`.
    ConformanceFailure = 6U,
};

/// @brief Environment flags controlling plain-text monochrome output.
/// @satisfies REQ-DS-009-04
struct MonochromeEnvInput {
    /// @brief Value of `NO_COLOR` environment variable, or empty.
    std::string_view noColorValue { };
    /// @brief Value of `NO_COLOUR` environment variable, or empty.
    std::string_view noColourValue { };
    /// @brief True when output connects to an interactive `TTY`.
    bool isTty { false };
};

/// @brief Sanitised plain-text diagnostic routed strictly to `stdout` or `stderr`.
/// @satisfies REQ-DS-009-04
struct FormattedDiagnostic {
    /// @brief Deterministic diagnostic category and exit code.
    DiagnosticCode code { DiagnosticCode::Ok };
    /// @brief Integer process exit status derived from `code`.
    int exitCode { 0 };
    /// @brief True when output omits every `ANSI` escape sequence.
    bool monochrome { true };
    /// @brief True when text routes to `stderr` instead of `stdout`.
    bool writeToStderr { false };
    /// @brief Fixed buffer holding printable `ASCII` diagnostic text.
    std::array<char, kMaxDiagnosticBytes> text { };
    /// @brief Number of valid bytes stored inside `text`.
    size_t length { 0U };
};

/// @brief Return true when `NO_COLOR`, `NO_COLOUR`, or non-`TTY` output forces monochrome.
/// @param env Environment variable values and terminal status.
/// @return True when plain monochrome text is mandatory.
/// @satisfies REQ-DS-009-04
[[nodiscard]] constexpr bool parseMonochromeEnv(const MonochromeEnvInput& env) noexcept
{
    return (!env.noColorValue.empty()) || (!env.noColourValue.empty()) || (!env.isTty);
}

/// @brief Convert one `DiagnosticCode` deterministically to a process exit code.
/// @param code Diagnostic category identifier.
/// @return Non-negative deterministic exit status integer.
/// @satisfies REQ-DS-009-04
[[nodiscard]] constexpr int exitCodeForDiagnostic(DiagnosticCode code) noexcept
{
    return static_cast<int>(static_cast<uint8_t>(code));
}

/// @brief Format a printable plain-text British English diagnostic line.
/// @param code Diagnostic status determining prefix and exit code.
/// @param message Actionable British English diagnostic message body.
/// @param monochrome True to guarantee zero `ANSI` escape sequences.
/// @return Sanitised `FormattedDiagnostic` routed to `stdout` or `stderr`.
/// @satisfies REQ-DS-009-04
[[nodiscard]] constexpr FormattedDiagnostic formatPlainDiagnostic(
    DiagnosticCode code, std::string_view message, bool monochrome) noexcept
{
    FormattedDiagnostic out { };
    out.code                      = code;
    out.exitCode                  = exitCodeForDiagnostic(code);
    out.monochrome                = monochrome;
    out.writeToStderr             = (code != DiagnosticCode::Ok);
    const std::string_view prefix = (code == DiagnosticCode::Ok) ? "[OK] dreadnoughtctl: " : "[ERROR] dreadnoughtctl: ";
    size_t written                = 0U;
    for (size_t i = 0U; (i < prefix.size()) && (written < (kMaxDiagnosticBytes - 1U)); ++i) {
        out.text[written] = prefix[i];
        ++written;
    }
    for (size_t i = 0U; (i < message.size()) && (written < (kMaxDiagnosticBytes - 1U)); ++i) {
        const uint8_t ch = static_cast<uint8_t>(message[i]);
        if ((ch >= 0x20U) && (ch <= 0x7EU)) {
            out.text[written] = static_cast<char>(ch);
            ++written;
        }
    }
    out.text[written] = '\0';
    out.length        = written;
    return out;
}

/// @brief Operator command evaluator emitting deterministic British English diagnostics.
/// @satisfies REQ-DS-009-04
class OperatorDiagnostics final {
public:
    /// @brief Evaluate one operator subcommand and emit a sanitised diagnostic record.
    /// @param subcommand Subcommand argument (`--help`, `status`, `outputs`, `theme`, `shortcuts`).
    /// @param env Monochrome environment settings (`NO_COLOR`, `NO_COLOUR`, `TTY`).
    /// @return Sanitised `FormattedDiagnostic` with exit code and stream routing.
    [[nodiscard]] static constexpr FormattedDiagnostic evaluateCommand(
        std::string_view subcommand, const MonochromeEnvInput& env) noexcept
    {
        const bool mono = parseMonochromeEnv(env);
        if ((subcommand == "--help") || (subcommand == "-h") || (subcommand == "help")) {
            return makeUsageDiagnostic(mono);
        }
        if (subcommand == "status") {
            return formatPlainDiagnostic(DiagnosticCode::Ok, "display, wm, and displaycal run in Ring-3", mono);
        }
        if (subcommand == "outputs") {
            return formatPlainDiagnostic(DiagnosticCode::Ok, "outputs ready for mode and scale queries", mono);
        }
        if (subcommand == "theme") {
            return formatPlainDiagnostic(DiagnosticCode::Ok, "theme: high-contrast zero-motion borders active", mono);
        }
        if (subcommand == "shortcuts") {
            return formatPlainDiagnostic(DiagnosticCode::Ok, "shortcut broker enforces privacy isolation", mono);
        }
        return formatPlainDiagnostic(
            DiagnosticCode::InvalidUsage, "unknown command; run dreadnoughtctl --help for usage", mono);
    }

private:
    /// @brief Build clean plain-text usage text for `--help`.
    /// @param monochrome Monochrome enforcement flag.
    /// @return Usage diagnostic routed to `stdout` with exit code `0`.
    [[nodiscard]] static constexpr FormattedDiagnostic makeUsageDiagnostic(bool monochrome) noexcept
    {
        constexpr std::string_view kUsage = "Usage: dreadnoughtctl <status|outputs|theme|shortcuts|--help>";
        FormattedDiagnostic out { };
        out.code          = DiagnosticCode::Ok;
        out.exitCode      = 0;
        out.monochrome    = monochrome;
        out.writeToStderr = false;
        size_t written    = 0U;
        for (size_t i = 0U; (i < kUsage.size()) && (written < (kMaxDiagnosticBytes - 1U)); ++i) {
            out.text[written] = kUsage[i];
            ++written;
        }
        out.text[written] = '\0';
        out.length        = written;
        return out;
    }
};

} // namespace dreadnought::a11y
