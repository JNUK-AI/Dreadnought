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
    const size_t tiledCount = (static_cast<size_t>(data[1]) % 8U) + 1U;
    for (size_t i = 0U; i < tiledCount; ++i) {
        const size_t idx = (2U + i) % size;
        const auto axis
            = ((data[idx] & 1U) == 0U) ? dreadnought::wm::SplitAxis::Vertical : dreadnought::wm::SplitAxis::Horizontal;
        const uint32_t ratio = 100U + (static_cast<uint32_t>(data[idx]) * 3U);
        static_cast<void>(tree.insertTiled(static_cast<uint32_t>(i + 1U), axis, ratio));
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

    dreadnought::wm::MonitorWorkspaceMap wsMap { };
    assert(wsMap.bindMonitor(1U, 1U));
    static_cast<void>(dreadnought::wm::switchMonitorWorkspace(
        wsMap, static_cast<uint32_t>(data[15] % 3U), static_cast<uint32_t>(data[15] % 20U)));

    const dreadnought::wm::SsdChromeMetrics metrics { };
    static_cast<void>(dreadnought::wm::SsdRenderer::hitTestChrome(
        readU32(data, size, 0U) % 512U, readU32(data, size, 4U) % 64U, static_cast<uint32_t>(data[12]) * 4U, metrics));
    return 0;
}
