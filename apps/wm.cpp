#include "dreadnought/a11y/KeyboardNavigator.hpp"
#include "dreadnought/proto/Bindings.hpp"
#include "dreadnought/wm/HybridWorkspaceTree.hpp"
#include "dreadnought/wm/MonitorWorkspaceMap.hpp"
#include "dreadnought_ipc.hpp"

#include <algorithm>
#include <array>
#include <csignal>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <span>
#include <string>
#include <string_view>
#include <unistd.h>
#include <unordered_map>
#include <vector>

namespace {

constexpr uint32_t kStatusBarHeightPx = 32U;
constexpr uint32_t kWorkspaceCount    = 3U;

volatile sig_atomic_t g_stopRequested = 0;

void handleStopSignal(int) noexcept
{
    g_stopRequested = 1;
}

class LiveWmController final {
public:
    LiveWmController() noexcept
    {
        static_cast<void>(m_workspaces.bindMonitor(1U, 1U));
    }

    [[nodiscard]] bool syncAndMaybeBuildUpdate(const dreadnought::ipc::SceneSnapshotPayload& snap,
        dreadnought::ipc::LayoutUpdatePayload& outUpdate, bool& outChanged)
    {
        outChanged = false;
        if ((!m_firstSync) && (snap.layoutRevision == m_lastLayoutRevision)
            && (snap.pendingKeyCode == dreadnought::ipc::WmShortcutKey::kKeyNone)) {
            return true;
        }
        m_lastLayoutRevision = snap.layoutRevision;
        const auto area      = usableArea(snap.outputWidthPx, snap.outputHeightPx);
        const size_t cnt     = std::min(static_cast<size_t>(snap.surfaceCount), dreadnought::ipc::kMaxWireSurfaces);

        std::array<uint32_t, dreadnought::ipc::kMaxWireSurfaces> liveIds { };
        size_t liveCount = 0U;
        for (size_t i = 0U; i < cnt; ++i) {
            const auto& entry    = snap.surfaces[i];
            liveIds[liveCount++] = entry.surfaceId;
            if (!m_surfaceWs.contains(entry.surfaceId)) {
                const uint32_t targetWs      = ((entry.workspaceId >= 1U) && (entry.workspaceId <= kWorkspaceCount))
                    ? entry.workspaceId
                    : m_workspaces.activeWorkspaceFor(1U);
                m_surfaceWs[entry.surfaceId] = targetWs;
                if (entry.floating != 0U) {
                    static_cast<void>(m_trees[targetWs - 1U].floatingLayer().insertFloating(entry.surfaceId,
                        dreadnought::proto::PixelRect32 { entry.x, entry.y, entry.width, entry.height }));
                } else {
                    const auto& tree = m_trees[targetWs - 1U];
                    const auto axis  = (tree.tiledCount() == 0U) ? rootSplitAxis() : subSplitAxis();
                    static_cast<void>(m_trees[targetWs - 1U].insertTiled(entry.surfaceId, axis, m_splitRatio));
                }
                if (m_focusedId == 0U) {
                    m_focusedId = entry.surfaceId;
                }
                outChanged = true;
            }
        }

        for (auto it = m_surfaceWs.begin(); it != m_surfaceWs.end();) {
            bool found = false;
            for (size_t i = 0U; i < liveCount; ++i) {
                if (liveIds[i] == it->first) {
                    found = true;
                    break;
                }
            }
            if (!found) {
                const uint32_t ws = it->second;
                removeFromTree(ws, it->first);
                if (m_focusedId == it->first) {
                    m_focusedId = 0U;
                }
                it         = m_surfaceWs.erase(it);
                outChanged = true;
            } else {
                ++it;
            }
        }

        if (m_firstSync) {
            m_highContrast = (snap.highContrast != 0U);
            static_cast<void>(m_workspaces.switchMonitorWorkspace(1U,
                (snap.activeWorkspace >= 1U && snap.activeWorkspace <= kWorkspaceCount) ? snap.activeWorkspace : 1U));
            m_firstSync = false;
            outChanged  = true;
        }

        uint32_t closeSurfaceId = 0U;
        if (snap.pendingKeyCode != dreadnought::ipc::WmShortcutKey::kKeyNone) {
            handleShortcut(snap.pendingKeyCode, area, closeSurfaceId);
            outChanged = true;
        }

        ensureValidFocus();
        if (!outChanged) {
            return true;
        }

        const uint32_t activeWs = m_workspaces.activeWorkspaceFor(1U);
        for (uint32_t ws = 1U; ws <= kWorkspaceCount; ++ws) {
            static_cast<void>(m_trees[ws - 1U].computeLayout(area));
        }

        outUpdate                  = dreadnought::ipc::LayoutUpdatePayload { };
        outUpdate.magic            = dreadnought::ipc::kLayoutUpdateMagic;
        outUpdate.focusedSurfaceId = m_focusedId;
        outUpdate.activeWorkspace  = activeWs;
        outUpdate.highContrast     = m_highContrast ? 1U : 0U;
        outUpdate.closeSurfaceId   = closeSurfaceId;

        size_t outCount = 0U;
        for (uint32_t ws = 1U; ws <= kWorkspaceCount; ++ws) {
            auto& tree = m_trees[ws - 1U];
            for (size_t i = 0U; i < tree.tiledCount(); ++i) {
                if (outCount >= dreadnought::ipc::kMaxWireSurfaces) {
                    break;
                }
                dreadnought::wm::TileNode node { };
                if (tree.tiledNodeAt(i, node)) {
                    outUpdate.surfaces[outCount++] = dreadnought::ipc::SurfaceStateWire {
                        node.surfaceId,
                        node.bounds.x,
                        node.bounds.y,
                        node.bounds.width,
                        node.bounds.height,
                        static_cast<uint16_t>(ws),
                        0U,
                        static_cast<uint8_t>((node.surfaceId == m_focusedId) ? 1U : 0U),
                    };
                }
            }
            for (size_t i = 0U; i < tree.floatingLayer().count(); ++i) {
                if (outCount >= dreadnought::ipc::kMaxWireSurfaces) {
                    break;
                }
                dreadnought::wm::FloatingEntry fl { };
                if (tree.floatingLayer().entryAt(i, fl)) {
                    outUpdate.surfaces[outCount++] = dreadnought::ipc::SurfaceStateWire {
                        fl.surfaceId,
                        fl.bounds.x,
                        fl.bounds.y,
                        fl.bounds.width,
                        fl.bounds.height,
                        static_cast<uint16_t>(ws),
                        1U,
                        static_cast<uint8_t>((fl.surfaceId == m_focusedId) ? 1U : 0U),
                    };
                }
            }
        }
        outUpdate.surfaceCount = static_cast<uint32_t>(outCount);
        return true;
    }

private:
    [[nodiscard]] static dreadnought::proto::PixelRect32 usableArea(uint32_t outW, uint32_t outH) noexcept
    {
        const uint32_t pad = 8U;
        const uint32_t w   = (outW > (pad * 2U)) ? (outW - (pad * 2U)) : outW;
        const uint32_t h = (outH > (kStatusBarHeightPx + (pad * 2U))) ? (outH - kStatusBarHeightPx - (pad * 2U)) : outH;
        return dreadnought::proto::PixelRect32 {
            static_cast<int32_t>(pad),
            static_cast<int32_t>(kStatusBarHeightPx + pad),
            w,
            h,
        };
    }

    void removeFromTree(uint32_t ws, uint32_t surfaceId) noexcept
    {
        if ((ws < 1U) || (ws > kWorkspaceCount)) {
            return;
        }
        static_cast<void>(m_trees[ws - 1U].removeTiled(surfaceId));
        static_cast<void>(m_trees[ws - 1U].floatingLayer().removeFloating(surfaceId));
    }

    [[nodiscard]] std::vector<uint32_t> surfacesOnWorkspace(uint32_t ws) const
    {
        std::vector<uint32_t> ids { };
        if ((ws < 1U) || (ws > kWorkspaceCount)) {
            return ids;
        }
        const auto& tree = m_trees[ws - 1U];
        for (size_t i = 0U; i < tree.tiledCount(); ++i) {
            dreadnought::wm::TileNode node { };
            if (tree.tiledNodeAt(i, node)) {
                ids.push_back(node.surfaceId);
            }
        }
        for (size_t i = 0U; i < tree.floatingLayer().count(); ++i) {
            dreadnought::wm::FloatingEntry fl { };
            if (tree.floatingLayer().entryAt(i, fl)) {
                ids.push_back(fl.surfaceId);
            }
        }
        return ids;
    }

    void ensureValidFocus()
    {
        const auto ids = surfacesOnWorkspace(m_workspaces.activeWorkspaceFor(1U));
        if (ids.empty()) {
            m_focusedId = 0U;
            return;
        }
        if (std::find(ids.begin(), ids.end(), m_focusedId) == ids.end()) {
            m_focusedId = ids.front();
        }
    }

    void cycleFocus(bool forward)
    {
        const auto ids = surfacesOnWorkspace(m_workspaces.activeWorkspaceFor(1U));
        if (ids.empty()) {
            m_focusedId = 0U;
            return;
        }
        const auto it = std::find(ids.begin(), ids.end(), m_focusedId);
        if (it == ids.end()) {
            m_focusedId = ids.front();
            return;
        }
        const size_t idx  = static_cast<size_t>(std::distance(ids.begin(), it));
        const size_t next = forward ? ((idx + 1U) % ids.size()) : ((idx + ids.size() - 1U) % ids.size());
        m_focusedId       = ids[next];
        static_cast<void>(m_trees[m_workspaces.activeWorkspaceFor(1U) - 1U].floatingLayer().raiseToFront(m_focusedId));
    }

    void toggleFloatFocused(const dreadnought::proto::PixelRect32& area) noexcept
    {
        const uint32_t ws = m_workspaces.activeWorkspaceFor(1U);
        if (m_focusedId == 0U) {
            return;
        }
        auto& tree = m_trees[ws - 1U];
        if (tree.floatingLayer().removeFloating(m_focusedId)) {
            const auto axis = (tree.tiledCount() == 0U) ? rootSplitAxis() : subSplitAxis();
            static_cast<void>(tree.insertTiled(m_focusedId, axis, m_splitRatio));
            return;
        }
        if (tree.removeTiled(m_focusedId)) {
            const uint32_t fw = std::min(560U, area.width);
            const uint32_t fh = std::min(360U, area.height);
            const dreadnought::proto::PixelRect32 centered {
                area.x + static_cast<int32_t>((area.width - fw) / 2U),
                area.y + static_cast<int32_t>((area.height - fh) / 2U),
                fw,
                fh,
            };
            static_cast<void>(tree.floatingLayer().insertFloating(m_focusedId, centered));
        }
    }

    [[nodiscard]] dreadnought::wm::SplitAxis rootSplitAxis() const noexcept
    {
        return ((m_layoutMode == 0U) || (m_layoutMode == 2U)) ? dreadnought::wm::SplitAxis::Vertical
                                                              : dreadnought::wm::SplitAxis::Horizontal;
    }

    [[nodiscard]] dreadnought::wm::SplitAxis subSplitAxis() const noexcept
    {
        return ((m_layoutMode == 1U) || (m_layoutMode == 2U)) ? dreadnought::wm::SplitAxis::Vertical
                                                              : dreadnought::wm::SplitAxis::Horizontal;
    }

    void rebuildActiveTiledTree() noexcept
    {
        const uint32_t ws = m_workspaces.activeWorkspaceFor(1U);
        if ((ws < 1U) || (ws > kWorkspaceCount)) {
            return;
        }
        auto& tree = m_trees[ws - 1U];
        std::array<uint32_t, dreadnought::wm::kMaxTiledSurfaces> ids { };
        size_t count = 0U;
        for (size_t i = 0U; i < tree.tiledCount(); ++i) {
            dreadnought::wm::TileNode node { };
            if (tree.tiledNodeAt(i, node) && (count < ids.size())) {
                ids[count++] = node.surfaceId;
            }
        }
        for (size_t i = 0U; i < count; ++i) {
            static_cast<void>(tree.removeTiled(ids[i]));
        }
        const auto rootAxis = rootSplitAxis();
        const auto subAxis  = subSplitAxis();
        for (size_t i = 0U; i < count; ++i) {
            static_cast<void>(tree.insertTiled(ids[i], (i == 0U) ? rootAxis : subAxis, m_splitRatio));
        }
    }

    void moveOrResizeFocused(
        int32_t dx, int32_t dy, int32_t dw, int32_t dh, const dreadnought::proto::PixelRect32& area) noexcept
    {
        const uint32_t ws = m_workspaces.activeWorkspaceFor(1U);
        if (m_focusedId == 0U) {
            return;
        }
        auto& floating = m_trees[ws - 1U].floatingLayer();
        for (size_t i = 0U; i < floating.count(); ++i) {
            dreadnought::wm::FloatingEntry fl { };
            if (floating.entryAt(i, fl) && (fl.surfaceId == m_focusedId)) {
                auto next = fl.bounds;
                if ((dx != 0) || (dy != 0)) {
                    next = dreadnought::a11y::KeyboardNavigator::applyClampedMove(next, dx, dy, area);
                }
                if ((dw != 0) || (dh != 0)) {
                    next = dreadnought::a11y::KeyboardNavigator::applyClampedResize(next, dw, dh, area);
                }
                static_cast<void>(floating.insertFloating(m_focusedId, next));
                return;
            }
        }
        const uint32_t prevRatio = m_splitRatio;
        if (dw > 0) {
            m_splitRatio = std::min(800U, m_splitRatio + 50U);
        } else if (dw < 0) {
            m_splitRatio = std::max(200U, m_splitRatio - 50U);
        }
        if (m_splitRatio != prevRatio) {
            rebuildActiveTiledTree();
        }
    }

    void handleShortcut(uint32_t code, const dreadnought::proto::PixelRect32& area, uint32_t& outCloseId)
    {
        namespace Key = dreadnought::ipc::WmShortcutKey;
        if (code >= Key::kKeyCloseSurfaceBase) {
            outCloseId = code - Key::kKeyCloseSurfaceBase;
            return;
        }
        if (code >= Key::kKeyFocusSurfaceBase) {
            const uint32_t target = code - Key::kKeyFocusSurfaceBase;
            if (m_surfaceWs.contains(target)) {
                m_focusedId = target;
                static_cast<void>(m_workspaces.switchMonitorWorkspace(1U, m_surfaceWs[target]));
                static_cast<void>(m_trees[m_surfaceWs[target] - 1U].floatingLayer().raiseToFront(m_focusedId));
            }
            return;
        }
        switch (code) {
        case Key::kKeyFocusNext:
            cycleFocus(true);
            break;
        case Key::kKeyFocusPrev:
            cycleFocus(false);
            break;
        case Key::kKeyWorkspace1:
            static_cast<void>(m_workspaces.switchMonitorWorkspace(1U, 1U));
            break;
        case Key::kKeyWorkspace2:
            static_cast<void>(m_workspaces.switchMonitorWorkspace(1U, 2U));
            break;
        case Key::kKeyWorkspace3:
            static_cast<void>(m_workspaces.switchMonitorWorkspace(1U, 3U));
            break;
        case Key::kKeyToggleFloat:
            toggleFloatFocused(area);
            break;
        case Key::kKeyToggleHighContrast:
            m_highContrast = !m_highContrast;
            break;
        case Key::kKeyCycleSplitAxis:
            m_layoutMode = (m_layoutMode + 1U) % 4U;
            rebuildActiveTiledTree();
            break;
        case Key::kKeyCloseFocused:
            outCloseId = m_focusedId;
            break;
        case Key::kKeyMoveLeft:
            moveOrResizeFocused(-24, 0, 0, 0, area);
            break;
        case Key::kKeyMoveRight:
            moveOrResizeFocused(24, 0, 0, 0, area);
            break;
        case Key::kKeyMoveUp:
            moveOrResizeFocused(0, -24, 0, 0, area);
            break;
        case Key::kKeyMoveDown:
            moveOrResizeFocused(0, 24, 0, 0, area);
            break;
        case Key::kKeyResizeGrow:
            moveOrResizeFocused(0, 0, 32, 24, area);
            break;
        case Key::kKeyResizeShrink:
            moveOrResizeFocused(0, 0, -32, -24, area);
            break;
        default:
            break;
        }
    }

    dreadnought::wm::MonitorWorkspaceMap m_workspaces { };
    std::array<dreadnought::wm::HybridWorkspaceTree, kWorkspaceCount> m_trees { };
    std::unordered_map<uint32_t, uint32_t> m_surfaceWs { };
    uint32_t m_layoutMode { 0U };
    uint32_t m_splitRatio { 500U };
    uint32_t m_focusedId { 0U };
    uint32_t m_lastLayoutRevision { 0U };
    bool m_highContrast { false };
    bool m_firstSync { true };
};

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

    uint64_t txSerial = resp.objectId;
    req               = dreadnought::proto::DisplayMessageHeader { };
    req.opcode        = static_cast<uint64_t>(dreadnought::proto::DisplayOp::CommitLayoutTransaction);
    req.objectId      = txSerial;
    if ((!dreadnought::ipc::sendFrame(fd, req, std::span<const uint8_t> { }))
        || (!dreadnought::ipc::recvFrame(fd, resp, rxBuf, rxLen))) {
        std::cerr << "[ERROR] dreadnought-wm: CommitLayoutTransaction failed\n";
        static_cast<void>(close(fd));
        return 5;
    }

    LiveWmController controller { };
    while (g_stopRequested == 0) {
        req        = dreadnought::proto::DisplayMessageHeader { };
        req.opcode = static_cast<uint64_t>(dreadnought::proto::DisplayOp::QuerySemanticTree);
        if ((!dreadnought::ipc::sendFrame(fd, req, std::span<const uint8_t> { }))
            || (!dreadnought::ipc::recvFrame(fd, resp, rxBuf, rxLen))) {
            break;
        }
        if (rxLen == sizeof(dreadnought::ipc::SceneSnapshotPayload)) {
            dreadnought::ipc::SceneSnapshotPayload snap { };
            std::memcpy(&snap, rxBuf.data(), sizeof(snap));
            dreadnought::ipc::LayoutUpdatePayload update { };
            bool changed = false;
            if (controller.syncAndMaybeBuildUpdate(snap, update, changed) && changed) {
                ++txSerial;
                std::array<uint8_t, sizeof(update)> txBytes { };
                std::memcpy(txBytes.data(), &update, sizeof(update));
                req          = dreadnought::proto::DisplayMessageHeader { };
                req.opcode   = static_cast<uint64_t>(dreadnought::proto::DisplayOp::CommitLayoutTransaction);
                req.objectId = txSerial;
                if ((!dreadnought::ipc::sendFrame(fd, req, std::span<const uint8_t>(txBytes.data(), txBytes.size())))
                    || (!dreadnought::ipc::recvFrame(fd, resp, rxBuf, rxLen))) {
                    break;
                }
            }
        }
        static_cast<void>(usleep(20000U));
    }

    static_cast<void>(close(fd));
    return 0;
}
