#pragma once

#include "dreadnought/colour/ColourSpace.hpp"

#include <cstdint>

/// @brief Colour spaces, legacy `sRGB` fallback, linear-light blending, and tile calibration.
namespace dreadnought::colour {

/// @brief Default colour space assigned to untagged legacy client surfaces.
/// @satisfies REQ-DS-001-04
inline constexpr ColourSpaceId kDefaultLegacyColourSpace = ColourSpaceId::Srgb;

/// @brief Outcome of resolving requested surface colour metadata.
/// @satisfies REQ-DS-001-04
enum class ColourResolutionStatus : uint8_t {
    /// @brief Explicit valid colour space tag accepted.
    AssignedExplicit = 0U,
    /// @brief Missing or unspecified tag mapped to default `sRGB`.
    AssignedLegacySrgb = 1U,
    /// @brief Explicit unknown tag rejected fail closed.
    RejectedInvalidTag = 2U,
};

/// @brief Resolved colour space and provenance for one surface.
/// @satisfies REQ-DS-001-04
struct ResolvedSurfaceColour {
    /// @brief Final concrete colour space, or `Unspecified` on rejection.
    ColourSpaceId space { kDefaultLegacyColourSpace };
    /// @brief Resolution status code describing the decision.
    ColourResolutionStatus status { ColourResolutionStatus::AssignedLegacySrgb };
    /// @brief True when legacy `sRGB` fallback supplied the colour space.
    bool usedFallback { true };
};

/// @brief Resolve surface colour metadata using `IEC 61966-2-1` `sRGB` fallback.
/// @param requestedSpace Colour space identifier supplied by the client.
/// @param hasExplicitTag True when the client attached a colour space tag.
/// @param outResolved Destination populated with the resolution result.
/// @return True when resolution yields a valid concrete colour space.
/// @satisfies REQ-DS-001-04
[[nodiscard]] constexpr bool resolveSurfaceColourSpace(
    ColourSpaceId requestedSpace, bool hasExplicitTag, ResolvedSurfaceColour& outResolved) noexcept
{
    if ((!hasExplicitTag) || (requestedSpace == ColourSpaceId::Unspecified)) {
        outResolved = ResolvedSurfaceColour {
            kDefaultLegacyColourSpace,
            ColourResolutionStatus::AssignedLegacySrgb,
            true,
        };
        return true;
    } else if (isValidColourSpace(requestedSpace)) {
        outResolved = ResolvedSurfaceColour {
            requestedSpace,
            ColourResolutionStatus::AssignedExplicit,
            false,
        };
        return true;
    } else {
        outResolved = ResolvedSurfaceColour {
            ColourSpaceId::Unspecified,
            ColourResolutionStatus::RejectedInvalidTag,
            false,
        };
        return false;
    }
}

/// @brief Resolve colour metadata and bind the resulting space inside `map`.
/// @param map Target surface colour space map.
/// @param surfaceId Non-zero target surface identifier.
/// @param requestedSpace Colour space identifier supplied by the client.
/// @param hasExplicitTag True when the client attached a colour space tag.
/// @return True when resolution and binding both succeed.
/// @satisfies REQ-DS-001-04
[[nodiscard]] constexpr bool applySurfaceColourWithFallback(
    SurfaceColourSpaceMap& map, uint32_t surfaceId, ColourSpaceId requestedSpace, bool hasExplicitTag) noexcept
{
    ResolvedSurfaceColour resolved { };
    if (!resolveSurfaceColourSpace(requestedSpace, hasExplicitTag, resolved)) {
        return false;
    }
    return map.assignColourSpace(surfaceId, resolved.space);
}

} // namespace dreadnought::colour
