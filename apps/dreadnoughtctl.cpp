#include "dreadnought/a11y/OperatorDiagnostics.hpp"
#include "dreadnought_ipc.hpp"

#include <array>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <span>
#include <string>
#include <string_view>
#include <unistd.h>

namespace {

std::string_view readEnv(const char* name) noexcept
{
    const char* value = std::getenv(name);
    if (value == nullptr) {
        return std::string_view { };
    }
    return std::string_view { value };
}

bool isKnownSubcommand(std::string_view cmd) noexcept
{
    return (cmd == "status") || (cmd == "outputs") || (cmd == "theme") || (cmd == "shortcuts");
}

int queryLiveServer(std::string_view socketPath, std::string_view cmd)
{
    const int fd = dreadnought::ipc::connectUnixSocket(socketPath, 5U, 10000U);
    if (fd < 0) {
        std::cerr << "[ERROR] dreadnoughtctl: display service disconnected (" << socketPath << ")\n";
        return 5;
    }
    dreadnought::proto::DisplayMessageHeader req { };
    req.opcode = static_cast<uint64_t>(dreadnought::proto::DisplayOp::QueryOutputs);
    dreadnought::proto::DisplayMessageHeader resp { };
    std::array<uint8_t, dreadnought::proto::kDisplayMaxInlineBytes> rxBuf { };
    size_t rxLen  = 0U;
    const bool ok = dreadnought::ipc::sendFrame(fd, req, std::span<const uint8_t> { })
        && dreadnought::ipc::recvFrame(fd, resp, rxBuf, rxLen) && (rxLen >= sizeof(dreadnought::ipc::StatusPayload));
    static_cast<void>(close(fd));
    if (!ok) {
        std::cerr << "[ERROR] dreadnoughtctl: invalid response from display service\n";
        return 5;
    }
    dreadnought::ipc::StatusPayload status { };
    std::memcpy(&status, rxBuf.data(), sizeof(status));
    if (cmd == "outputs") {
        std::cout << "[OK] dreadnoughtctl: outputs=" << status.connectedOutputs << " cal_gen=" << status.calGeneration
                  << '\n';
    } else if (cmd == "theme") {
        std::cout << "[OK] dreadnoughtctl: theme: high-contrast zero-motion\n";
    } else if (cmd == "shortcuts") {
        std::cout << "[OK] dreadnoughtctl: shortcuts: broker active\n";
    } else {
        std::cout << "[OK] dreadnoughtctl: outputs=" << status.connectedOutputs << " surfaces=" << status.activeSurfaces
                  << " wm_attached=" << status.wmAttached << " cal_gen=" << status.calGeneration
                  << " tx_serial=" << status.lastTxSerial << " snapshot_ver=" << status.snapshotVersion << '\n';
    }
    return 0;
}

} // namespace

int main(int argc, char** argv)
{
    const dreadnought::a11y::MonochromeEnvInput env {
        readEnv("NO_COLOR"),
        readEnv("NO_COLOUR"),
        isatty(STDOUT_FILENO) != 0,
    };

    std::string socketPath(readEnv("DREADNOUGHT_SOCKET"));
    bool explicitSocket = !socketPath.empty();
    std::string_view cmd { };
    bool wantHelp = false;

    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if ((arg == "--help") || (arg == "-h")) {
            wantHelp = true;
            continue;
        }
        if ((arg == "--socket") && ((i + 1) < argc)) {
            socketPath     = argv[++i];
            explicitSocket = true;
            continue;
        }
        if (cmd.empty()) {
            cmd = arg;
            continue;
        }
        std::cerr << "[ERROR] dreadnoughtctl: unexpected extra argument; run dreadnoughtctl --help\n";
        return 2;
    }

    if (wantHelp) {
        if (isKnownSubcommand(cmd)) {
            std::cout << "Usage: dreadnoughtctl " << cmd << " [--socket <path>]\n";
            return 0;
        }
        std::cout << "Usage: dreadnoughtctl <status|outputs|theme|shortcuts|--help> [--socket <path>]\n";
        return 0;
    }
    if (cmd.empty()) {
        cmd = "--help";
    }
    if (explicitSocket && isKnownSubcommand(cmd)) {
        return queryLiveServer(socketPath, cmd);
    }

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
