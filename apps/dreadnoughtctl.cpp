#include "dreadnought/a11y/OperatorDiagnostics.hpp"

#include <cstdlib>
#include <iostream>
#include <string_view>

namespace {

std::string_view readEnv(const char* name) noexcept
{
    const char* value = std::getenv(name);
    if (value == nullptr) {
        return std::string_view { };
    }
    return std::string_view { value };
}

} // namespace

int main(int argc, char** argv)
{
    const dreadnought::a11y::MonochromeEnvInput env {
        readEnv("NO_COLOR"),
        readEnv("NO_COLOUR"),
        false,
    };
    const std::string_view cmd = (argc >= 2) ? std::string_view { argv[1] } : std::string_view { "--help" };
    const dreadnought::a11y::FormattedDiagnostic diag
        = dreadnought::a11y::OperatorDiagnostics::evaluateCommand(cmd, env);
    const std::string_view text(diag.text.data(), diag.length);
    if (diag.writeToStderr) {
        std::cerr << text << '\n';
    } else {
        std::cout << text << '\n';
    }
    return diag.exitCode;
}
