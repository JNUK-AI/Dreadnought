#include "demo_font.hpp"
#include "dreadnought/a11y/AccessibleTheme.hpp"
#include "dreadnought/calibrator/CalibrationAuthority.hpp"
#include "dreadnought/calibrator/CalibrationTableStore.hpp"
#include "dreadnought/calibrator/OutputCalibrationMap.hpp"
#include "dreadnought/compositor/BackbufferCompositor.hpp"
#include "dreadnought/compositor/SwapchainLease.hpp"
#include "dreadnought/driver/OutputRegistry.hpp"
#include "dreadnought/isolation/CapabilityDescriptor.hpp"
#include "dreadnought/isolation/SurfaceRegistry.hpp"
#include "dreadnought/proto/Bindings.hpp"
#include "dreadnought/proto/OutputGeometryWire.hpp"
#include "dreadnought/supervision/CalibrationRetentionGuard.hpp"
#include "dreadnought/supervision/OrphanTransactionCleaner.hpp"
#include "dreadnought/supervision/SessionSurvivalTable.hpp"
#include "dreadnought/supervision/WmSnapshotHandshake.hpp"
#include "dreadnought/transport/SubRegionArena.hpp"
#include "dreadnought/wm/ConfigureNegotiator.hpp"
#include "dreadnought/wm/LayoutTransaction.hpp"
#include "dreadnought/wm/OutputLayoutGraph.hpp"
#include "dreadnought/wm/SsdRenderer.hpp"
#include "dreadnought/wm/WmSessionAuthority.hpp"
#include "dreadnought_ipc.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <iostream>
#include <poll.h>
#include <span>
#include <string>
#include <string_view>
#include <sys/mman.h>
#include <unistd.h>
#include <vector>

#ifdef DREADNOUGHT_HAS_SDL2
#include <SDL.h>
#endif

namespace {

constexpr uint32_t kStatusBarHeightPx = 32U;
constexpr size_t kMaxLivePeers        = 64U;

volatile sig_atomic_t g_stopRequested    = 0;
volatile sig_atomic_t g_captureRequested = 0;

void handleStopSignal(int) noexcept
{
    g_stopRequested = 1;
}

void handleCaptureSignal(int) noexcept
{
    g_captureRequested = 1;
}

struct PeerState {
    int fd { -1 };
    dreadnought::ipc::PeerCred cred { };
    bool isClient { false };
    bool isWm { false };
    bool isCalibrator { false };
};

struct MappedShmSlot {
    std::string name { };
    void* ptr { nullptr };
    size_t bytes { 0U };
};

struct LiveSurfaceState {
    uint32_t surfaceId { 0U };
    int peerFd { -1 };
    std::array<MappedShmSlot, 2U> shmSlots { };
    size_t activeSlot { 0U };
    uint32_t bufWidth { 0U };
    uint32_t bufHeight { 0U };
    uint32_t bufStride { 0U };
    uint64_t frameSeq { 0ULL };
    dreadnought::proto::PixelRect32 bounds { 16, 64, 640U, 420U };
    uint16_t workspaceId { 1U };
    bool floating { false };
    bool focused { false };
    std::vector<uint32_t> chromePixels { };
    uint32_t cachedChromeW { 0U };
    uint32_t cachedChromeH { 0U };
    uint32_t cachedChromeSurfaceId { 0U };
    bool cachedChromeFocused { false };
    bool cachedChromeHighContrast { false };
    bool cachedChromeFloating { false };
};

[[nodiscard]] dreadnought::a11y::ThemeProfile makeStandardDemoProfile() noexcept
{
    dreadnought::wm::SsdChromeMetrics metrics { };
    metrics.titleHeightPx       = 28U;
    metrics.borderWidthPx       = 2U;
    metrics.buttonSizePx        = 22U;
    metrics.activeTitleColour   = 0xFF1E3A5FU;
    metrics.inactiveTitleColour = 0xFF2B3648U;
    metrics.borderColour        = 0xFF38BDF8U;
    metrics.closeColour         = 0xFFEF4444U;
    return dreadnought::a11y::ThemeProfile {
        dreadnought::a11y::ThemeMode::Standard,
        metrics,
        0U,
        true,
    };
}

[[nodiscard]] dreadnought::colour::CalibrationLut buildCalibrationLut(uint8_t preset) noexcept
{
    dreadnought::colour::CalibrationLut lut = dreadnought::calibrator::makeIdentityTable();
    if (preset == dreadnought::ipc::kCalPresetIdentity) {
        return lut;
    }
    if (preset < 128U) {
        for (size_t i = 0U; i < lut.vcgtRed.size(); ++i) {
            const uint32_t v = static_cast<uint32_t>(i) + static_cast<uint32_t>(preset);
            lut.vcgtRed[i]   = (v > 255U) ? 255U : static_cast<uint8_t>(v);
        }
        return lut;
    }
    for (size_t i = 0U; i < lut.vcgtBlue.size(); ++i) {
        const uint32_t r = (i > 12U) ? (static_cast<uint32_t>(i) - 12U) : 0U;
        const uint32_t b = static_cast<uint32_t>(i) + 28U;
        lut.vcgtRed[i]   = static_cast<uint8_t>(r);
        lut.vcgtBlue[i]  = (b > 255U) ? 255U : static_cast<uint8_t>(b);
    }
    return lut;
}

class DisplayServer final {
public:
    DisplayServer(uint64_t wmBadgeOverride, uint64_t calBadgeOverride, uint32_t widthPx, uint32_t heightPx) noexcept
        : m_wmBadgeOverride(wmBadgeOverride)
        , m_calBadgeOverride(calBadgeOverride)
        , m_outWidth(widthPx)
        , m_outHeight(heightPx)
        , m_wmAuth(wmBadgeOverride)
        , m_calAuth(calBadgeOverride)
    {
        const dreadnought::proto::OutputModeWire primary {
            1U,
            m_outWidth,
            m_outHeight,
            m_outWidth * 4U,
            60U,
            1000U,
        };
        static_cast<void>(m_outputs.connectOutput(primary));
        const std::array<dreadnought::wm::OutputPlacement, 1U> initialLayout { {
            dreadnought::wm::OutputPlacement {
                1U, dreadnought::proto::PixelRect32 { 0, 0, m_outWidth, m_outHeight }, 1000U },
        } };
        static_cast<void>(m_layout.applyLayout(initialLayout));
        static_cast<void>(m_calMap.registerOutput(1U));
        static_cast<void>(m_calGuard.pinCommittedOutput(m_calMap, 1U));
        static_cast<void>(m_theme.applyProfile(makeStandardDemoProfile()));
        const size_t pixelCount = static_cast<size_t>(m_outWidth) * static_cast<size_t>(m_outHeight);
        m_frontBuffer.assign(pixelCount, 0xFF0F172AU);
        m_backBuffer.assign(pixelCount, 0xFF0F172AU);
        buildDirtyTiles();
    }

    ~DisplayServer() noexcept
    {
        for (auto& surf : m_liveSurfaces) {
            unmapSurface(surf);
        }
    }

    DisplayServer(const DisplayServer&)            = delete;
    DisplayServer& operator=(const DisplayServer&) = delete;

    [[nodiscard]] bool handleMessage(PeerState& peer, const dreadnought::proto::DisplayMessageHeader& req,
        const std::array<uint8_t, dreadnought::proto::kDisplayMaxInlineBytes>& payload, size_t payloadLen,
        bool& outShutdown) noexcept
    {
        outShutdown   = false;
        const auto op = static_cast<dreadnought::proto::DisplayOp>(req.opcode);
        switch (op) {
        case dreadnought::proto::DisplayOp::QueryOutputs:
            return replyStatus(peer.fd, req.opcode, 0ULL);
        case dreadnought::proto::DisplayOp::QuerySemanticTree:
            return handleQuerySemanticTree(peer, req.opcode);
        case dreadnought::proto::DisplayOp::CreateSurface:
            return handleCreateSurface(peer, req.opcode);
        case dreadnought::proto::DisplayOp::DestroySurface:
            return handleDestroySurface(peer, req);
        case dreadnought::proto::DisplayOp::SubmitFrameBatch:
            return handleSubmitFrame(peer, req, payload, payloadLen);
        case dreadnought::proto::DisplayOp::AttachWindowManager:
            return handleAttachWm(peer, req.opcode);
        case dreadnought::proto::DisplayOp::AdoptWmSnapshot:
            return handleAdoptSnapshot(peer, req.opcode);
        case dreadnought::proto::DisplayOp::CommitLayoutTransaction:
            return handleCommitLayout(peer, req, payload, payloadLen);
        case dreadnought::proto::DisplayOp::LoadCalibrationTable:
            return handleLoadCalibration(peer, req, payload, payloadLen);
        case dreadnought::proto::DisplayOp::RegisterShortcut:
            if (peer.isClient || peer.isCalibrator) {
                return replyCode(peer.fd, req.opcode, 1ULL);
            }
            enqueueShortcut(static_cast<uint32_t>(req.objectId));
            return replyCode(peer.fd, req.opcode, 0ULL);
        case dreadnought::proto::DisplayOp::Shutdown:
            if (peer.isClient || peer.isCalibrator) {
                return replyCode(peer.fd, req.opcode, 1ULL);
            }
            outShutdown = true;
            return replyCode(peer.fd, req.opcode, 0ULL);
        default:
            return replyCode(peer.fd, req.opcode, 1ULL);
        }
    }

    void handlePeerDisconnect(const PeerState& peer) noexcept
    {
        if (peer.isWm) {
            static_cast<void>(dreadnought::supervision::preserveOnWmDisconnect(m_survival, m_wmAuth));
            static_cast<void>(
                dreadnought::supervision::reconcileAfterWmExit(m_cleaner, m_negotiator, m_focusRouter, m_survival));
            m_handshake.resetOnWmDisconnect();
            m_wmAttachedGen  = 0ULL;
            m_pendingKeyCode = dreadnought::ipc::WmShortcutKey::kKeyNone;
            ++m_layoutRevision;
            m_sceneDirty = true;
        }
        if (peer.isCalibrator) {
            static_cast<void>(dreadnought::supervision::retainOnCalibratorExit(m_calGuard, m_calMap));
        }
        if (peer.isClient || ((!peer.isWm) && (!peer.isCalibrator))) {
            removeClientSurfacesForFd(peer.fd);
        }
    }

    void enqueueShortcut(uint32_t keyCode) noexcept
    {
        if (keyCode == dreadnought::ipc::WmShortcutKey::kKeyCycleCalibration) {
            cycleLocalCalibration();
            return;
        }
        m_pendingKeyCode = keyCode;
    }

    [[nodiscard]] uint32_t hitTestSurfaceAction(int32_t px, int32_t py) const noexcept
    {
        const dreadnought::wm::SsdChromeMetrics& metrics = m_theme.activeProfile().metrics;
        const auto checkList                             = [&](bool floatingPass) -> uint32_t {
            for (size_t i = m_liveSurfaces.size(); i > 0U; --i) {
                const auto& surf = m_liveSurfaces[i - 1U];
                if ((surf.floating != floatingPass) || (surf.workspaceId != m_activeWorkspace)) {
                    continue;
                }
                const int64_t x0 = static_cast<int64_t>(surf.bounds.x);
                const int64_t y0 = static_cast<int64_t>(surf.bounds.y);
                const int64_t x1 = x0 + static_cast<int64_t>(surf.bounds.width);
                const int64_t y1 = y0 + static_cast<int64_t>(surf.bounds.height);
                const int64_t qx = static_cast<int64_t>(px);
                const int64_t qy = static_cast<int64_t>(py);
                if ((qx < x0) || (qx >= x1) || (qy < y0) || (qy >= y1)) {
                    continue;
                }
                const uint32_t localX = static_cast<uint32_t>(qx - x0);
                const uint32_t localY = static_cast<uint32_t>(qy - y0);
                if (localY < metrics.titleHeightPx) {
                    const auto btn
                        = dreadnought::wm::SsdRenderer::hitTestChrome(localX, localY, surf.bounds.width, metrics);
                    if (btn == dreadnought::wm::SsdButtonKind::Close) {
                        return dreadnought::ipc::WmShortcutKey::kKeyCloseSurfaceBase + surf.surfaceId;
                    }
                }
                return dreadnought::ipc::WmShortcutKey::kKeyFocusSurfaceBase + surf.surfaceId;
            }
            return dreadnought::ipc::WmShortcutKey::kKeyNone;
        };
        const uint32_t hitFloat = checkList(true);
        if (hitFloat != dreadnought::ipc::WmShortcutKey::kKeyNone) {
            return hitFloat;
        }
        return checkList(false);
    }

    [[nodiscard]] bool renderCompositeFrame() noexcept
    {
        if (m_frontBuffer.empty() || m_backBuffer.empty()) {
            return false;
        }
        dreadnought::calibrator::CalibrationSnapshot calSnap { };
        static_cast<void>(dreadnought::calibrator::lookupOutputTable(m_calMap, 1U, calSnap));
        if (calSnap.generation == 0ULL) {
            return false;
        }

        const bool highContrast
            = (m_theme.activeProfile().mode == dreadnought::a11y::ThemeMode::HighContrastZeroMotion);
        drawDesktopBackdrop(highContrast);
        drawStatusBar(highContrast, calSnap.generation);

        const dreadnought::wm::SsdChromeMetrics& metrics = m_theme.activeProfile().metrics;
        dreadnought::transport::SubRegionArena chromeArena { };
        static_cast<void>(chromeArena.init(1U, dreadnought::transport::kMaxSharedRegionBytes));

        std::array<dreadnought::compositor::SurfaceLayerView, dreadnought::compositor::kMaxCompositeLayers> layers { };
        size_t layerCount = 0U;

        const auto stagePass = [&](bool floatingPass) {
            for (auto& surf : m_liveSurfaces) {
                if ((surf.floating != floatingPass) || (surf.workspaceId != m_activeWorkspace)) {
                    continue;
                }
                if ((layerCount + 1U) > dreadnought::compositor::kMaxCompositeLayers) {
                    break;
                }
                stageSurfaceLayers(surf, metrics, chromeArena, layers, layerCount);
            }
        };
        stagePass(false);
        stagePass(true);

        dreadnought::compositor::BackbufferTarget target {
            m_backBufferId,
            std::span<uint32_t>(m_backBuffer.data(), m_backBuffer.size()),
            m_frontBuffer.data(),
            m_outWidth,
            m_outHeight,
            m_outWidth,
        };
        const dreadnought::compositor::DirtyTileBatchInput batch {
            std::span<const dreadnought::compositor::SurfaceLayerView>(layers.data(), layerCount),
            std::span<const dreadnought::proto::PixelRect32>(m_dirtyTiles.data(), m_dirtyTiles.size()),
            &calSnap,
            m_frameSeq++,
        };
        dreadnought::compositor::CompositedFrame outFrame { };
        if (!m_compositor.compositeDirtyTiles(target, batch, outFrame)) {
            return false;
        }
        m_frontBuffer.swap(m_backBuffer);
        m_backBufferId = (m_backBufferId == 1U) ? 2U : 1U;
        m_sceneDirty   = false;
        return true;
    }

    [[nodiscard]] bool isSceneDirty() const noexcept
    {
        return m_sceneDirty;
    }

    [[nodiscard]] const uint32_t* frontPixels() const noexcept
    {
        return m_frontBuffer.data();
    }

    [[nodiscard]] uint32_t outputWidth() const noexcept
    {
        return m_outWidth;
    }

    [[nodiscard]] uint32_t outputHeight() const noexcept
    {
        return m_outHeight;
    }

private:
    static void unmapSlot(MappedShmSlot& slot) noexcept
    {
        if ((slot.ptr != nullptr) && (slot.bytes > 0U)) {
            static_cast<void>(munmap(slot.ptr, slot.bytes));
        }
        slot.ptr   = nullptr;
        slot.bytes = 0U;
        slot.name.clear();
    }

    static void unmapSurface(LiveSurfaceState& surf) noexcept
    {
        for (auto& slot : surf.shmSlots) {
            unmapSlot(slot);
        }
        surf.activeSlot = 0U;
    }

    void buildDirtyTiles() noexcept
    {
        m_dirtyTiles.clear();
        for (uint32_t y = 0U; y < m_outHeight; y += dreadnought::colour::kCalibrationTilePx) {
            const uint32_t th = std::min(dreadnought::colour::kCalibrationTilePx, m_outHeight - y);
            for (uint32_t x = 0U; x < m_outWidth; x += dreadnought::colour::kCalibrationTilePx) {
                const uint32_t tw = std::min(dreadnought::colour::kCalibrationTilePx, m_outWidth - x);
                m_dirtyTiles.push_back(
                    dreadnought::proto::PixelRect32 { static_cast<int32_t>(x), static_cast<int32_t>(y), tw, th });
            }
        }
    }

    [[nodiscard]] LiveSurfaceState* findLiveSurface(uint32_t surfId) noexcept
    {
        for (auto& surf : m_liveSurfaces) {
            if (surf.surfaceId == surfId) {
                return &surf;
            }
        }
        return nullptr;
    }

    void removeSurfaceById(uint32_t surfId) noexcept
    {
        dreadnought::supervision::SurvivingSurfaceRecord rec { };
        if (m_survival.findSurface(surfId, rec)) {
            static_cast<void>(m_surfaces.destroySurface(rec.capability, rec.capability.ownerBadge));
            static_cast<void>(m_survival.removeClientSurface(surfId));
            static_cast<void>(m_negotiator.unregisterSurface(surfId));
            static_cast<void>(m_leases.unregisterBuffer(surfId));
        }
        for (size_t i = m_liveSurfaces.size(); i > 0U; --i) {
            if (m_liveSurfaces[i - 1U].surfaceId == surfId) {
                unmapSurface(m_liveSurfaces[i - 1U]);
                m_liveSurfaces.erase(m_liveSurfaces.begin() + static_cast<std::ptrdiff_t>(i - 1U));
            }
        }
        if (m_focusedSurfaceId == surfId) {
            m_focusedSurfaceId = m_liveSurfaces.empty() ? 0U : m_liveSurfaces.front().surfaceId;
        }
        ++m_layoutRevision;
        m_sceneDirty = true;
    }

    void removeClientSurfacesForFd(int peerFd) noexcept
    {
        std::vector<uint32_t> toRemove { };
        for (const auto& surf : m_liveSurfaces) {
            if (surf.peerFd == peerFd) {
                toRemove.push_back(surf.surfaceId);
            }
        }
        for (const uint32_t id : toRemove) {
            removeSurfaceById(id);
        }
    }

    void cycleLocalCalibration() noexcept
    {
        m_calPresetIndex = (m_calPresetIndex + 1U) % 3U;
        const std::array<uint8_t, 3U> presets {
            dreadnought::ipc::kCalPresetIdentity,
            dreadnought::ipc::kCalPresetWarm,
            dreadnought::ipc::kCalPresetCool,
        };
        const dreadnought::ipc::PeerCred selfCred {
            static_cast<uint32_t>(getpid()),
            static_cast<uint32_t>(getuid()),
            true,
        };
        const uint64_t calBadge
            = (m_calAuth.calibratorBadge() != 0ULL) ? m_calAuth.calibratorBadge() : resolveCalBadge(selfCred);
        const auto calCap = dreadnought::isolation::mintDescriptor(2U, 1ULL, calBadge,
            dreadnought::isolation::kRightRead | dreadnought::isolation::kRightWrite
                | dreadnought::isolation::kRightManage,
            dreadnought::isolation::ObjectKind::Calibrator);
        const dreadnought::calibrator::CalibratorCredentials creds { calBadge, calCap };
        const dreadnought::colour::CalibrationLut lut = buildCalibrationLut(presets[m_calPresetIndex]);
        if (dreadnought::calibrator::bindOutputTable(m_calMap, 1U, m_calAuth, creds, lut)) {
            static_cast<void>(m_calGuard.pinCommittedOutput(m_calMap, 1U));
            m_sceneDirty = true;
        }
    }

    void drawDesktopBackdrop(bool highContrast) noexcept
    {
        const uint32_t bg = highContrast ? 0xFF000000U : 0xFF0F172AU;
        std::fill(m_backBuffer.begin(), m_backBuffer.end(), bg);
        if (!highContrast) {
            const std::span<uint32_t> dst(m_backBuffer.data(), m_backBuffer.size());
            for (uint32_t y = kStatusBarHeightPx; y < m_outHeight; y += 64U) {
                dreadnought::demo_font::fillRect(
                    dst, m_outWidth, m_outHeight, 0, static_cast<int32_t>(y), m_outWidth, 1U, 0xFF162136U);
            }
            for (uint32_t x = 0U; x < m_outWidth; x += 64U) {
                dreadnought::demo_font::fillRect(dst, m_outWidth, m_outHeight, static_cast<int32_t>(x),
                    static_cast<int32_t>(kStatusBarHeightPx), 1U, m_outHeight - kStatusBarHeightPx, 0xFF162136U);
            }
        }
        if (m_liveSurfaces.empty()) {
            const std::span<uint32_t> dst(m_backBuffer.data(), m_backBuffer.size());
            dreadnought::demo_font::drawText(dst, m_outWidth, m_outHeight, 32, static_cast<int32_t>(m_outHeight / 2U),
                "NO CLIENT SURFACES. LAUNCH DREADNOUGHT-DEMO.", 0xFF94A3B8U, 2U);
        }
    }

    void drawStatusBar(bool highContrast, uint64_t calGen) noexcept
    {
        const std::span<uint32_t> dst(m_backBuffer.data(), m_backBuffer.size());
        const uint32_t barBg   = highContrast ? 0xFF000000U : 0xFF0B1120U;
        const uint32_t barLine = highContrast ? 0xFFFFFFFFU : 0xFF38BDF8U;
        const uint32_t textCol = highContrast ? 0xFFFFFFFFU : 0xFFE2E8F0U;
        const uint32_t wmCol   = (m_wmAuth.sessionState() == dreadnought::wm::WmSessionState::Attached)
            ? (highContrast ? 0xFFFFFFFFU : 0xFF4ADE80U)
            : 0xFFFBBF24U;
        dreadnought::demo_font::fillRect(dst, m_outWidth, m_outHeight, 0, 0, m_outWidth, kStatusBarHeightPx, barBg);
        dreadnought::demo_font::fillRect(
            dst, m_outWidth, m_outHeight, 0, static_cast<int32_t>(kStatusBarHeightPx - 2U), m_outWidth, 2U, barLine);

        const std::string left = "DREADNOUGHT  WS:" + std::to_string(m_activeWorkspace) + "/3  CAL:G"
            + std::to_string(calGen) + "  " + (highContrast ? "HC" : "STD")
            + "  SURFS:" + std::to_string(m_liveSurfaces.size());
        dreadnought::demo_font::drawText(dst, m_outWidth, m_outHeight, 12, 9, left, textCol, 2U);

        const std::string wmState = (m_wmAuth.sessionState() == dreadnought::wm::WmSessionState::Attached)
            ? "WM:ATTACHED"
            : "WM:DETACHED(SURVIVAL)";
        dreadnought::demo_font::drawText(dst, m_outWidth, m_outHeight, 560, 9, wmState, wmCol, 2U);

        dreadnought::demo_font::drawText(dst, m_outWidth, m_outHeight, 880, 12,
            "TAB:FOCUS 1-3:WS F:FLT S:SPLIT H:HC C:CAL Q:CLOSE", 0xFF94A3B8U, 1U);
    }

    void stageSurfaceLayers(LiveSurfaceState& surf, const dreadnought::wm::SsdChromeMetrics& metrics,
        dreadnought::transport::SubRegionArena& chromeArena,
        std::array<dreadnought::compositor::SurfaceLayerView, dreadnought::compositor::kMaxCompositeLayers>& layers,
        size_t& layerCount) noexcept
    {
        if ((surf.bounds.width < 32U) || (surf.bounds.height <= metrics.titleHeightPx)) {
            return;
        }
        const std::span<uint32_t> dst(m_backBuffer.data(), m_backBuffer.size());
        dreadnought::wm::SsdChromeMetrics surfMetrics = metrics;
        if (surf.focused) {
            surfMetrics.borderColour
                = (m_theme.activeProfile().mode == dreadnought::a11y::ThemeMode::HighContrastZeroMotion) ? 0xFFFFFF00U
                                                                                                         : 0xFF38BDF8U;
        } else {
            surfMetrics.borderColour
                = (m_theme.activeProfile().mode == dreadnought::a11y::ThemeMode::HighContrastZeroMotion) ? 0xFFFFFFFFU
                                                                                                         : 0xFF475569U;
        }
        dreadnought::demo_font::drawRectBorder(dst, m_outWidth, m_outHeight, surf.bounds.x, surf.bounds.y,
            surf.bounds.width, surf.bounds.height, surfMetrics.borderWidthPx, surfMetrics.borderColour);

        dreadnought::transport::ArenaSlice slice { };
        if (dreadnought::wm::SsdRenderer::allocateChromeSlice(chromeArena, surf.bounds.width, surfMetrics, slice)) {
            const size_t needed
                = static_cast<size_t>(surf.bounds.width) * static_cast<size_t>(surfMetrics.titleHeightPx);
            const bool isHc = (m_theme.activeProfile().mode == dreadnought::a11y::ThemeMode::HighContrastZeroMotion);
            const bool cacheHit = (surf.chromePixels.size() >= needed) && (surf.cachedChromeW == surf.bounds.width)
                && (surf.cachedChromeH == surfMetrics.titleHeightPx) && (surf.cachedChromeFocused == surf.focused)
                && (surf.cachedChromeHighContrast == isHc) && (surf.cachedChromeFloating == surf.floating)
                && (surf.cachedChromeSurfaceId == surf.surfaceId);
            if (!cacheHit) {
                if (surf.chromePixels.size() < needed) {
                    surf.chromePixels.resize(needed, 0xFF000000U);
                }
                dreadnought::wm::SsdDecorationTarget decoTarget {
                    surf.bounds.width,
                    surfMetrics.titleHeightPx,
                    surf.focused,
                    slice,
                    std::span<uint32_t>(surf.chromePixels.data(), needed),
                };
                if (m_ssd.renderDecorationSlice(decoTarget, surfMetrics)) {
                    const std::string title = "SURF #" + std::to_string(surf.surfaceId)
                        + (surf.floating ? " [FLOAT]" : " [TILED]") + (surf.focused ? " *" : "");
                    dreadnought::demo_font::drawText(
                        decoTarget.pixels, surf.bounds.width, surfMetrics.titleHeightPx, 10, 7, title, 0xFFFFFFFFU, 2U);
                    surf.cachedChromeW            = surf.bounds.width;
                    surf.cachedChromeH            = surfMetrics.titleHeightPx;
                    surf.cachedChromeFocused      = surf.focused;
                    surf.cachedChromeHighContrast = isHc;
                    surf.cachedChromeFloating     = surf.floating;
                    surf.cachedChromeSurfaceId    = surf.surfaceId;
                }
            }
            if (surf.cachedChromeW == surf.bounds.width) {
                layers[layerCount++] = dreadnought::compositor::SurfaceLayerView {
                    std::span<const uint32_t>(surf.chromePixels.data(), needed),
                    surf.bounds.width,
                    surfMetrics.titleHeightPx,
                    surf.bounds.width,
                    surf.bounds.x,
                    surf.bounds.y,
                    dreadnought::colour::PixelEncodingKind::A8R8G8B8,
                    true,
                };
            }
        }

        const MappedShmSlot& slot = surf.shmSlots[surf.activeSlot];
        if ((layerCount >= dreadnought::compositor::kMaxCompositeLayers) || (slot.ptr == nullptr)
            || (surf.bufWidth == 0U) || (surf.bufHeight == 0U)) {
            return;
        }
        std::atomic_thread_fence(std::memory_order_acquire);
        const uint32_t border = surfMetrics.borderWidthPx;
        const uint32_t innerW = (surf.bounds.width > (border * 2U)) ? (surf.bounds.width - (border * 2U)) : 1U;
        const uint32_t innerH = (surf.bounds.height > (surfMetrics.titleHeightPx + border))
            ? (surf.bounds.height - surfMetrics.titleHeightPx - border)
            : 1U;
        const uint32_t drawW  = std::min(innerW, surf.bufWidth);
        const uint32_t drawH  = std::min(innerH, surf.bufHeight);
        const auto* px        = static_cast<const uint32_t*>(slot.ptr);
        const size_t pxCount  = slot.bytes / sizeof(uint32_t);
        if (pxCount < (static_cast<size_t>(surf.bufStride) * static_cast<size_t>(drawH))) {
            return;
        }
        layers[layerCount++] = dreadnought::compositor::SurfaceLayerView {
            std::span<const uint32_t>(px, pxCount),
            drawW,
            drawH,
            surf.bufStride,
            surf.bounds.x + static_cast<int32_t>(border),
            surf.bounds.y + static_cast<int32_t>(surfMetrics.titleHeightPx),
            dreadnought::colour::PixelEncodingKind::A8R8G8B8,
            true,
        };
    }

    [[nodiscard]] bool replyCode(int fd, uint64_t opcode, uint64_t objectId) noexcept
    {
        dreadnought::proto::DisplayMessageHeader reply { };
        reply.opcode   = opcode;
        reply.objectId = objectId;
        return dreadnought::ipc::sendFrame(fd, reply, std::span<const uint8_t> { });
    }

    [[nodiscard]] bool replyStatus(int fd, uint64_t opcode, uint64_t objectId) noexcept
    {
        dreadnought::calibrator::CalibrationSnapshot calSnap { };
        static_cast<void>(dreadnought::calibrator::lookupOutputTable(m_calMap, 1U, calSnap));
        const dreadnought::ipc::StatusPayload status {
            static_cast<uint32_t>(m_outputs.connectedCount()),
            static_cast<uint32_t>(m_survival.activeCount()),
            (m_wmAuth.sessionState() == dreadnought::wm::WmSessionState::Attached) ? 1U : 0U,
            static_cast<uint32_t>(calSnap.generation),
            m_txQueue.lastCommittedSerial(),
            m_handshake.adoptedVersion(),
        };
        std::array<uint8_t, sizeof(status)> bytes { };
        std::memcpy(bytes.data(), &status, sizeof(status));
        dreadnought::proto::DisplayMessageHeader reply { };
        reply.opcode   = opcode;
        reply.objectId = objectId;
        return dreadnought::ipc::sendFrame(fd, reply, std::span<const uint8_t>(bytes.data(), bytes.size()));
    }

    [[nodiscard]] bool handleQuerySemanticTree(const PeerState& peer, uint64_t opcode) noexcept
    {
        if (!peer.isWm) {
            return replyCode(peer.fd, opcode, 1ULL);
        }
        dreadnought::ipc::SceneSnapshotPayload snap { };
        snap.outputWidthPx    = m_outWidth;
        snap.outputHeightPx   = m_outHeight;
        snap.focusedSurfaceId = m_focusedSurfaceId;
        snap.activeWorkspace  = m_activeWorkspace;
        snap.highContrast
            = (m_theme.activeProfile().mode == dreadnought::a11y::ThemeMode::HighContrastZeroMotion) ? 1U : 0U;
        snap.layoutRevision = m_layoutRevision;
        snap.pendingKeyCode = peer.isWm ? m_pendingKeyCode : 0U;
        if (peer.isWm) {
            m_pendingKeyCode = dreadnought::ipc::WmShortcutKey::kKeyNone;
        }
        size_t count = 0U;
        for (const auto& surf : m_liveSurfaces) {
            if (count >= dreadnought::ipc::kMaxWireSurfaces) {
                break;
            }
            snap.surfaces[count++] = dreadnought::ipc::SurfaceStateWire {
                surf.surfaceId,
                surf.bounds.x,
                surf.bounds.y,
                surf.bounds.width,
                surf.bounds.height,
                surf.workspaceId,
                static_cast<uint8_t>(surf.floating ? 1U : 0U),
                static_cast<uint8_t>(surf.focused ? 1U : 0U),
            };
        }
        snap.surfaceCount = static_cast<uint32_t>(count);
        std::array<uint8_t, sizeof(snap)> bytes { };
        std::memcpy(bytes.data(), &snap, sizeof(snap));
        dreadnought::proto::DisplayMessageHeader reply { };
        reply.opcode   = opcode;
        reply.objectId = 0ULL;
        return dreadnought::ipc::sendFrame(peer.fd, reply, std::span<const uint8_t>(bytes.data(), bytes.size()));
    }

    [[nodiscard]] uint64_t resolveWmBadge(const dreadnought::ipc::PeerCred& cred) noexcept
    {
        if (m_wmBadgeOverride != 0ULL) {
            return m_wmBadgeOverride;
        }
        const uint64_t derived = dreadnought::ipc::makeRoleBadge(cred, dreadnought::ipc::kWmRoleSalt);
        if (m_wmAuth.expectedBadge() == 0ULL) {
            m_wmAuth = dreadnought::wm::WmSessionAuthority { derived };
        }
        return derived;
    }

    [[nodiscard]] uint64_t resolveCalBadge(const dreadnought::ipc::PeerCred& cred) noexcept
    {
        if (m_calBadgeOverride != 0ULL) {
            return m_calBadgeOverride;
        }
        const uint64_t derived = dreadnought::ipc::makeRoleBadge(cred, dreadnought::ipc::kCalRoleSalt);
        if (m_calAuth.calibratorBadge() == 0ULL) {
            m_calAuth = dreadnought::calibrator::CalibrationAuthority { derived };
        }
        return derived;
    }

    [[nodiscard]] bool handleCreateSurface(PeerState& peer, uint64_t opcode) noexcept
    {
        if (peer.isWm || peer.isCalibrator) {
            return replyCode(peer.fd, opcode, 0ULL);
        }
        const uint64_t badge = dreadnought::ipc::makeClientBadge(peer.cred);
        dreadnought::isolation::CapabilityDescriptor desc { };
        if (m_surfaces.createSurface(badge, dreadnought::isolation::kAllRightsMask, desc)
            != dreadnought::isolation::AccessResult::Ok) {
            return replyCode(peer.fd, opcode, 0ULL);
        }
        const uint32_t surfId = desc.slotIndex + 1U;
        const bool leaseOk    = (m_leases.registerBuffer(surfId) == dreadnought::compositor::LeaseResult::Ok);
        const bool negOk      = m_negotiator.registerSurface(surfId, 640U, 480U);
        const int32_t offset  = static_cast<int32_t>((m_liveSurfaces.size() % 4U) * 32U);
        const dreadnought::proto::PixelRect32 initialBounds {
            16 + offset,
            static_cast<int32_t>(kStatusBarHeightPx) + 16 + offset,
            std::min(600U, m_outWidth - 48U),
            std::min(420U, m_outHeight - kStatusBarHeightPx - 48U),
        };
        const dreadnought::supervision::SurvivingSurfaceRecord rec {
            surfId,
            desc,
            surfId,
            surfId,
            initialBounds,
            1ULL,
            1U,
            m_activeWorkspace,
            false,
            true,
        };
        if ((!leaseOk) || (!negOk) || (!m_survival.recordClientSurface(rec))) {
            return replyCode(peer.fd, opcode, 0ULL);
        }
        LiveSurfaceState live { };
        live.surfaceId   = surfId;
        live.peerFd      = peer.fd;
        live.bounds      = initialBounds;
        live.workspaceId = static_cast<uint16_t>(m_activeWorkspace);
        live.focused     = m_liveSurfaces.empty();
        if (live.focused) {
            m_focusedSurfaceId = surfId;
        }
        m_liveSurfaces.push_back(std::move(live));
        peer.isClient = true;
        ++m_layoutRevision;
        m_sceneDirty = true;
        return replyCode(peer.fd, opcode, static_cast<uint64_t>(surfId));
    }

    [[nodiscard]] bool handleDestroySurface(
        const PeerState& peer, const dreadnought::proto::DisplayMessageHeader& req) noexcept
    {
        const uint32_t surfId = static_cast<uint32_t>(req.objectId);
        const uint64_t badge  = dreadnought::ipc::makeClientBadge(peer.cred);
        dreadnought::supervision::SurvivingSurfaceRecord rec { };
        if ((!m_survival.findSurface(surfId, rec)) || (rec.capability.ownerBadge != badge)) {
            return replyCode(peer.fd, req.opcode, 1ULL);
        }
        removeSurfaceById(surfId);
        return replyCode(peer.fd, req.opcode, 0ULL);
    }

    [[nodiscard]] bool handleSubmitFrame(const PeerState& peer, const dreadnought::proto::DisplayMessageHeader& req,
        const std::array<uint8_t, dreadnought::proto::kDisplayMaxInlineBytes>& payload, size_t payloadLen) noexcept
    {
        const uint32_t surfId = static_cast<uint32_t>(req.objectId);
        const uint64_t badge  = dreadnought::ipc::makeClientBadge(peer.cred);
        dreadnought::supervision::SurvivingSurfaceRecord rec { };
        if ((!m_survival.findSurface(surfId, rec)) || (rec.capability.ownerBadge != badge)) {
            return replyCode(peer.fd, req.opcode, 1ULL);
        }

        if (payloadLen == sizeof(dreadnought::ipc::FrameSubmitPayload)) {
            dreadnought::ipc::FrameSubmitPayload frame { };
            std::memcpy(&frame, payload.data(), sizeof(frame));
            if (frame.magic == dreadnought::ipc::kFrameSubmitMagic) {
                return handleStructuredSubmit(peer, req.opcode, surfId, frame);
            }
        }

        if (payloadLen > 0U) {
            const std::string_view shmName(reinterpret_cast<const char*>(payload.data()), payloadLen);
            const int shmFd = dreadnought::ipc::openVerifiedReadOnlyShm(shmName, peer.cred.uid, 64U);
            if (shmFd < 0) {
                return replyCode(peer.fd, req.opcode, 1ULL);
            }
            void* mapped = mmap(nullptr, 64U, PROT_READ, MAP_SHARED, shmFd, 0);
            static_cast<void>(close(shmFd));
            if (mapped == MAP_FAILED) {
                return replyCode(peer.fd, req.opcode, 1ULL);
            }
            static_cast<void>(munmap(mapped, 64U));
        }
        return replyCode(peer.fd, req.opcode, 0ULL);
    }

    [[nodiscard]] bool handleStructuredSubmit(const PeerState& peer, uint64_t opcode, uint32_t surfId,
        const dreadnought::ipc::FrameSubmitPayload& frame) noexcept
    {
        LiveSurfaceState* live = findLiveSurface(surfId);
        if ((live == nullptr) || (frame.widthPx == 0U) || (frame.heightPx == 0U)
            || (frame.widthPx > dreadnought::proto::kMaxDimensionPx)
            || (frame.heightPx > dreadnought::proto::kMaxDimensionPx) || (frame.stridePixels < frame.widthPx)
            || (frame.stridePixels > (dreadnought::proto::kMaxDimensionPx * 2U))) {
            return replyCode(peer.fd, opcode, 1ULL);
        }
        const uint64_t neededBytes
            = static_cast<uint64_t>(frame.stridePixels) * static_cast<uint64_t>(frame.heightPx) * 4ULL;
        if ((neededBytes == 0ULL) || (neededBytes > (64ULL * 1024ULL * 1024ULL))) {
            return replyCode(peer.fd, opcode, 1ULL);
        }
        const size_t mapLen = static_cast<size_t>(neededBytes);
        char safeName[64] { };
        std::memcpy(safeName, frame.shmName, sizeof(safeName));
        safeName[sizeof(safeName) - 1U] = '\0';
        const std::string shmName(safeName);
        if (!dreadnought::ipc::isValidShmName(shmName)) {
            return replyCode(peer.fd, opcode, 1ULL);
        }
        size_t matchedSlot = 2U;
        for (size_t i = 0U; i < live->shmSlots.size(); ++i) {
            if ((live->shmSlots[i].ptr != nullptr) && (live->shmSlots[i].name == shmName)
                && (live->shmSlots[i].bytes == mapLen)) {
                matchedSlot = i;
                break;
            }
        }
        if (matchedSlot == 2U) {
            const size_t replaceSlot
                = (live->shmSlots[live->activeSlot].ptr == nullptr) ? live->activeSlot : (1U - live->activeSlot);
            unmapSlot(live->shmSlots[replaceSlot]);
            const int shmFd = dreadnought::ipc::openVerifiedReadOnlyShm(shmName, peer.cred.uid, mapLen);
            if (shmFd < 0) {
                return replyCode(peer.fd, opcode, 1ULL);
            }
            void* mapped = mmap(nullptr, mapLen, PROT_READ, MAP_SHARED, shmFd, 0);
            static_cast<void>(close(shmFd));
            if (mapped == MAP_FAILED) {
                return replyCode(peer.fd, opcode, 1ULL);
            }
            live->shmSlots[replaceSlot] = MappedShmSlot { shmName, mapped, mapLen };
            matchedSlot                 = replaceSlot;
        }
        live->activeSlot = matchedSlot;
        live->bufWidth   = frame.widthPx;
        live->bufHeight  = frame.heightPx;
        live->bufStride  = frame.stridePixels;
        live->frameSeq   = frame.frameSeq;
        m_sceneDirty     = true;

        dreadnought::calibrator::CalibrationSnapshot calSnap { };
        static_cast<void>(dreadnought::calibrator::lookupOutputTable(m_calMap, 1U, calSnap));
        const dreadnought::wm::SsdChromeMetrics& metrics = m_theme.activeProfile().metrics;
        const uint32_t contentW                          = (live->bounds.width > (metrics.borderWidthPx * 2U))
            ? (live->bounds.width - (metrics.borderWidthPx * 2U))
            : live->bounds.width;
        const uint32_t contentH = (live->bounds.height > (metrics.titleHeightPx + metrics.borderWidthPx))
            ? (live->bounds.height - metrics.titleHeightPx - metrics.borderWidthPx)
            : live->bounds.height;

        const dreadnought::ipc::ConfigureReplyPayload cfg {
            dreadnought::ipc::kConfigureReplyMagic,
            contentW,
            contentH,
            live->focused ? 1U : 0U,
            m_activeWorkspace,
            live->workspaceId,
            (m_wmAuth.sessionState() == dreadnought::wm::WmSessionState::Attached) ? 1U : 0U,
            static_cast<uint32_t>(calSnap.generation),
        };
        std::array<uint8_t, sizeof(cfg)> bytes { };
        std::memcpy(bytes.data(), &cfg, sizeof(cfg));
        dreadnought::proto::DisplayMessageHeader reply { };
        reply.opcode   = opcode;
        reply.objectId = 0ULL;
        return dreadnought::ipc::sendFrame(peer.fd, reply, std::span<const uint8_t>(bytes.data(), bytes.size()));
    }

    [[nodiscard]] bool handleAttachWm(PeerState& peer, uint64_t opcode) noexcept
    {
        if (peer.isClient || peer.isCalibrator) {
            return replyCode(peer.fd, opcode, 1ULL);
        }
        const uint64_t wmBadge = resolveWmBadge(peer.cred);
        const uint64_t nextGen = ++m_wmGenCounter;
        const auto wmCap       = dreadnought::isolation::mintDescriptor(1U, nextGen, wmBadge,
            dreadnought::isolation::kRightRead | dreadnought::isolation::kRightWrite
                | dreadnought::isolation::kRightManage,
            dreadnought::isolation::ObjectKind::WindowManager);
        if (dreadnought::wm::attachWmSession(m_wmAuth, wmBadge, wmCap) != dreadnought::wm::WmAttachResult::Ok) {
            return replyCode(peer.fd, opcode, 1ULL);
        }
        peer.isWm       = true;
        m_wmAttachedGen = nextGen;
        ++m_layoutRevision;
        m_sceneDirty = true;
        return replyCode(peer.fd, opcode, nextGen);
    }

    [[nodiscard]] bool handleAdoptSnapshot(const PeerState& peer, uint64_t opcode) noexcept
    {
        if (!peer.isWm) {
            return replyCode(peer.fd, opcode, 1ULL);
        }
        const uint64_t wmBadge = m_wmAuth.expectedBadge();
        dreadnought::supervision::SessionSnapshot snap { };
        const dreadnought::supervision::SnapshotAuthContext auth {
            wmBadge,
            m_wmAttachedGen,
            m_focusRouter.focusedSurface(),
        };
        const dreadnought::supervision::SnapshotWorldView world { &m_layout, &m_survival };
        if (!dreadnought::supervision::beginSnapshot(m_handshake, m_wmAuth, auth, world, snap)) {
            return replyCode(peer.fd, opcode, 1ULL);
        }
        if (!dreadnought::supervision::commitAdoption(
                m_handshake, m_wmAuth, wmBadge, m_wmAttachedGen, snap.snapshotVersion)) {
            return replyCode(peer.fd, opcode, 1ULL);
        }
        return replyStatus(peer.fd, opcode, snap.snapshotVersion);
    }

    [[nodiscard]] bool handleCommitLayout(const PeerState& peer, const dreadnought::proto::DisplayMessageHeader& req,
        const std::array<uint8_t, dreadnought::proto::kDisplayMaxInlineBytes>& payload, size_t payloadLen) noexcept
    {
        if (!peer.isWm) {
            return replyCode(peer.fd, req.opcode, 1ULL);
        }
        const uint64_t serial = (req.objectId > m_txQueue.lastCommittedSerial())
            ? req.objectId
            : (m_txQueue.lastCommittedSerial() + 1ULL);
        dreadnought::wm::LayoutTransaction tx { };
        if (!m_txQueue.beginTransaction(serial, tx)) {
            return replyCode(peer.fd, req.opcode, 1ULL);
        }
        const uint32_t targetSurface = (m_focusedSurfaceId != 0U) ? m_focusedSurfaceId : 1U;
        if (!dreadnought::wm::LayoutTransactionQueue::appendOp(tx,
                dreadnought::wm::LayoutOp {
                    dreadnought::wm::LayoutOpKind::SetFocus,
                    targetSurface,
                    1U,
                    dreadnought::proto::PixelRect32 { },
                })) {
            return replyCode(peer.fd, req.opcode, 1ULL);
        }
        if (!m_txQueue.commitTransaction(m_wmAuth, m_wmAuth.expectedBadge(), m_wmAttachedGen, tx)) {
            return replyCode(peer.fd, req.opcode, 1ULL);
        }

        if (payloadLen == sizeof(dreadnought::ipc::LayoutUpdatePayload)) {
            dreadnought::ipc::LayoutUpdatePayload update { };
            std::memcpy(&update, payload.data(), sizeof(update));
            if (update.magic == dreadnought::ipc::kLayoutUpdateMagic) {
                applyLayoutUpdate(update);
            }
        }
        return replyCode(peer.fd, req.opcode, 0ULL);
    }

    void applyLayoutUpdate(const dreadnought::ipc::LayoutUpdatePayload& update) noexcept
    {
        if ((update.activeWorkspace >= 1U) && (update.activeWorkspace <= 3U)) {
            m_activeWorkspace = update.activeWorkspace;
        }
        const bool wantHc = (update.highContrast != 0U);
        const bool isHc   = (m_theme.activeProfile().mode == dreadnought::a11y::ThemeMode::HighContrastZeroMotion);
        if (wantHc != isHc) {
            if (wantHc) {
                m_theme.enableHighContrastZeroMotion();
            } else {
                static_cast<void>(m_theme.applyProfile(makeStandardDemoProfile()));
            }
        }
        m_focusedSurfaceId = update.focusedSurfaceId;
        const size_t count = std::min(static_cast<size_t>(update.surfaceCount), dreadnought::ipc::kMaxWireSurfaces);
        for (size_t i = 0U; i < count; ++i) {
            const auto& entry      = update.surfaces[i];
            LiveSurfaceState* live = findLiveSurface(entry.surfaceId);
            if ((live == nullptr) || (entry.width == 0U) || (entry.height == 0U)) {
                continue;
            }
            const uint32_t clampedW = std::min(entry.width, m_outWidth);
            const uint32_t clampedH = std::min(entry.height, m_outHeight);
            live->bounds            = dreadnought::proto::PixelRect32 { entry.x, entry.y, clampedW, clampedH };
            live->workspaceId       = entry.workspaceId;
            live->floating          = (entry.floating != 0U);
            live->focused           = (entry.surfaceId == update.focusedSurfaceId) || (entry.focused != 0U);
            dreadnought::supervision::SurvivingSurfaceRecord rec { };
            if (m_survival.findSurface(entry.surfaceId, rec)) {
                rec.lastLatchedBounds = live->bounds;
                rec.workspaceId       = entry.workspaceId;
                static_cast<void>(m_survival.recordClientSurface(rec));
            }
        }
        if (update.closeSurfaceId != 0U) {
            removeSurfaceById(update.closeSurfaceId);
        }
        ++m_layoutRevision;
        m_sceneDirty = true;
    }

    [[nodiscard]] bool handleLoadCalibration(PeerState& peer, const dreadnought::proto::DisplayMessageHeader& req,
        const std::array<uint8_t, dreadnought::proto::kDisplayMaxInlineBytes>& payload, size_t payloadLen) noexcept
    {
        if (peer.isClient || peer.isWm) {
            return replyCode(peer.fd, req.opcode, 0ULL);
        }
        const uint64_t calBadge = resolveCalBadge(peer.cred);
        const uint32_t outId    = (req.objectId == 0ULL) ? 1U : static_cast<uint32_t>(req.objectId);
        const auto calCap       = dreadnought::isolation::mintDescriptor(2U, 1ULL, calBadge,
            dreadnought::isolation::kRightRead | dreadnought::isolation::kRightWrite
                | dreadnought::isolation::kRightManage,
            dreadnought::isolation::ObjectKind::Calibrator);
        const dreadnought::calibrator::CalibratorCredentials creds { calBadge, calCap };
        const uint8_t preset                          = (payloadLen >= 1U) ? payload[0] : 8U;
        const dreadnought::colour::CalibrationLut lut = buildCalibrationLut(preset);
        if (!dreadnought::calibrator::bindOutputTable(m_calMap, outId, m_calAuth, creds, lut)) {
            return replyCode(peer.fd, req.opcode, 0ULL);
        }
        peer.isCalibrator = true;
        static_cast<void>(m_calGuard.pinCommittedOutput(m_calMap, outId));
        m_sceneDirty = true;
        dreadnought::calibrator::CalibrationSnapshot snap { };
        static_cast<void>(dreadnought::calibrator::lookupOutputTable(m_calMap, outId, snap));
        return replyCode(peer.fd, req.opcode, snap.generation);
    }

    uint64_t m_wmBadgeOverride { 0ULL };
    uint64_t m_calBadgeOverride { 0ULL };
    uint32_t m_outWidth { 1920U };
    uint32_t m_outHeight { 1080U };
    uint64_t m_wmGenCounter { 0ULL };
    uint64_t m_wmAttachedGen { 0ULL };
    uint32_t m_activeWorkspace { 1U };
    uint32_t m_focusedSurfaceId { 0U };
    uint32_t m_pendingKeyCode { 0U };
    uint32_t m_layoutRevision { 1U };
    uint32_t m_calPresetIndex { 0U };
    uint32_t m_backBufferId { 2U };
    uint64_t m_frameSeq { 1ULL };
    bool m_sceneDirty { true };
    std::vector<uint32_t> m_frontBuffer { };
    std::vector<uint32_t> m_backBuffer { };
    std::vector<dreadnought::proto::PixelRect32> m_dirtyTiles { };
    std::vector<LiveSurfaceState> m_liveSurfaces { };
    dreadnought::compositor::BackbufferCompositor m_compositor { };
    dreadnought::wm::SsdRenderer m_ssd { };
    dreadnought::driver::OutputRegistry m_outputs { };
    dreadnought::isolation::SurfaceRegistry m_surfaces { };
    dreadnought::isolation::InputFocusRouter m_focusRouter { };
    dreadnought::compositor::SwapchainLeaseTable m_leases { };
    dreadnought::wm::OutputLayoutGraph m_layout { };
    dreadnought::wm::ConfigureNegotiator m_negotiator { };
    dreadnought::wm::WmSessionAuthority m_wmAuth { };
    dreadnought::wm::LayoutTransactionQueue m_txQueue { };
    dreadnought::calibrator::CalibrationAuthority m_calAuth { };
    dreadnought::calibrator::OutputCalibrationMap m_calMap { };
    dreadnought::supervision::CalibrationRetentionGuard m_calGuard { };
    dreadnought::supervision::SessionSurvivalTable m_survival { };
    dreadnought::supervision::OrphanTransactionCleaner m_cleaner { };
    dreadnought::supervision::WmSnapshotHandshake m_handshake { };
    dreadnought::a11y::AccessibleTheme m_theme { };
};

bool parseU64(std::string_view text, uint64_t& outVal) noexcept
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

#ifdef DREADNOUGHT_HAS_SDL2
[[nodiscard]] uint32_t translateSdlKey(SDL_Keycode sym, uint16_t mod) noexcept
{
    const bool shift = (mod & KMOD_SHIFT) != 0;
    switch (sym) {
    case SDLK_TAB:
        return shift ? dreadnought::ipc::WmShortcutKey::kKeyFocusPrev : dreadnought::ipc::WmShortcutKey::kKeyFocusNext;
    case SDLK_j:
        return dreadnought::ipc::WmShortcutKey::kKeyFocusNext;
    case SDLK_k:
        return dreadnought::ipc::WmShortcutKey::kKeyFocusPrev;
    case SDLK_1:
        return dreadnought::ipc::WmShortcutKey::kKeyWorkspace1;
    case SDLK_2:
        return dreadnought::ipc::WmShortcutKey::kKeyWorkspace2;
    case SDLK_3:
        return dreadnought::ipc::WmShortcutKey::kKeyWorkspace3;
    case SDLK_f:
        return dreadnought::ipc::WmShortcutKey::kKeyToggleFloat;
    case SDLK_s:
        return dreadnought::ipc::WmShortcutKey::kKeyCycleSplitAxis;
    case SDLK_h:
        return dreadnought::ipc::WmShortcutKey::kKeyToggleHighContrast;
    case SDLK_c:
        return dreadnought::ipc::WmShortcutKey::kKeyCycleCalibration;
    case SDLK_q:
        return dreadnought::ipc::WmShortcutKey::kKeyCloseFocused;
    case SDLK_LEFT:
        return dreadnought::ipc::WmShortcutKey::kKeyMoveLeft;
    case SDLK_RIGHT:
        return dreadnought::ipc::WmShortcutKey::kKeyMoveRight;
    case SDLK_UP:
        return dreadnought::ipc::WmShortcutKey::kKeyMoveUp;
    case SDLK_DOWN:
        return dreadnought::ipc::WmShortcutKey::kKeyMoveDown;
    case SDLK_EQUALS:
    case SDLK_PLUS:
        return dreadnought::ipc::WmShortcutKey::kKeyResizeGrow;
    case SDLK_MINUS:
        return dreadnought::ipc::WmShortcutKey::kKeyResizeShrink;
    default:
        return dreadnought::ipc::WmShortcutKey::kKeyNone;
    }
}

void pollSdlEvents(DisplayServer& server) noexcept
{
    SDL_Event ev { };
    while (SDL_PollEvent(&ev) != 0) {
        if (ev.type == SDL_QUIT) {
            g_stopRequested = 1;
            continue;
        }
        if (ev.type == SDL_KEYDOWN) {
            if (ev.key.keysym.sym == SDLK_ESCAPE) {
                g_stopRequested = 1;
                continue;
            }
            const uint32_t code = translateSdlKey(ev.key.keysym.sym, ev.key.keysym.mod);
            if (code != dreadnought::ipc::WmShortcutKey::kKeyNone) {
                server.enqueueShortcut(code);
            }
        } else if ((ev.type == SDL_MOUSEBUTTONDOWN) && (ev.button.button == SDL_BUTTON_LEFT)) {
            const uint32_t code = server.hitTestSurfaceAction(ev.button.x, ev.button.y);
            if (code != dreadnought::ipc::WmShortcutKey::kKeyNone) {
                server.enqueueShortcut(code);
            }
        }
    }
}
#endif

void writeFrontBufferPpm(DisplayServer& server, const std::string& path)
{
    if (server.isSceneDirty() && (!server.renderCompositeFrame())) {
        return;
    }
    const uint32_t w   = server.outputWidth();
    const uint32_t h   = server.outputHeight();
    const uint32_t* px = server.frontPixels();
    const size_t total = static_cast<size_t>(w) * static_cast<size_t>(h);
    std::string tmp    = path + ".tmp";
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        return;
    }
    out << "P6\n" << w << ' ' << h << "\n255\n";
    std::vector<uint8_t> rgb(total * 3U);
    for (size_t i = 0U; i < total; ++i) {
        const uint32_t p = px[i];
        rgb[i * 3U]      = static_cast<uint8_t>((p >> 16U) & 0xFFU);
        rgb[i * 3U + 1U] = static_cast<uint8_t>((p >> 8U) & 0xFFU);
        rgb[i * 3U + 2U] = static_cast<uint8_t>(p & 0xFFU);
    }
    out.write(reinterpret_cast<const char*>(rgb.data()), static_cast<std::streamsize>(rgb.size()));
    out.close();
    static_cast<void>(std::rename(tmp.c_str(), path.c_str()));
}

} // namespace

int main(int argc, char** argv)
{
    std::string socketPath { };
    std::string capturePath { };
    uint64_t wmBadge  = 0ULL;
    uint64_t calBadge = 0ULL;
    uint64_t width    = 0ULL;
    uint64_t height   = 0ULL;
    bool windowMode   = false;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if ((arg == "--help") || (arg == "-h")) {
            std::cout << "Usage: dreadnought-display --socket <path> [--wm-badge <id>] [--cal-badge <id>] [--window] "
                         "[--width <px>] [--height <px>] [--capture-file <path.ppm>]\n";
            return 0;
        }
        if ((arg == "--socket") && ((i + 1) < argc)) {
            socketPath = argv[++i];
        } else if ((arg == "--capture-file") && ((i + 1) < argc)) {
            capturePath = argv[++i];
        } else if ((arg == "--wm-badge") && ((i + 1) < argc) && parseU64(argv[i + 1], wmBadge)) {
            ++i;
        } else if ((arg == "--cal-badge") && ((i + 1) < argc) && parseU64(argv[i + 1], calBadge)) {
            ++i;
        } else if (arg == "--window") {
            windowMode = true;
        } else if ((arg == "--width") && ((i + 1) < argc) && parseU64(argv[i + 1], width)) {
            ++i;
        } else if ((arg == "--height") && ((i + 1) < argc) && parseU64(argv[i + 1], height)) {
            ++i;
        } else {
            std::cerr << "[ERROR] dreadnought-display: invalid argument\n";
            return 2;
        }
    }
    if (socketPath.empty()) {
        std::cerr << "[ERROR] dreadnought-display: --socket is required\n";
        return 2;
    }

    const uint32_t outW
        = (width >= 320ULL && width <= 3840ULL) ? static_cast<uint32_t>(width) : (windowMode ? 1280U : 1920U);
    const uint32_t outH
        = (height >= 240ULL && height <= 2160ULL) ? static_cast<uint32_t>(height) : (windowMode ? 720U : 1080U);

#ifdef DREADNOUGHT_HAS_SDL2
    SDL_Window* sdlWindow     = nullptr;
    SDL_Renderer* sdlRenderer = nullptr;
    SDL_Texture* sdlTexture   = nullptr;
    if (windowMode) {
        if (SDL_Init(SDL_INIT_VIDEO) != 0) {
            std::cerr << "[ERROR] dreadnought-display: SDL_Init failed: " << SDL_GetError() << '\n';
            return 5;
        }
        sdlWindow = SDL_CreateWindow("Dreadnought Ring-3 Display Server", SDL_WINDOWPOS_CENTERED,
            SDL_WINDOWPOS_CENTERED, static_cast<int>(outW), static_cast<int>(outH), SDL_WINDOW_SHOWN);
        if (sdlWindow != nullptr) {
            sdlRenderer = SDL_CreateRenderer(sdlWindow, -1, SDL_RENDERER_ACCELERATED);
            if (sdlRenderer == nullptr) {
                sdlRenderer = SDL_CreateRenderer(sdlWindow, -1, SDL_RENDERER_SOFTWARE);
            }
        }
        if (sdlRenderer != nullptr) {
            sdlTexture = SDL_CreateTexture(sdlRenderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
                static_cast<int>(outW), static_cast<int>(outH));
        }
        if (sdlTexture == nullptr) {
            std::cerr << "[ERROR] dreadnought-display: failed to create SDL2 presentation surface\n";
            if (sdlRenderer != nullptr) {
                SDL_DestroyRenderer(sdlRenderer);
            }
            if (sdlWindow != nullptr) {
                SDL_DestroyWindow(sdlWindow);
            }
            SDL_Quit();
            return 5;
        }
    }
#else
    if (windowMode) {
        std::cerr << "[ERROR] dreadnought-display: built without SDL2 window support\n";
        return 5;
    }
#endif

    static_cast<void>(std::signal(SIGINT, handleStopSignal));
    static_cast<void>(std::signal(SIGTERM, handleStopSignal));
    static_cast<void>(std::signal(SIGUSR1, handleCaptureSignal));

    const int listenFd = dreadnought::ipc::listenUnixSocket(socketPath);
    if (listenFd < 0) {
        std::cerr << "[ERROR] dreadnought-display: failed to listen on " << socketPath << '\n';
        return 5;
    }

    DisplayServer server(wmBadge, calBadge, outW, outH);
    std::vector<PeerState> peers { };
    bool shutdownRequested      = false;
    constexpr auto kFramePeriod = std::chrono::microseconds(16667);
    auto nextPresent            = std::chrono::steady_clock::now() + kFramePeriod;

    while ((g_stopRequested == 0) && (!shutdownRequested)) {
#ifdef DREADNOUGHT_HAS_SDL2
        if (windowMode) {
            pollSdlEvents(server);
            if (g_stopRequested != 0) {
                break;
            }
        }
#endif
        std::vector<pollfd> fds { };
        fds.push_back(pollfd { listenFd, POLLIN, 0 });
        for (const auto& peer : peers) {
            fds.push_back(pollfd { peer.fd, POLLIN, 0 });
        }
        int pollTimeoutMs = 100;
        if (windowMode) {
            const auto rem = nextPresent - std::chrono::steady_clock::now();
            const auto ms  = std::chrono::duration_cast<std::chrono::milliseconds>(rem).count();
            pollTimeoutMs  = (ms > 0) ? static_cast<int>(std::min<int64_t>(ms, 8)) : 0;
        }
        const int ready = poll(fds.data(), static_cast<nfds_t>(fds.size()), pollTimeoutMs);
        if (ready > 0) {
            if ((fds[0].revents & POLLIN) != 0) {
                const int clientFd = accept4(listenFd, nullptr, nullptr, SOCK_CLOEXEC);
                if (clientFd >= 0) {
                    const auto cred          = dreadnought::ipc::readPeerCred(clientFd);
                    const bool sameUid       = cred.valid && (cred.uid == static_cast<uint32_t>(getuid()));
                    const bool underCapacity = (peers.size() < kMaxLivePeers);
                    if (sameUid && underCapacity) {
                        dreadnought::ipc::configurePeerTimeouts(clientFd, 50U);
                        peers.push_back(PeerState { clientFd, cred, false, false, false });
                    } else {
                        static_cast<void>(close(clientFd));
                    }
                }
            }
            for (size_t i = peers.size(); i > 0U; --i) {
                const size_t idx = i - 1U;
                if ((fds[idx + 1U].revents & (POLLIN | POLLHUP | POLLERR)) == 0) {
                    continue;
                }
                dreadnought::proto::DisplayMessageHeader req { };
                std::array<uint8_t, dreadnought::proto::kDisplayMaxInlineBytes> payload { };
                size_t payloadLen = 0U;
                const bool got    = dreadnought::ipc::recvFrame(peers[idx].fd, req, payload, payloadLen);
                if ((!got) || (!server.handleMessage(peers[idx], req, payload, payloadLen, shutdownRequested))) {
                    server.handlePeerDisconnect(peers[idx]);
                    static_cast<void>(close(peers[idx].fd));
                    peers.erase(peers.begin() + static_cast<std::ptrdiff_t>(idx));
                }
            }
        }
        if ((g_captureRequested != 0) && (!capturePath.empty())) {
            g_captureRequested = 0;
            writeFrontBufferPpm(server, capturePath);
        }
#ifdef DREADNOUGHT_HAS_SDL2
        if (windowMode) {
            const auto now = std::chrono::steady_clock::now();
            if (now >= nextPresent) {
                nextPresent += kFramePeriod;
                if ((now - nextPresent) > std::chrono::milliseconds(33)) {
                    nextPresent = now + kFramePeriod;
                }
                if (server.isSceneDirty() && server.renderCompositeFrame()) {
                    static_cast<void>(SDL_UpdateTexture(sdlTexture, nullptr, server.frontPixels(),
                        static_cast<int>(server.outputWidth() * sizeof(uint32_t))));
                    static_cast<void>(SDL_RenderClear(sdlRenderer));
                    static_cast<void>(SDL_RenderCopy(sdlRenderer, sdlTexture, nullptr, nullptr));
                    SDL_RenderPresent(sdlRenderer);
                }
            }
        }
#endif
    }

    for (const auto& peer : peers) {
        static_cast<void>(close(peer.fd));
    }
    static_cast<void>(close(listenFd));
    static_cast<void>(unlink(socketPath.c_str()));
#ifdef DREADNOUGHT_HAS_SDL2
    if (windowMode) {
        SDL_DestroyTexture(sdlTexture);
        SDL_DestroyRenderer(sdlRenderer);
        SDL_DestroyWindow(sdlWindow);
        SDL_Quit();
    }
#endif
    return 0;
}
