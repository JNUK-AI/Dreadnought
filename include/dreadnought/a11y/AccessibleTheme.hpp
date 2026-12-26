#pragma once

#include "dreadnought/wm/SsdRenderer.hpp"

#include <cstdint>

/// @brief Keyboard navigation, accessible themes, semantic surface trees, and monochrome diagnostics.
namespace dreadnought::a11y {

/// @brief Minimum `WCAG` `AAA` border contrast ratio in milli-units (`7.0:1`).
/// @satisfies REQ-DS-009-02
inline constexpr uint32_t kMinHighContrastMilli = 7000U;

/// @brief Minimum standard-mode border contrast ratio in milli-units (`3.0:1`).
/// @satisfies REQ-DS-009-02
inline constexpr uint32_t kMinStandardContrastMilli = 3000U;

/// @brief Visual contrast and motion profile for server-side window decorations.
/// @satisfies REQ-DS-009-02
enum class ThemeMode : uint8_t {
    /// @brief Standard balanced contrast profile permitting optional transitions.
    Standard = 0U,
    /// @brief High-contrast `AAA` border profile enforcing zero-motion transitions.
    HighContrastZeroMotion = 1U,
};

/// @brief Complete decoration palette, border width, and transition duration profile.
/// @satisfies REQ-DS-009-02
struct ThemeProfile {
    /// @brief Active theme contrast and motion mode.
    ThemeMode mode { ThemeMode::Standard };
    /// @brief Server-side decoration metrics and `A8R8G8B8` colours.
    wm::SsdChromeMetrics metrics { };
    /// @brief Layout transition duration in milliseconds (`0 ms` for zero-motion).
    uint32_t transitionDurationMs { 0U };
    /// @brief True when all animated layout transitions remain disabled.
    bool reducedMotion { true };
};

/// @brief Approximate relative luminance of an `A8R8G8B8` colour in `[0, 1000]`.
/// @param argb Packed `32`-bit `A8R8G8B8` colour value.
/// @return Integer relative luminance scaled by `1000`.
/// @satisfies REQ-DS-009-02
[[nodiscard]] constexpr uint32_t relativeLuminanceMilli(uint32_t argb) noexcept
{
    const uint32_t r  = (argb >> 16U) & 0xFFU;
    const uint32_t g  = (argb >> 8U) & 0xFFU;
    const uint32_t b  = argb & 0xFFU;
    const uint32_t lr = (r * r) / 255U;
    const uint32_t lg = (g * g) / 255U;
    const uint32_t lb = (b * b) / 255U;
    return ((213U * lr) + (715U * lg) + (72U * lb)) / 255U;
}

/// @brief Compute `WCAG` contrast ratio in milli-units (`1000` to `21000`).
/// @param foreground Packed `A8R8G8B8` foreground or border colour.
/// @param background Packed `A8R8G8B8` background colour.
/// @return Contrast ratio scaled by `1000` (`7000` equals `7.0:1`).
/// @satisfies REQ-DS-009-02
[[nodiscard]] constexpr uint32_t contrastRatioMilli(uint32_t foreground, uint32_t background) noexcept
{
    const uint32_t lumA    = relativeLuminanceMilli(foreground);
    const uint32_t lumB    = relativeLuminanceMilli(background);
    const uint32_t lighter = (lumA >= lumB) ? lumA : lumB;
    const uint32_t darker  = (lumA >= lumB) ? lumB : lumA;
    return ((lighter + 50U) * 1000U) / (darker + 50U);
}

/// @brief Theme engine enforcing high-contrast `SSD` borders and zero-motion transitions.
/// @satisfies REQ-DS-009-02
class AccessibleTheme final {
public:
    /// @brief Construct the default high-contrast zero-motion theme profile.
    /// @return Valid `ThemeProfile` meeting `>= 7:1` contrast with `0 ms` transitions.
    [[nodiscard]] static constexpr ThemeProfile makeHighContrastProfile() noexcept
    {
        wm::SsdChromeMetrics metrics { };
        metrics.titleHeightPx       = 32U;
        metrics.borderWidthPx       = 4U;
        metrics.buttonSizePx        = 24U;
        metrics.activeTitleColour   = 0xFF000000U;
        metrics.inactiveTitleColour = 0xFF111827U;
        metrics.borderColour        = 0xFFFFFFFFU;
        metrics.closeColour         = 0xFFFFD600U;
        return ThemeProfile { ThemeMode::HighContrastZeroMotion, metrics, 0U, true };
    }

    /// @brief Validate border width, contrast floor, and zero-motion rules in `profile`.
    /// @param profile Candidate decoration theme profile.
    /// @return True when contrast and transition constraints pass.
    [[nodiscard]] static constexpr bool validateProfile(const ThemeProfile& profile) noexcept
    {
        if ((profile.metrics.borderWidthPx == 0U) || (profile.metrics.titleHeightPx == 0U)) {
            return false;
        }
        const uint32_t activeContrast
            = contrastRatioMilli(profile.metrics.borderColour, profile.metrics.activeTitleColour);
        if (profile.mode == ThemeMode::HighContrastZeroMotion) {
            return (activeContrast >= kMinHighContrastMilli) && (profile.metrics.borderWidthPx >= 3U)
                && (profile.transitionDurationMs == 0U) && profile.reducedMotion;
        }
        return activeContrast >= kMinStandardContrastMilli;
    }

    /// @brief Validate and install a new active decoration theme profile.
    /// @param profile Candidate decoration theme profile.
    /// @return True when accepted; prior valid profile remains intact on failure.
    [[nodiscard]] constexpr bool applyProfile(const ThemeProfile& profile) noexcept
    {
        if (!validateProfile(profile)) {
            ++m_rejectedCount;
            return false;
        }
        m_active = profile;
        ++m_revision;
        return true;
    }

    /// @brief Activate the built-in high-contrast zero-motion theme immediately.
    constexpr void enableHighContrastZeroMotion() noexcept
    {
        m_active = makeHighContrastProfile();
        ++m_revision;
    }

    /// @brief Return the currently active decoration theme profile.
    /// @return Reference to `m_active`.
    [[nodiscard]] constexpr const ThemeProfile& activeProfile() const noexcept
    {
        return m_active;
    }

    /// @brief Return effective transition duration respecting `reducedMotion`.
    /// @return Zero when `reducedMotion` is enabled, else configured duration in `ms`.
    [[nodiscard]] constexpr uint32_t effectiveTransitionMs() const noexcept
    {
        return m_active.reducedMotion ? 0U : m_active.transitionDurationMs;
    }

    /// @brief Return monotonic theme revision counter.
    /// @return Count of accepted theme installs.
    [[nodiscard]] constexpr uint64_t revision() const noexcept
    {
        return m_revision;
    }

    /// @brief Return cumulative count of rejected theme profiles.
    /// @return Rejected profile counter.
    [[nodiscard]] constexpr uint64_t rejectedCount() const noexcept
    {
        return m_rejectedCount;
    }

private:
    /// @brief Active validated decoration theme profile.
    ThemeProfile m_active { makeHighContrastProfile() };
    /// @brief Monotonic counter incremented on each accepted update.
    uint64_t m_revision { 1ULL };
    /// @brief Cumulative count of invalid theme profiles rejected.
    uint64_t m_rejectedCount { 0ULL };
};

} // namespace dreadnought::a11y
