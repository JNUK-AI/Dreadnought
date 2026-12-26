#include "dreadnought/proto/Bindings.hpp"
#include "dreadnought_ipc.hpp"

#include <array>
#include <csignal>
#include <cstdint>
#include <iostream>
#include <span>
#include <string>
#include <string_view>
#include <unistd.h>

namespace {

volatile sig_atomic_t g_stopRequested = 0;

void handleStopSignal(int) noexcept
{
    g_stopRequested = 1;
}

} // namespace

int main(int argc, char** argv)
{
    std::string socketPath { };
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if ((arg == "--help") || (arg == "-h")) {
            std::cout << "Usage: dreadnought-wm --socket <path>\n";
            return 0;
        }
        if ((arg == "--socket") && ((i + 1) < argc)) {
            socketPath = argv[++i];
        } else {
            std::cerr << "[ERROR] dreadnought-wm: invalid argument\n";
            return 2;
        }
    }
    if (socketPath.empty()) {
        std::cerr << "[ERROR] dreadnought-wm: --socket is required\n";
        return 2;
    }

    static_cast<void>(std::signal(SIGINT, handleStopSignal));
    static_cast<void>(std::signal(SIGTERM, handleStopSignal));

    const int fd = dreadnought::ipc::connectUnixSocket(socketPath, 20U, 20000U);
    if (fd < 0) {
        std::cerr << "[ERROR] dreadnought-wm: unable to connect to " << socketPath << '\n';
        return 5;
    }

    std::array<uint8_t, dreadnought::proto::kDisplayMaxInlineBytes> rxBuf { };
    size_t rxLen = 0U;
    dreadnought::proto::DisplayMessageHeader req { };
    dreadnought::proto::DisplayMessageHeader resp { };

    req.opcode = static_cast<uint64_t>(dreadnought::proto::DisplayOp::AttachWindowManager);
    if ((!dreadnought::ipc::sendFrame(fd, req, std::span<const uint8_t> { }))
        || (!dreadnought::ipc::recvFrame(fd, resp, rxBuf, rxLen)) || (resp.objectId == 0ULL)) {
        std::cerr << "[ERROR] dreadnought-wm: AttachWindowManager rejected\n";
        static_cast<void>(close(fd));
        return 3;
    }

    req        = dreadnought::proto::DisplayMessageHeader { };
    req.opcode = static_cast<uint64_t>(dreadnought::proto::DisplayOp::AdoptWmSnapshot);
    if ((!dreadnought::ipc::sendFrame(fd, req, std::span<const uint8_t> { }))
        || (!dreadnought::ipc::recvFrame(fd, resp, rxBuf, rxLen)) || (resp.objectId == 0ULL)) {
        std::cerr << "[ERROR] dreadnought-wm: AdoptWmSnapshot failed\n";
        static_cast<void>(close(fd));
        return 5;
    }

    req          = dreadnought::proto::DisplayMessageHeader { };
    req.opcode   = static_cast<uint64_t>(dreadnought::proto::DisplayOp::CommitLayoutTransaction);
    req.objectId = resp.objectId;
    if ((!dreadnought::ipc::sendFrame(fd, req, std::span<const uint8_t> { }))
        || (!dreadnought::ipc::recvFrame(fd, resp, rxBuf, rxLen))) {
        std::cerr << "[ERROR] dreadnought-wm: CommitLayoutTransaction failed\n";
        static_cast<void>(close(fd));
        return 5;
    }

    while (g_stopRequested == 0) {
        static_cast<void>(usleep(50000U));
    }

    static_cast<void>(close(fd));
    return 0;
}
