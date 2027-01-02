#include "dreadnought/proto/OutputGeometryWire.hpp"
#include "dreadnought/wm/HybridWorkspaceTree.hpp"
#include "dreadnought/wm/MonitorWorkspaceMap.hpp"
#include "dreadnought/wm/OutputLayoutGraph.hpp"
#include "dreadnought/wm/PlacementPolicy.hpp"
#include "dreadnought/wm/SsdRenderer.hpp"
#include "dreadnought/wm/SurfaceRolePolicy.hpp"

#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <span>

namespace {

uint32_t readU32(const uint8_t* data, size_t size, size_t offset) noexcept
{
    if ((offset + 4U) > size) {
        return 0U;
    }
    return static_cast<uint32_t>(data[offset]) | (static_cast<uint32_t>(data[offset + 1U]) << 8U)
        | (static_cast<uint32_t>(data[offset + 2U]) << 16U) | (static_cast<uint32_t>(data[offset + 3U]) << 24U);
}

int32_t readI32(const uint8_t* data, size_t size, size_t offset) noexcept
{
    return static_cast<int32_t>(readU32(data, size, offset));
}

} // namespace

/// @brief Bounded libFuzzer entry point exercising window manager layout, placement, and chrome.
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    if (size < 16U) {
        return 0;
    }

    const size_t outputCount = (static_cast<size_t>(data[0]) % 5U);
    std::array<dreadnought::wm::OutputPlacement, 4U> outputs { };
    for (size_t i = 0U; i < outputCount; ++i) {
        const size_t base = (i * 8U) % (size - 8U);
        outputs[i]        = dreadnought::wm::OutputPlacement {
            static_cast<uint32_t>((data[base] % 5U)),
            dreadnought::proto::PixelRect32 {
                static_cast<int32_t>(data[base + 1U]) * 16,
                static_cast<int32_t>(data[base + 2U]) * 16,
                static_cast<uint32_t>(data[base + 3U]) * 16U,
                static_cast<uint32_t>(data[base + 4U]) * 16U,
            },
            1000U + (static_cast<uint32_t>(data[base + 5U] % 4U) * 1000U),
        };
    }
    static_cast<void>(dreadnought::wm::validateContiguousLayout(
        std::span<const dreadnought::wm::OutputPlacement>(outputs.data(), outputCount)));

    dreadnought::wm::HybridWorkspaceTree tree { };
    dreadnought::wm::MonitorWorkspaceMap wsMap { };
    assert(wsMap.bindMonitor(1U, 1U));
    assert(wsMap.bindMonitor(2U, 1U));

    constexpr size_t kMaxShadowSurfaces = 8U;
    std::array<bool, kMaxShadowSurfaces> shadowTiled { };
    std::array<bool, kMaxShadowSurfaces> shadowFloat { };
    size_t shadowTiledCount = 0U;
    size_t shadowFloatCount = 0U;
    std::array<dreadnought::wm::WorkspaceId, 2U> shadowActiveWs { 1U, 1U };
    std::array<dreadnought::wm::WorkspaceId, 2U> shadowPrevWs { 1U, 1U };
    uint64_t shadowSwitches = 0ULL;

    const size_t steps = ((size_t { data[1] } % 24U) + 1U);
    for (size_t step = 0U; step < steps; ++step) {
        const size_t base     = (2U + (step * 3U)) % (size - 3U);
        const uint8_t opcode  = data[base] % 6U;
        const size_t slotIdx  = static_cast<size_t>(data[base + 1U] % kMaxShadowSurfaces);
        const uint32_t surfId = static_cast<uint32_t>(slotIdx + 1U);
        const uint8_t param   = data[base + 2U];

        switch (opcode) {
        case 0U: {
            const auto axis
                = ((param & 1U) == 0U) ? dreadnought::wm::SplitAxis::Vertical : dreadnought::wm::SplitAxis::Horizontal;
            const uint32_t ratio = 100U + (static_cast<uint32_t>(param) * 3U);
            const bool inserted  = tree.insertTiled(surfId, axis, ratio);
            assert(inserted == !shadowTiled[slotIdx]);
            if (inserted) {
                shadowTiled[slotIdx] = true;
                ++shadowTiledCount;
            }
            break;
        }
        case 1U: {
            const bool removed = tree.removeTiled(surfId);
            assert(removed == shadowTiled[slotIdx]);
            if (removed) {
                shadowTiled[slotIdx] = false;
                --shadowTiledCount;
            }
            break;
        }
        case 2U: {
            const dreadnought::proto::PixelRect32 fBounds {
                static_cast<int32_t>(param) * 4,
                static_cast<int32_t>(step) * 8,
                64U + (static_cast<uint32_t>(param & 0x3FU) * 4U),
                48U + (static_cast<uint32_t>(param & 0x1FU) * 4U),
            };
            const bool inserted = tree.floatingLayer().insertFloating(surfId, fBounds);
            assert(inserted);
            if (!shadowFloat[slotIdx]) {
                shadowFloat[slotIdx] = true;
                ++shadowFloatCount;
            }
            break;
        }
        case 3U: {
            const bool removed = tree.floatingLayer().removeFloating(surfId);
            assert(removed == shadowFloat[slotIdx]);
            if (removed) {
                shadowFloat[slotIdx] = false;
                --shadowFloatCount;
            }
            break;
        }
        case 4U: {
            const bool raised = tree.floatingLayer().raiseToFront(surfId);
            assert(raised == shadowFloat[slotIdx]);
            if (raised) {
                dreadnought::wm::FloatingEntry top { };
                assert(tree.floatingLayer().entryAt(tree.floatingLayer().count() - 1U, top));
                assert(top.surfaceId == surfId);
            }
            break;
        }
        default: {
            const size_t monIdx  = static_cast<size_t>(param & 1U);
            const uint32_t outId = static_cast<uint32_t>(monIdx + 1U);
            const uint32_t wsId  = static_cast<uint32_t>(data[base + 1U] % 20U);
            const bool switched  = dreadnought::wm::switchMonitorWorkspace(wsMap, outId, wsId);
            const bool expected  = (wsId >= 1U) && (wsId <= dreadnought::wm::kMaxWorkspacesPerMonitor);
            assert(switched == expected);
            if (switched && (shadowActiveWs[monIdx] != wsId)) {
                shadowPrevWs[monIdx]   = shadowActiveWs[monIdx];
                shadowActiveWs[monIdx] = wsId;
                ++shadowSwitches;
            }
            break;
        }
        }

        assert(tree.tiledCount() == shadowTiledCount);
        assert(tree.floatingLayer().count() == shadowFloatCount);
        assert(wsMap.activeWorkspaceFor(1U) == shadowActiveWs[0]);
        assert(wsMap.activeWorkspaceFor(2U) == shadowActiveWs[1]);
        assert(wsMap.previousWorkspaceFor(1U) == shadowPrevWs[0]);
        assert(wsMap.previousWorkspaceFor(2U) == shadowPrevWs[1]);
        assert(wsMap.totalSwitches() == shadowSwitches);
    }

    const dreadnought::proto::PixelRect32 area {
        0,
        0,
        static_cast<uint32_t>(data[2]) * 16U,
        static_cast<uint32_t>(data[3]) * 16U,
    };
    if (dreadnought::wm::computeLayout(tree, area)) {
        for (size_t i = 0U; i < tree.tiledCount(); ++i) {
            dreadnought::wm::TileNode node { };
            assert(tree.tiledNodeAt(i, node));
            assert((node.bounds.width > 0U) && (node.bounds.height > 0U));
        }
    }

    dreadnought::wm::PlacementPolicy policy { };
    static_cast<void>(policy.recordSavedPlacement(static_cast<uint64_t>(data[4]) + 1ULL,
        static_cast<uint32_t>(data[5] % 4U) + 1U, dreadnought::proto::PixelRect32 { 0, 0, 640U, 480U }));
    const dreadnought::wm::PlacementRequest request {
        static_cast<uint64_t>(data[6]) + 1ULL,
        dreadnought::proto::PixelRect32 { 0, 0, 1920U, 1080U },
        static_cast<uint32_t>(data[7]) * 8U,
        static_cast<uint32_t>(data[8]) * 8U,
        (data[9] & 1U) != 0U,
        (data[9] & 2U) != 0U,
        dreadnought::proto::PixelRect32 {
            readI32(data, size, 0U) % 2000,
            readI32(data, size, 4U) % 2000,
            static_cast<uint32_t>(data[10]) * 8U,
            static_cast<uint32_t>(data[11]) * 8U,
        },
    };
    const auto resolved = dreadnought::wm::resolveInitialGeometry(policy, request);
    if (request.requestsGlobalCoords && !request.callerHasWmPrivilege && (request.preferredWidthPx > 0U)
        && (request.preferredHeightPx > 0U)) {
        assert(resolved.outcome == dreadnought::wm::PlacementOutcome::DeniedClientGlobalRequest);
    }

    dreadnought::wm::SurfaceRolePolicy rolePolicy { };
    const dreadnought::wm::RoleNegotiationInput roleInput {
        static_cast<dreadnought::wm::SurfaceRole>(data[14] % 8U),
        (data[14] & 8U) != 0U,
        (data[14] & 16U) != 0U,
    };
    static_cast<void>(dreadnought::wm::resolveDecorationMode(rolePolicy, roleInput));

    const dreadnought::wm::SsdChromeMetrics metrics { };
    static_cast<void>(dreadnought::wm::SsdRenderer::hitTestChrome(
        readU32(data, size, 0U) % 512U, readU32(data, size, 4U) % 64U, static_cast<uint32_t>(data[12]) * 4U, metrics));
    const uint32_t bigTotal = readU32(data, size, 0U);
    const uint32_t bigRatio = readU32(data, size, 4U);
    const uint32_t share    = dreadnought::wm::HybridWorkspaceTree::clampSplit(bigTotal, bigRatio);
    assert((bigTotal <= 1U) ? (share == bigTotal) : ((share >= 1U) && (share < bigTotal)));
    const uint32_t narrowW = metrics.buttonSizePx + (data[13] % (metrics.buttonSizePx * 2U));
    assert(dreadnought::wm::SsdRenderer::hitTestChrome(narrowW - 1U, 1U, narrowW, metrics)
        == dreadnought::wm::SsdButtonKind::Close);
    return 0;
}
