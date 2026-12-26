#pragma once

#include <cstdint>

/// @brief Split-process window manager authority, layout, workspaces, placement, and `SSD` chrome.
namespace dreadnought::wm {

/// @brief Protocol role assigned to one client surface.
/// @satisfies REQ-DS-007-05
enum class SurfaceRole : uint8_t {
    /// @brief Standard application window receiving `SSD` chrome by default.
    Toplevel = 0U,
    /// @brief Secondary dialogue window receiving `SSD` chrome by default.
    Dialog = 1U,
    /// @brief Transient menu or tooltip exempt from `SSD` chrome when negotiated.
    Popup = 2U,
    /// @brief Borderless surface exempt from `SSD` chrome when negotiated.
    Borderless = 3U,
    /// @brief Fullscreen presentation surface exempt from `SSD` chrome when negotiated.
    Fullscreen = 4U,
    /// @brief Invalid or unrecognised surface role rejected fail closed.
    Invalid = 5U,
};

/// @brief Decoration policy resolved for one surface role negotiation.
/// @satisfies REQ-DS-007-05
enum class DecorationMode : uint8_t {
    /// @brief Server renders borders, titlebar, and controls by default.
    ServerSideDecorated = 0U,
    /// @brief Chrome omitted strictly for a negotiated exempt role.
    NoDecorations = 1U,
    /// @brief Request rejected because role identifier was invalid.
    RejectedRole = 2U,
};

/// @brief Inputs describing a surface role and window manager negotiation flag.
/// @satisfies REQ-DS-007-05
struct RoleNegotiationInput {
    /// @brief Requested surface protocol role.
    SurfaceRole role { SurfaceRole::Toplevel };
    /// @brief True when the authenticated `wm` explicitly approved an exempt role.
    bool wmNegotiated { false };
    /// @brief True when a client attempted to request client-side chrome unilaterally.
    bool clientRequestedCsd { false };
};

/// @brief Policy enforcing default `SSD` chrome unless an exempt role negotiates cleanly.
/// @satisfies REQ-DS-007-05
class SurfaceRolePolicy final {
public:
    /// @brief Resolve decoration mode for one surface role negotiation.
    /// @param input Requested surface role and `wm` approval metadata.
    /// @return Resolved `DecorationMode` enforcing `SSD` by default.
    [[nodiscard]] constexpr DecorationMode resolveDecorationMode(const RoleNegotiationInput& input) noexcept
    {
        if (input.role == SurfaceRole::Invalid) {
            ++m_rejectedCount;
            return DecorationMode::RejectedRole;
        }
        const uint8_t raw = static_cast<uint8_t>(input.role);
        if (raw > static_cast<uint8_t>(SurfaceRole::Invalid)) {
            ++m_rejectedCount;
            return DecorationMode::RejectedRole;
        }
        const bool isExemptRole = (input.role == SurfaceRole::Popup) || (input.role == SurfaceRole::Borderless)
            || (input.role == SurfaceRole::Fullscreen);
        if (isExemptRole && input.wmNegotiated) {
            ++m_borderlessCount;
            return DecorationMode::NoDecorations;
        }
        ++m_ssdCount;
        return DecorationMode::ServerSideDecorated;
    }

    /// @brief Return count of surfaces assigned server-side decorations.
    /// @return Cumulative `SSD` assignment count.
    [[nodiscard]] constexpr uint64_t ssdCount() const noexcept
    {
        return m_ssdCount;
    }

    /// @brief Return count of negotiated exempt borderless surfaces.
    /// @return Cumulative `NoDecorations` assignment count.
    [[nodiscard]] constexpr uint64_t borderlessCount() const noexcept
    {
        return m_borderlessCount;
    }

    /// @brief Return count of rejected invalid role requests.
    /// @return Cumulative rejection counter.
    [[nodiscard]] constexpr uint64_t rejectedCount() const noexcept
    {
        return m_rejectedCount;
    }

private:
    /// @brief Cumulative count of `ServerSideDecorated` resolutions.
    uint64_t m_ssdCount { 0ULL };
    /// @brief Cumulative count of negotiated `NoDecorations` resolutions.
    uint64_t m_borderlessCount { 0ULL };
    /// @brief Cumulative count of rejected invalid role requests.
    uint64_t m_rejectedCount { 0ULL };
};

/// @brief Delegate one surface role decoration policy resolution to `policy`.
/// @param policy Active surface role policy instance.
/// @param input Requested role and `wm` approval metadata.
/// @return Resolved `DecorationMode` value.
/// @satisfies REQ-DS-007-05
[[nodiscard]] constexpr DecorationMode resolveDecorationMode(
    SurfaceRolePolicy& policy, const RoleNegotiationInput& input) noexcept
{
    return policy.resolveDecorationMode(input);
}

} // namespace dreadnought::wm
