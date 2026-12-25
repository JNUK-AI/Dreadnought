#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

/// @brief Colour spaces, legacy `sRGB` fallback, linear-light blending, and tile calibration.
namespace dreadnought::colour {

/// @brief Unique identifier for one supported display colour space.
/// @satisfies REQ-DS-001-01
enum class ColourSpaceId : uint8_t {
    /// @brief Untagged or absent colour space metadata.
    Unspecified = 0U,
    /// @brief Standard `IEC 61966-2-1` `sRGB` colour space.
    Srgb = 1U,
    /// @brief Wide-gamut `DCI-P3` colour space with `D65` white point.
    DisplayP3 = 2U,
    /// @brief Wide-gamut `BT.2020` colour space (`REC.2020`).
    Rec2020 = 3U,
    /// @brief Linear-light `sRGB` colour space with `BT.709` primaries.
    LinearSrgb = 4U,
};

/// @brief Chromaticity primaries set paired with a colour space.
/// @satisfies REQ-DS-001-01
enum class ColourPrimaries : uint8_t {
    /// @brief Invalid or unspecified primaries.
    Invalid = 0U,
    /// @brief Standard `BT.709` primaries.
    Bt709 = 1U,
    /// @brief Wide-gamut `DCI-P3` primaries with `D65` white point.
    DciP3D65 = 2U,
    /// @brief Wide-gamut `BT.2020` primaries.
    Bt2020 = 3U,
};

/// @brief Electro-optical transfer function paired with a colour space.
/// @satisfies REQ-DS-001-01
enum class TransferFunction : uint8_t {
    /// @brief Invalid or unspecified transfer curve.
    Invalid = 0U,
    /// @brief Piecewise `IEC 61966-2-1` `sRGB` transfer curve.
    Iec61966Srgb = 1U,
    /// @brief Linear light intensity transfer curve.
    Linear = 2U,
    /// @brief Non-linear `BT.2020` transfer curve.
    Bt2020Oetf = 3U,
};

/// @brief Immutable metadata describing one valid colour space.
/// @satisfies REQ-DS-001-01
struct ColourSpaceDescriptor {
    /// @brief Canonical colour space identifier.
    ColourSpaceId id { ColourSpaceId::Unspecified };
    /// @brief Chromaticity primaries of this colour space.
    ColourPrimaries primaries { ColourPrimaries::Invalid };
    /// @brief Transfer function mapping code values to linear light.
    TransferFunction transfer { TransferFunction::Invalid };
    /// @brief True when gamut exceeds `BT.709` coverage.
    bool wideGamut { false };
};

/// @brief Return true when `space` identifies one valid concrete colour space.
/// @param space Candidate colour space identifier.
/// @return True for `Srgb`, `DisplayP3`, `Rec2020`, or `LinearSrgb`.
/// @satisfies REQ-DS-001-01
[[nodiscard]] constexpr bool isValidColourSpace(ColourSpaceId space) noexcept
{
    const uint8_t raw = static_cast<uint8_t>(space);
    return (raw >= static_cast<uint8_t>(ColourSpaceId::Srgb))
        && (raw <= static_cast<uint8_t>(ColourSpaceId::LinearSrgb));
}

/// @brief Fetch the descriptor matching one valid colour space identifier.
/// @param space Concrete colour space identifier to look up.
/// @param outDescriptor Destination descriptor populated on success.
/// @return True when `space` maps to a valid descriptor.
/// @satisfies REQ-DS-001-01
[[nodiscard]] constexpr bool descriptorForColourSpace(
    ColourSpaceId space, ColourSpaceDescriptor& outDescriptor) noexcept
{
    static constexpr std::array<ColourSpaceDescriptor, 4U> kDescriptors { {
        { ColourSpaceId::Srgb, ColourPrimaries::Bt709, TransferFunction::Iec61966Srgb, false },
        { ColourSpaceId::DisplayP3, ColourPrimaries::DciP3D65, TransferFunction::Iec61966Srgb, true },
        { ColourSpaceId::Rec2020, ColourPrimaries::Bt2020, TransferFunction::Bt2020Oetf, true },
        { ColourSpaceId::LinearSrgb, ColourPrimaries::Bt709, TransferFunction::Linear, false },
    } };

    if (!isValidColourSpace(space)) {
        outDescriptor = ColourSpaceDescriptor { };
        return false;
    }
    const size_t index = static_cast<size_t>(static_cast<uint8_t>(space) - 1U);
    outDescriptor      = kDescriptors[index];
    return true;
}

/// @brief Maximum active surfaces tracked by `SurfaceColourSpaceMap`.
/// @satisfies REQ-DS-001-01
inline constexpr size_t kMaxTrackedColourSurfaces = 64U;

/// @brief Table entry binding one surface identifier to one colour space.
/// @satisfies REQ-DS-001-01
struct SurfaceColourBinding {
    /// @brief Non-zero surface identifier owning this binding.
    uint32_t surfaceId { 0U };
    /// @brief Single assigned colour space for this surface.
    ColourSpaceId space { ColourSpaceId::Unspecified };
    /// @brief True when this table slot holds an active binding.
    bool active { false };
};

/// @brief Fixed-capacity map assigning exactly one colour space per surface.
/// @satisfies REQ-DS-001-01
class SurfaceColourSpaceMap final {
public:
    /// @brief Assign or replace the single colour space for one surface.
    /// @param surfaceId Non-zero target surface identifier.
    /// @param space Valid concrete colour space to assign.
    /// @return True when assignment succeeds within table capacity.
    [[nodiscard]] constexpr bool assignColourSpace(uint32_t surfaceId, ColourSpaceId space) noexcept
    {
        if ((surfaceId == 0U) || (!isValidColourSpace(space))) {
            return false;
        }
        size_t freeSlot = kMaxTrackedColourSurfaces;
        for (size_t i = 0U; i < kMaxTrackedColourSurfaces; ++i) {
            if ((m_slots[i].active) && (m_slots[i].surfaceId == surfaceId)) {
                m_slots[i].space = space;
                return true;
            }
            if ((!m_slots[i].active) && (freeSlot == kMaxTrackedColourSurfaces)) {
                freeSlot = i;
            }
        }
        if (freeSlot == kMaxTrackedColourSurfaces) {
            return false;
        }
        m_slots[freeSlot] = SurfaceColourBinding { surfaceId, space, true };
        ++m_activeCount;
        return true;
    }

    /// @brief Query the assigned colour space for one active surface.
    /// @param surfaceId Non-zero target surface identifier.
    /// @param outSpace Destination populated with the surface colour space.
    /// @return True when the surface holds an active binding.
    [[nodiscard]] constexpr bool queryColourSpace(uint32_t surfaceId, ColourSpaceId& outSpace) const noexcept
    {
        if (surfaceId == 0U) {
            outSpace = ColourSpaceId::Unspecified;
            return false;
        }
        for (size_t i = 0U; i < kMaxTrackedColourSurfaces; ++i) {
            if ((m_slots[i].active) && (m_slots[i].surfaceId == surfaceId)) {
                outSpace = m_slots[i].space;
                return true;
            }
        }
        outSpace = ColourSpaceId::Unspecified;
        return false;
    }

    /// @brief Remove the colour space binding for one destroyed surface.
    /// @param surfaceId Non-zero target surface identifier.
    /// @return True when an active binding existed and was removed.
    [[nodiscard]] constexpr bool removeSurface(uint32_t surfaceId) noexcept
    {
        if (surfaceId == 0U) {
            return false;
        }
        for (size_t i = 0U; i < kMaxTrackedColourSurfaces; ++i) {
            if ((m_slots[i].active) && (m_slots[i].surfaceId == surfaceId)) {
                m_slots[i] = SurfaceColourBinding { };
                --m_activeCount;
                return true;
            }
        }
        return false;
    }

    /// @brief Return the count of surfaces with an assigned colour space.
    /// @return Active surface binding count.
    [[nodiscard]] constexpr uint32_t activeCount() const noexcept
    {
        return m_activeCount;
    }

private:
    /// @brief Fixed table binding surfaces to unique colour spaces.
    std::array<SurfaceColourBinding, kMaxTrackedColourSurfaces> m_slots { };
    /// @brief Number of active surface bindings in `m_slots`.
    uint32_t m_activeCount { 0U };
};

} // namespace dreadnought::colour
