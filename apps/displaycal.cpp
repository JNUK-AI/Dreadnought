#include "dreadnought/proto/Bindings.hpp"
#include "dreadnought_ipc.hpp"

#include <array>
#include <cstdint>
#include <iostream>
#include <span>
#include <string>
#include <string_view>
#include <unistd.h>

int main(int argc, char** argv)
{
    std::string socketPath { };
    uint8_t preset = dreadnought::ipc::kCalPresetWarm;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if ((arg == "--help") || (arg == "-h")) {
            std::cout << "Usage: dreadnought-displaycal --socket <path> [--preset <identity|warm|cool>]\n";
            return 0;
        }
        if ((arg == "--socket") && ((i + 1) < argc)) {
            socketPath = argv[++i];
        } else if ((arg == "--preset") && ((i + 1) < argc)) {
            const std::string_view name(argv[++i]);
            if (name == "identity") {
                preset = dreadnought::ipc::kCalPresetIdentity;
            } else if (name == "warm") {
                preset = dreadnought::ipc::kCalPresetWarm;
            } else if (name == "cool") {
                preset = dreadnought::ipc::kCalPresetCool;
            } else {
                std::cerr << "[ERROR] dreadnought-displaycal: invalid preset (expected identity, warm, or cool)\n";
                return 2;
            }
        } else {
            std::cerr << "[ERROR] dreadnought-displaycal: invalid argument\n";
            return 2;
        }
    }
    if (socketPath.empty()) {
        std::cerr << "[ERROR] dreadnought-displaycal: --socket is required\n";
        return 2;
    }

    const int fd = dreadnought::ipc::connectUnixSocket(socketPath, 20U, 20000U);
    if (fd < 0) {
        std::cerr << "[ERROR] dreadnought-displaycal: unable to connect to " << socketPath << '\n';
        return 5;
    }

    dreadnought::proto::DisplayMessageHeader req { };
    req.opcode   = static_cast<uint64_t>(dreadnought::proto::DisplayOp::LoadCalibrationTable);
    req.objectId = 1ULL;
    const std::array<uint8_t, 1U> payload { preset };
    std::array<uint8_t, dreadnought::proto::kDisplayMaxInlineBytes> rxBuf { };
    size_t rxLen = 0U;
    dreadnought::proto::DisplayMessageHeader resp { };

    const bool ok = dreadnought::ipc::sendFrame(fd, req, std::span<const uint8_t>(payload.data(), payload.size()))
        && dreadnought::ipc::recvFrame(fd, resp, rxBuf, rxLen) && (resp.objectId >= 2ULL);
    static_cast<void>(close(fd));
    if (!ok) {
        std::cerr << "[ERROR] dreadnought-displaycal: calibration table load failed\n";
        return 3;
    }
    std::cout << "[OK] dreadnought-displaycal: output 1 calibration generation " << resp.objectId << '\n';
    return 0;
}
