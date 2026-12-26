#pragma once

#include "dreadnought/wm/SsdRenderer.hpp"

#include <array>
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

/// @brief Exact `WCAG 2.1` `sRGB` linear channel luminance table scaled by `1000000`.
inline constexpr std::array<uint32_t, 256U> kSrgbLuminanceMicro {
    0U,
    304U,
    607U,
    911U,
    1214U,
    1518U,
    1821U,
    2125U,
    2428U,
    2732U,
    3035U,
    3347U,
    3677U,
    4025U,
    4391U,
    4777U,
    5182U,
    5605U,
    6049U,
    6512U,
    6995U,
    7499U,
    8023U,
    8568U,
    9134U,
    9721U,
    10330U,
    10960U,
    11612U,
    12286U,
    12983U,
    13702U,
    14444U,
    15209U,
    15996U,
    16807U,
    17642U,
    18500U,
    19382U,
    20289U,
    21219U,
    22174U,
    23153U,
    24158U,
    25187U,
    26241U,
    27321U,
    28426U,
    29557U,
    30713U,
    31896U,
    33105U,
    34340U,
    35601U,
    36889U,
    38204U,
    39546U,
    40915U,
    42311U,
    43735U,
    45186U,
    46665U,
    48172U,
    49707U,
    51269U,
    52861U,
    54480U,
    56128U,
    57805U,
    59511U,
    61246U,
    63010U,
    64803U,
    66626U,
    68478U,
    70360U,
    72272U,
    74214U,
    76185U,
    78187U,
    80220U,
    82283U,
    84376U,
    86500U,
    88656U,
    90842U,
    93059U,
    95307U,
    97587U,
    99899U,
    102242U,
    104616U,
    107023U,
    109462U,
    111932U,
    114435U,
    116971U,
    119538U,
    122139U,
    124772U,
    127438U,
    130136U,
    132868U,
    135633U,
    138432U,
    141263U,
    144128U,
    147027U,
    149960U,
    152926U,
    155926U,
    158961U,
    162029U,
    165132U,
    168269U,
    171441U,
    174647U,
    177888U,
    181164U,
    184475U,
    187821U,
    191202U,
    194618U,
    198069U,
    201556U,
    205079U,
    208637U,
    212231U,
    215861U,
    219526U,
    223228U,
    226966U,
    230740U,
    234551U,
    238398U,
    242281U,
    246201U,
    250158U,
    254152U,
    258183U,
    262251U,
    266356U,
    270498U,
    274677U,
    278894U,
    283149U,
    287441U,
    291771U,
    296138U,
    300544U,
    304987U,
    309469U,
    313989U,
    318547U,
    323143U,
    327778U,
    332452U,
    337164U,
    341914U,
    346704U,
    351533U,
    356400U,
    361307U,
    366253U,
    371238U,
    376262U,
    381326U,
    386429U,
    391572U,
    396755U,
    401978U,
    407240U,
    412543U,
    417885U,
    423268U,
    428690U,
    434154U,
    439657U,
    445201U,
    450786U,
    456411U,
    462077U,
    467784U,
    473531U,
    479320U,
    485150U,
    491021U,
    496933U,
    502886U,
    508881U,
    514918U,
    520996U,
    527115U,
    533276U,
    539479U,
    545724U,
    552011U,
    558340U,
    564712U,
    571125U,
    577580U,
    584078U,
    590619U,
    597202U,
    603827U,
    610496U,
    617207U,
    623960U,
    630757U,
    637597U,
    644480U,
    651406U,
    658375U,
    665387U,
    672443U,
    679542U,
    686685U,
    693872U,
    701102U,
    708376U,
    715694U,
    723055U,
    730461U,
    737910U,
    745404U,
    752942U,
    760525U,
    768151U,
    775822U,
    783538U,
    791298U,
    799103U,
    806952U,
    814847U,
    822786U,
    830770U,
    838799U,
    846873U,
    854993U,
    863157U,
    871367U,
    879622U,
    887923U,
    896269U,
    904661U,
    913099U,
    921582U,
    930111U,
    938686U,
    947307U,
    955973U,
    964686U,
    973445U,
    982251U,
    991102U,
    1000000U,
};

/// @brief Compute exact `WCAG 2.1` relative luminance of an `A8R8G8B8` colour in `[0, 1000]`.
/// @param argb Packed `32`-bit `A8R8G8B8` colour value.
/// @return Integer relative luminance scaled by `1000`.
/// @satisfies REQ-DS-009-02
[[nodiscard]] constexpr uint32_t relativeLuminanceMilli(uint32_t argb) noexcept
{
    const uint64_t lr       = static_cast<uint64_t>(kSrgbLuminanceMicro[(argb >> 16U) & 0xFFU]);
    const uint64_t lg       = static_cast<uint64_t>(kSrgbLuminanceMicro[(argb >> 8U) & 0xFFU]);
    const uint64_t lb       = static_cast<uint64_t>(kSrgbLuminanceMicro[argb & 0xFFU]);
    const uint64_t lumMicro = ((2126ULL * lr) + (7152ULL * lg) + (722ULL * lb) + 5000ULL) / 10000ULL;
    return static_cast<uint32_t>((lumMicro + 500ULL) / 1000ULL);
}

/// @brief Compute `WCAG 2.1` contrast ratio in milli-units (`1000` to `21000`).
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

    /// @brief Validate border width, opacity, contrast floor, and zero-motion rules in `profile`.
    /// @param profile Candidate decoration theme profile.
    /// @return True when contrast, opacity, and transition constraints pass.
    [[nodiscard]] static constexpr bool validateProfile(const ThemeProfile& profile) noexcept
    {
        const wm::SsdChromeMetrics& m = profile.metrics;
        const bool modeValid
            = (profile.mode == ThemeMode::Standard) || (profile.mode == ThemeMode::HighContrastZeroMotion);
        if ((!modeValid) || (m.borderWidthPx == 0U) || (m.titleHeightPx == 0U) || (m.buttonSizePx == 0U)) {
            return false;
        }
        if (!hasOpaqueColours(m)) {
            return false;
        }
        return checkModeContrastAndMotion(profile);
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
    /// @brief Verify active and inactive border contrast plus zero-motion rules.
    /// @param profile Candidate decoration theme profile.
    /// @return True when contrast and motion limits pass for `profile.mode`.
    [[nodiscard]] static constexpr bool checkModeContrastAndMotion(const ThemeProfile& profile) noexcept
    {
        const wm::SsdChromeMetrics& m   = profile.metrics;
        const uint32_t activeContrast   = contrastRatioMilli(m.borderColour, m.activeTitleColour);
        const uint32_t inactiveContrast = contrastRatioMilli(m.borderColour, m.inactiveTitleColour);
        if (profile.mode == ThemeMode::HighContrastZeroMotion) {
            return (activeContrast >= kMinHighContrastMilli) && (inactiveContrast >= kMinHighContrastMilli)
                && (m.borderWidthPx >= 3U) && (profile.transitionDurationMs == 0U) && profile.reducedMotion;
        }
        return (activeContrast >= kMinStandardContrastMilli) && (inactiveContrast >= kMinStandardContrastMilli);
    }

    /// @brief Return true when every decoration colour carries full opacity (`0xFF`).
    /// @param m Decoration colour metrics to check.
    /// @return True when alpha bytes equal `0xFF`.
    [[nodiscard]] static constexpr bool hasOpaqueColours(const wm::SsdChromeMetrics& m) noexcept
    {
        const uint32_t combinedAlpha
            = (m.activeTitleColour & m.inactiveTitleColour & m.borderColour & m.closeColour) >> 24U;
        return combinedAlpha == 0xFFU;
    }

    /// @brief Active validated decoration theme profile.
    ThemeProfile m_active { makeHighContrastProfile() };
    /// @brief Monotonic counter incremented on each accepted update.
    uint64_t m_revision { 1ULL };
    /// @brief Cumulative count of invalid theme profiles rejected.
    uint64_t m_rejectedCount { 0ULL };
};

} // namespace dreadnought::a11y
