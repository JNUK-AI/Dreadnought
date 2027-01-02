#include "demo_font.hpp"
#include "dreadnought/proto/Bindings.hpp"
#include "dreadnought_ipc.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstring>
#include <fcntl.h>
#include <iostream>
#include <span>
#include <string>
#include <string_view>
#include <sys/mman.h>
#include <unistd.h>

namespace {

volatile sig_atomic_t g_stopRequested = 0;

void handleStopSignal(int) noexcept
{
    g_stopRequested = 1;
}

[[nodiscard]] bool parseU64(std::string_view text, uint64_t& outVal) noexcept
{
    if (text.empty()) {
        return false;
    }
    uint64_t acc = 0ULL;
    for (const char ch : text) {
        if ((ch < '0') || (ch > '9')) {
            return false;
        }
        const uint64_t digit = static_cast<uint64_t>(ch - '0');
        if (acc > ((UINT64_MAX - digit) / 10ULL)) {
            return false;
        }
        acc = (acc * 10ULL) + digit;
    }
    outVal = acc;
    return true;
}

[[nodiscard]] uint32_t hsvToArgb(uint32_t hueDeg, float sat, float val) noexcept
{
    const float h = static_cast<float>(hueDeg % 360U) / 60.0F;
    const int i   = static_cast<int>(h);
    const float f = h - static_cast<float>(i);
    const float p = val * (1.0F - sat);
    const float q = val * (1.0F - (sat * f));
    const float t = val * (1.0F - (sat * (1.0F - f)));
    float r       = 0.0F;
    float g       = 0.0F;
    float b       = 0.0F;
    switch (i % 6) {
    case 0:
        r = val;
        g = t;
        b = p;
        break;
    case 1:
        r = q;
        g = val;
        b = p;
        break;
    case 2:
        r = p;
        g = val;
        b = t;
        break;
    case 3:
        r = p;
        g = q;
        b = val;
        break;
    case 4:
        r = t;
        g = p;
        b = val;
        break;
    default:
        r = val;
        g = p;
        b = q;
        break;
    }
    const auto toByte = [](float x) noexcept -> uint32_t {
        const float clamped = std::clamp(x, 0.0F, 1.0F);
        return static_cast<uint32_t>(clamped * 255.0F);
    };
    return 0xFF000000U | (toByte(r) << 16U) | (toByte(g) << 8U) | toByte(b);
}

[[nodiscard]] std::array<uint32_t, 360U> buildHueLut() noexcept
{
    std::array<uint32_t, 360U> lut { };
    for (uint32_t h = 0U; h < 360U; ++h) {
        lut[h] = hsvToArgb(h, 0.65F, 1.0F);
    }
    return lut;
}

[[nodiscard]] uint32_t scaleRgb(uint32_t argb, uint32_t scale256) noexcept
{
    const uint32_t r = (((argb >> 16U) & 0xFFU) * scale256) >> 8U;
    const uint32_t g = (((argb >> 8U) & 0xFFU) * scale256) >> 8U;
    const uint32_t b = ((argb & 0xFFU) * scale256) >> 8U;
    return 0xFF000000U | (r << 16U) | (g << 8U) | b;
}

struct ShmSlot {
    std::string name { };
    uint32_t* pixels { nullptr };
    size_t bytes { 0U };

    void release() noexcept
    {
        if ((pixels != nullptr) && (bytes > 0U)) {
            static_cast<void>(munmap(pixels, bytes));
        }
        if (!name.empty()) {
            static_cast<void>(shm_unlink(name.c_str()));
        }
        pixels = nullptr;
        bytes  = 0U;
        name.clear();
    }

    [[nodiscard]] bool allocate(std::string slotName, uint32_t w, uint32_t h)
    {
        release();
        const int shmFd = shm_open(slotName.c_str(), O_CREAT | O_RDWR | O_TRUNC, 0600);
        if (shmFd < 0) {
            return false;
        }
        const size_t newBytes = static_cast<size_t>(w) * static_cast<size_t>(h) * sizeof(uint32_t);
        if (ftruncate(shmFd, static_cast<off_t>(newBytes)) != 0) {
            static_cast<void>(close(shmFd));
            static_cast<void>(shm_unlink(slotName.c_str()));
            return false;
        }
        void* mapped = mmap(nullptr, newBytes, PROT_READ | PROT_WRITE, MAP_SHARED, shmFd, 0);
        static_cast<void>(close(shmFd));
        if (mapped == MAP_FAILED) {
            static_cast<void>(shm_unlink(slotName.c_str()));
            return false;
        }
        name   = std::move(slotName);
        pixels = static_cast<uint32_t*>(mapped);
        bytes  = newBytes;
        return true;
    }
};

struct ShmSwapchain {
    std::array<ShmSlot, 2U> slots { };
    size_t frontIdx { 0U };
    uint32_t width { 0U };
    uint32_t height { 0U };

    void release() noexcept
    {
        for (auto& slot : slots) {
            slot.release();
        }
        frontIdx = 0U;
        width    = 0U;
        height   = 0U;
    }

    [[nodiscard]] bool ensureSize(uint32_t targetW, uint32_t targetH, uint32_t surfId, uint64_t generation)
    {
        const uint32_t w = std::clamp(targetW, 64U, 1920U);
        const uint32_t h = std::clamp(targetH, 64U, 1080U);
        if ((slots[0].pixels != nullptr) && (slots[1].pixels != nullptr) && (w == width) && (h == height)) {
            return true;
        }
        release();
        const std::string base
            = "/dn-demo-" + std::to_string(getpid()) + "-" + std::to_string(surfId) + "-" + std::to_string(generation);
        if ((!slots[0].allocate(base + "-s0", w, h)) || (!slots[1].allocate(base + "-s1", w, h))) {
            release();
            return false;
        }
        width  = w;
        height = h;
        return true;
    }

    [[nodiscard]] size_t backIndex() const noexcept
    {
        return 1U - frontIdx;
    }

    void flip() noexcept
    {
        frontIdx = 1U - frontIdx;
    }
};

void renderDemoFrame(ShmSlot& slot, uint32_t w, uint32_t h, const std::array<uint32_t, 360U>& hueLut,
    std::string_view title, uint32_t baseHue, uint32_t surfId, uint64_t frameSeq, uint64_t elapsedMs,
    const dreadnought::ipc::ConfigureReplyPayload& cfg) noexcept
{
    const std::span<uint32_t> span(slot.pixels, static_cast<size_t>(w) * static_cast<size_t>(h));
    const uint32_t phase = static_cast<uint32_t>(elapsedMs / 16ULL);

    for (uint32_t y = 0U; y < h; ++y) {
        const size_t rowBase    = static_cast<size_t>(y) * static_cast<size_t>(w);
        const uint32_t rowScale = 56U + ((y * 72U) / ((h > 0U) ? h : 1U));
        const uint32_t rowTerm  = (y >> 2U) + phase;
        for (uint32_t x = 0U; x < w; ++x) {
            const uint32_t wave = ((x >> 2U) + rowTerm) % 360U;
            const uint32_t hue  = (baseHue + (wave >> 2U)) % 360U;
            span[rowBase + x]   = scaleRgb(hueLut[hue], rowScale);
        }
    }

    const uint32_t barW  = std::min(88U, w / 3U);
    const uint32_t spanW = (w > barW) ? (w - barW) : 1U;
    const uint32_t rawX  = static_cast<uint32_t>((elapsedMs / 4ULL) % (spanW * 2U));
    const uint32_t barX  = (rawX < spanW) ? rawX : ((spanW * 2U) - 1U - rawX);
    dreadnought::demo_font::fillRect(span, w, h, static_cast<int32_t>(barX), static_cast<int32_t>(h - 22U), barW, 12U,
        scaleRgb(hueLut[(baseHue + 180U) % 360U], 242U));

    const uint32_t panelH = std::min(150U, (h > 32U) ? (h - 32U) : h);
    const uint32_t panelW = std::min((w > 24U) ? (w - 24U) : w, 420U);
    dreadnought::demo_font::fillRect(span, w, h, 12, 12, panelW, panelH, 0xFF0B1120U);
    dreadnought::demo_font::drawRectBorder(
        span, w, h, 12, 12, panelW, panelH, 2U, (cfg.focused != 0U) ? 0xFF38BDF8U : 0xFF475569U);

    dreadnought::demo_font::drawText(span, w, h, 24, 24, title, 0xFFFFFFFFU, 2U);
    const std::string meta1 = "PID:" + std::to_string(getpid()) + "  SURF:#" + std::to_string(surfId);
    const std::string meta2 = "SIZE:" + std::to_string(w) + "X" + std::to_string(h) + "  F:" + std::to_string(frameSeq);
    const std::string meta3
        = std::string("FOCUS:") + ((cfg.focused != 0U) ? "YES" : "NO") + "  CAL:G" + std::to_string(cfg.calGeneration);
    const std::string meta4 = (cfg.wmAttached != 0U) ? "WM:ATTACHED" : "WM:SURVIVED WITHOUT WM!";
    const uint32_t wmCol    = (cfg.wmAttached != 0U) ? 0xFF4ADE80U : 0xFFFBBF24U;

    dreadnought::demo_font::drawText(span, w, h, 24, 52, meta1, 0xFFCBD5E1U, 2U);
    dreadnought::demo_font::drawText(span, w, h, 24, 78, meta2, 0xFFCBD5E1U, 2U);
    dreadnought::demo_font::drawText(span, w, h, 24, 104, meta3, 0xFF93C5FDU, 2U);
    dreadnought::demo_font::drawText(span, w, h, 24, 130, meta4, wmCol, 2U);
}

} // namespace

int main(int argc, char** argv)
{
    std::string socketPath { };
    std::string title { "DEMO CLIENT" };
    uint64_t hue       = 200ULL;
    uint64_t fps       = 60ULL;
    uint64_t maxFrames = 0ULL;

    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if ((arg == "--help") || (arg == "-h")) {
            std::cout << "Usage: dreadnought-demo --socket <path> [--title <name>] [--hue <0..359>] [--fps <1..60>] "
                         "[--frames <N>]\n";
            return 0;
        }
        if ((arg == "--socket") && ((i + 1) < argc)) {
            socketPath = argv[++i];
        } else if ((arg == "--title") && ((i + 1) < argc)) {
            title = argv[++i];
        } else if ((arg == "--hue") && ((i + 1) < argc) && parseU64(argv[i + 1], hue)) {
            ++i;
        } else if ((arg == "--fps") && ((i + 1) < argc) && parseU64(argv[i + 1], fps)) {
            ++i;
        } else if ((arg == "--frames") && ((i + 1) < argc) && parseU64(argv[i + 1], maxFrames)) {
            ++i;
        } else {
            std::cerr << "[ERROR] dreadnought-demo: invalid argument\n";
            return 2;
        }
    }
    if (socketPath.empty()) {
        std::cerr << "[ERROR] dreadnought-demo: --socket is required\n";
        return 2;
    }

    const uint32_t clampedFps = static_cast<uint32_t>(std::clamp<uint64_t>(fps, 1ULL, 60ULL));
    const auto framePeriod    = std::chrono::microseconds(1000000U / clampedFps);
    const auto hueLut         = buildHueLut();

    static_cast<void>(std::signal(SIGINT, handleStopSignal));
    static_cast<void>(std::signal(SIGTERM, handleStopSignal));

    const int fd = dreadnought::ipc::connectUnixSocket(socketPath, 30U, 25000U);
    if (fd < 0) {
        std::cerr << "[ERROR] dreadnought-demo: unable to connect to " << socketPath << '\n';
        return 5;
    }

    std::array<uint8_t, dreadnought::proto::kDisplayMaxInlineBytes> rxBuf { };
    size_t rxLen = 0U;
    dreadnought::proto::DisplayMessageHeader req { };
    dreadnought::proto::DisplayMessageHeader resp { };
    req.opcode = static_cast<uint64_t>(dreadnought::proto::DisplayOp::CreateSurface);
    if ((!dreadnought::ipc::sendFrame(fd, req, std::span<const uint8_t> { }))
        || (!dreadnought::ipc::recvFrame(fd, resp, rxBuf, rxLen)) || (resp.objectId == 0ULL)) {
        std::cerr << "[ERROR] dreadnought-demo: CreateSurface failed\n";
        static_cast<void>(close(fd));
        return 5;
    }
    const uint32_t surfId = static_cast<uint32_t>(resp.objectId);

    ShmSwapchain swapchain { };
    dreadnought::ipc::ConfigureReplyPayload cfg { };
    cfg.assignedWidthPx  = 560U;
    cfg.assignedHeightPx = 380U;
    cfg.wmAttached       = 1U;
    cfg.calGeneration    = 1U;

    uint64_t frameSeq    = 1ULL;
    uint64_t shmGen      = 1ULL;
    bool serverClosed    = false;
    const auto startTime = std::chrono::steady_clock::now();
    auto nextFrame       = startTime;

    while (g_stopRequested == 0) {
        const auto now = std::chrono::steady_clock::now();
        const uint64_t elMs
            = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(now - startTime).count());
        const uint32_t nextW = (cfg.assignedWidthPx >= 64U) ? cfg.assignedWidthPx : 560U;
        const uint32_t nextH = (cfg.assignedHeightPx >= 64U) ? cfg.assignedHeightPx : 380U;
        if ((nextW != swapchain.width) || (nextH != swapchain.height)) {
            ++shmGen;
            if (!swapchain.ensureSize(nextW, nextH, surfId, shmGen)) {
                std::cerr << "[ERROR] dreadnought-demo: SHM allocation failed\n";
                break;
            }
        }

        const size_t backIdx = swapchain.backIndex();
        ShmSlot& backSlot    = swapchain.slots[backIdx];
        renderDemoFrame(backSlot, swapchain.width, swapchain.height, hueLut, title, static_cast<uint32_t>(hue), surfId,
            frameSeq, elMs, cfg);
        std::atomic_thread_fence(std::memory_order_release);

        dreadnought::ipc::FrameSubmitPayload submit { };
        submit.magic        = dreadnought::ipc::kFrameSubmitMagic;
        submit.widthPx      = swapchain.width;
        submit.heightPx     = swapchain.height;
        submit.stridePixels = swapchain.width;
        submit.frameSeq     = frameSeq;
        std::memcpy(submit.shmName, backSlot.name.c_str(), std::min(backSlot.name.size(), sizeof(submit.shmName) - 1U));

        std::array<uint8_t, sizeof(submit)> txBytes { };
        std::memcpy(txBytes.data(), &submit, sizeof(submit));
        req          = dreadnought::proto::DisplayMessageHeader { };
        req.opcode   = static_cast<uint64_t>(dreadnought::proto::DisplayOp::SubmitFrameBatch);
        req.objectId = static_cast<uint64_t>(surfId);
        if ((!dreadnought::ipc::sendFrame(fd, req, std::span<const uint8_t>(txBytes.data(), txBytes.size())))
            || (!dreadnought::ipc::recvFrame(fd, resp, rxBuf, rxLen)) || (resp.objectId != 0ULL)) {
            serverClosed = true;
            break;
        }
        swapchain.flip();
        if (rxLen == sizeof(cfg)) {
            dreadnought::ipc::ConfigureReplyPayload nextCfg { };
            std::memcpy(&nextCfg, rxBuf.data(), sizeof(nextCfg));
            if (nextCfg.magic == dreadnought::ipc::kConfigureReplyMagic) {
                cfg = nextCfg;
            }
        }
        if ((maxFrames > 0ULL) && (frameSeq >= maxFrames)) {
            break;
        }
        ++frameSeq;
        nextFrame += framePeriod;
        const auto after = std::chrono::steady_clock::now();
        if (after < nextFrame) {
            const auto remUs = std::chrono::duration_cast<std::chrono::microseconds>(nextFrame - after).count();
            if (remUs > 0) {
                static_cast<void>(usleep(static_cast<useconds_t>(remUs)));
            }
        } else if ((after - nextFrame) > std::chrono::milliseconds(50)) {
            nextFrame = after;
        }
    }

    if (!serverClosed) {
        req          = dreadnought::proto::DisplayMessageHeader { };
        req.opcode   = static_cast<uint64_t>(dreadnought::proto::DisplayOp::DestroySurface);
        req.objectId = static_cast<uint64_t>(surfId);
        static_cast<void>(dreadnought::ipc::sendFrame(fd, req, std::span<const uint8_t> { }));
        static_cast<void>(dreadnought::ipc::recvFrame(fd, resp, rxBuf, rxLen));
    }
    swapchain.release();
    static_cast<void>(close(fd));
    return 0;
}
