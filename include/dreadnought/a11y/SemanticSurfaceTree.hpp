#pragma once

#include "dreadnought/isolation/CapabilityDescriptor.hpp"
#include "dreadnought/proto/OutputGeometryWire.hpp"
#include "dreadnought/wm/SurfaceRolePolicy.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

/// @brief Keyboard navigation, accessible themes, semantic surface trees, and monochrome diagnostics.
namespace dreadnought::a11y {

/// @brief Maximum live surfaces exported inside one semantic snapshot.
/// @satisfies REQ-DS-009-03
inline constexpr size_t kMaxSemanticNodes = 32U;

/// @brief Maximum sanitised `ASCII` title length stored per semantic node.
/// @satisfies REQ-DS-009-03
inline constexpr size_t kMaxSemanticTitleBytes = 64U;

/// @brief Explicit decision code returned when exporting the semantic surface tree.
/// @satisfies REQ-DS-009-03
enum class SemanticExportStatus : uint8_t {
    /// @brief Authorised reader received metadata with zero pixel pointers.
    Ok = 0U,
    /// @brief Broker holds no configured reader badge.
    DeniedUnconfigured = 1U,
    /// @brief Caller badge failed authorised reader authentication.
    DeniedBadgeMismatch = 2U,
    /// @brief Capability descriptor failed read-only integrity checks.
    DeniedInvalidCapability = 3U,
};

/// @brief Pixel-free semantic metadata describing one live display surface.
/// @satisfies REQ-DS-009-03
struct SemanticNode {
    /// @brief Non-zero client surface identifier.
    uint32_t surfaceId { 0U };
    /// @brief Protocol role assigned to the surface.
    wm::SurfaceRole role { wm::SurfaceRole::Toplevel };
    /// @brief Logical bounds inside the desktop coordinate graph.
    proto::PixelRect32 logicalBounds { };
    /// @brief Workspace identifier owning this surface.
    uint32_t workspaceId { 1U };
    /// @brief Sanitised printable `ASCII` window title buffer.
    std::array<char, kMaxSemanticTitleBytes> title { };
    /// @brief Number of valid printable bytes inside `title`.
    size_t titleLength { 0U };
    /// @brief True when this surface holds exclusive input focus.
    bool focused { false };
};

/// @brief Authorised metadata-only snapshot exposing zero pixel data or buffer addresses.
/// @satisfies REQ-DS-009-03
struct SemanticSnapshot {
    /// @brief Monotonic snapshot version identifying this export.
    uint64_t version { 0ULL };
    /// @brief Fixed array containing exported semantic surface nodes.
    std::array<SemanticNode, kMaxSemanticNodes> nodes { };
    /// @brief Number of valid nodes inside `nodes`.
    size_t count { 0U };
    /// @brief Always zero; proves zero pixel bytes left the display server.
    uint64_t pixelBytesExposed { 0ULL };
};

/// @brief Broker exporting surface metadata strictly to an authorised accessibility reader.
/// @satisfies REQ-DS-009-03
class SemanticSurfaceTree final {
public:
    /// @brief Construct an unconfigured broker denying every export request.
    constexpr SemanticSurfaceTree() noexcept = default;

    /// @brief Construct a broker bound to one authorised reader badge identifier.
    /// @param readerBadge Non-zero badge identifier for the accessibility reader.
    explicit constexpr SemanticSurfaceTree(uint64_t readerBadge) noexcept
        : m_readerBadge(readerBadge)
    {
    }

    /// @brief Insert or update one surface semantic node with sanitised title text.
    /// @param surfaceId Non-zero client surface identifier.
    /// @param role Valid surface protocol role.
    /// @param bounds Non-empty logical surface rectangle.
    /// @param rawTitle Untrusted title text stripped of control characters.
    /// @return True when stored within `kMaxSemanticNodes`.
    [[nodiscard]] constexpr bool upsertSurface(
        uint32_t surfaceId, wm::SurfaceRole role, const proto::PixelRect32& bounds, std::string_view rawTitle) noexcept
    {
        if ((surfaceId == 0U) || (role >= wm::SurfaceRole::Invalid) || (bounds.width == 0U) || (bounds.height == 0U)) {
            return false;
        }
        SemanticNode node { surfaceId, role, bounds, 1U, { }, 0U, (surfaceId == m_focusedSurfaceId) };
        copySanitisedTitle(rawTitle, node);
        for (size_t i = 0U; i < m_count; ++i) {
            if (m_nodes[i].surfaceId == surfaceId) {
                node.workspaceId = m_nodes[i].workspaceId;
                m_nodes[i]       = node;
                return true;
            }
        }
        if (m_count >= kMaxSemanticNodes) {
            return false;
        }
        m_nodes[m_count] = node;
        ++m_count;
        return true;
    }

    /// @brief Assign one active semantic node to `workspaceId`.
    /// @param surfaceId Non-zero target surface identifier.
    /// @param workspaceId Non-zero workspace identifier owning this surface.
    /// @return True when found and updated.
    [[nodiscard]] constexpr bool setSurfaceWorkspace(uint32_t surfaceId, uint32_t workspaceId) noexcept
    {
        if ((surfaceId == 0U) || (workspaceId == 0U)) {
            return false;
        }
        for (size_t i = 0U; i < m_count; ++i) {
            if (m_nodes[i].surfaceId == surfaceId) {
                m_nodes[i].workspaceId = workspaceId;
                return true;
            }
        }
        return false;
    }

    /// @brief Remove one destroyed surface node while compacting active entries.
    /// @param surfaceId Non-zero target surface identifier.
    /// @return True when found and removed.
    [[nodiscard]] constexpr bool removeSurface(uint32_t surfaceId) noexcept
    {
        size_t found = kMaxSemanticNodes;
        for (size_t i = 0U; i < m_count; ++i) {
            if (m_nodes[i].surfaceId == surfaceId) {
                found = i;
                break;
            }
        }
        if (found == kMaxSemanticNodes) {
            return false;
        }
        for (size_t i = found; (i + 1U) < m_count; ++i) {
            m_nodes[i] = m_nodes[i + 1U];
        }
        --m_count;
        m_nodes[m_count] = SemanticNode { };
        if (m_focusedSurfaceId == surfaceId) {
            m_focusedSurfaceId = 0U;
        }
        return true;
    }

    /// @brief Mark one surface identifier as holding active keyboard focus.
    /// @param focusedSurfaceId Live focused surface identifier, or zero to clear.
    constexpr void setFocusedSurface(uint32_t focusedSurfaceId) noexcept
    {
        m_focusedSurfaceId = focusedSurfaceId;
        for (size_t i = 0U; i < m_count; ++i) {
            m_nodes[i].focused = (m_nodes[i].surfaceId == focusedSurfaceId);
        }
    }

    /// @brief Export metadata-only snapshot to an authenticated read-only caller.
    /// @param callerBadge Authenticated badge identifier of the caller.
    /// @param capability Capability descriptor granting `kRightRead`.
    /// @param outSnapshot Destination pixel-free snapshot populated on success.
    /// @return `SemanticExportStatus::Ok` when authorised, else explicit denial code.
    [[nodiscard]] constexpr SemanticExportStatus exportSnapshotForReader(
        uint64_t callerBadge, const isolation::CapabilityDescriptor& capability, SemanticSnapshot& outSnapshot) noexcept
    {
        outSnapshot = SemanticSnapshot { };
        if (m_readerBadge == 0ULL) {
            ++m_deniedCount;
            return SemanticExportStatus::DeniedUnconfigured;
        }
        if ((callerBadge == 0ULL) || (callerBadge != m_readerBadge)) {
            ++m_deniedCount;
            return SemanticExportStatus::DeniedBadgeMismatch;
        }
        if (!isolation::validateDescriptor(capability, callerBadge, isolation::kRightRead)) {
            ++m_deniedCount;
            return SemanticExportStatus::DeniedInvalidCapability;
        }
        ++m_exportCount;
        outSnapshot.version           = m_exportCount;
        outSnapshot.count             = m_count;
        outSnapshot.pixelBytesExposed = 0ULL;
        for (size_t i = 0U; i < m_count; ++i) {
            outSnapshot.nodes[i] = m_nodes[i];
        }
        return SemanticExportStatus::Ok;
    }

    /// @brief Return count of active semantic surface nodes.
    /// @return Node count bounded by `kMaxSemanticNodes`.
    [[nodiscard]] constexpr size_t nodeCount() const noexcept
    {
        return m_count;
    }

    /// @brief Return cumulative count of authorised metadata exports.
    /// @return Export counter.
    [[nodiscard]] constexpr uint64_t exportCount() const noexcept
    {
        return m_exportCount;
    }

    /// @brief Return cumulative count of denied export requests.
    /// @return Denied export counter.
    [[nodiscard]] constexpr uint64_t deniedCount() const noexcept
    {
        return m_deniedCount;
    }

private:
    /// @brief Strip `ANSI` `CSI` escapes and control characters when copying a title.
    /// @param rawTitle Untrusted input title view.
    /// @param node Destination node receiving printable `ASCII` bytes.
    static constexpr void copySanitisedTitle(std::string_view rawTitle, SemanticNode& node) noexcept
    {
        size_t written = 0U;
        bool inCsi     = false;
        for (size_t i = 0U; (i < rawTitle.size()) && (written < (kMaxSemanticTitleBytes - 1U)); ++i) {
            const uint8_t ch = static_cast<uint8_t>(rawTitle[i]);
            if (inCsi) {
                if ((ch >= 0x40U) && (ch <= 0x7EU)) {
                    inCsi = false;
                }
                continue;
            }
            if ((ch == 0x1BU) && ((i + 1U) < rawTitle.size()) && (rawTitle[i + 1U] == '[')) {
                inCsi = true;
                ++i;
                continue;
            }
            if ((ch >= 0x20U) && (ch <= 0x7EU)) {
                node.title[written] = static_cast<char>(ch);
                ++written;
            }
        }
        node.title[written] = '\0';
        node.titleLength    = written;
    }

    /// @brief Immutable badge bound to the authorised accessibility reader.
    uint64_t m_readerBadge { 0ULL };
    /// @brief Active focused surface identifier reflected in exported nodes.
    uint32_t m_focusedSurfaceId { 0U };
    /// @brief Compact fixed table storing active pixel-free semantic nodes.
    std::array<SemanticNode, kMaxSemanticNodes> m_nodes { };
    /// @brief Active node count inside `m_nodes`.
    size_t m_count { 0U };
    /// @brief Cumulative count of completed authorised exports.
    uint64_t m_exportCount { 0ULL };
    /// @brief Cumulative count of rejected export attempts.
    uint64_t m_deniedCount { 0ULL };
};

/// @brief Delegate one authorised semantic tree export to `tree`.
/// @param tree Active semantic surface tree broker.
/// @param callerBadge Authenticated badge identifier of the caller.
/// @param capability Capability descriptor granting `kRightRead`.
/// @param outSnapshot Destination pixel-free snapshot populated on success.
/// @return `SemanticExportStatus::Ok` when authorised.
/// @satisfies REQ-DS-009-03
[[nodiscard]] constexpr SemanticExportStatus exportSnapshotForReader(SemanticSurfaceTree& tree, uint64_t callerBadge,
    const isolation::CapabilityDescriptor& capability, SemanticSnapshot& outSnapshot) noexcept
{
    return tree.exportSnapshotForReader(callerBadge, capability, outSnapshot);
}

} // namespace dreadnought::a11y
