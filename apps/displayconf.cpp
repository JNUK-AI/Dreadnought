#include "dreadnought/conformance/ConformanceRunner.hpp"

#include <iostream>
#include <span>
#include <string_view>

int main(int argc, char** argv)
{
    const std::array<dreadnought::conformance::ConformanceCase, dreadnought::conformance::kConformanceCaseCount> cases
        = dreadnought::conformance::ConformanceRunner::defaultCases();
    const std::string_view arg1 = (argc >= 2) ? std::string_view { argv[1] } : std::string_view { "--help" };

    if ((arg1 == "--help") || (arg1 == "-h")) {
        std::cout << "Usage: displayconf <--list|--suite <domain>|--help>\n";
        return 0;
    }
    if (arg1 == "--list") {
        for (size_t i = 0U; i < cases.size(); ++i) {
            std::cout << cases[i].caseId << ": " << cases[i].description << '\n';
        }
        return 0;
    }
    if (arg1 == "--suite") {
        const std::string_view domainName = (argc >= 3) ? std::string_view { argv[2] } : std::string_view { "all" };
        dreadnought::conformance::ConformanceDomain domain { dreadnought::conformance::ConformanceDomain::All };
        if (!dreadnought::conformance::ConformanceRunner::parseDomainName(domainName, domain)) {
            std::cerr << "[ERROR] displayconf: unknown suite domain; run displayconf --help for usage\n";
            return 2;
        }
        dreadnought::conformance::ConformanceRunner runner { };
        const dreadnought::conformance::ConformanceReport report = runner.runCases(
            std::span<const dreadnought::conformance::ConformanceCase>(cases.data(), cases.size()), domain);
        if (!report.allPassed) {
            std::cerr << "[ERROR] displayconf: failed case " << report.firstFailedId << '\n';
            return 6;
        }
        std::cout << "[OK] displayconf: " << report.passedCases << '/' << report.totalCases
                  << " conformance cases passed\n";
        return 0;
    }

    std::cerr << "[ERROR] displayconf: unknown argument; run displayconf --help for usage\n";
    return 2;
}
