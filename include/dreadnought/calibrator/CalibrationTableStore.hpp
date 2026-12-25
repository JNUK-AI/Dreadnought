#pragma once

#include "dreadnought/calibrator/CalibrationAuthority.hpp"
#include "dreadnought/colour/CalibrationPipeline.hpp"

#include <cstddef>
#include <cstdint>

/// @brief Badge-authenticated calibration authority, table store, and per-output bindings.
namespace dreadnought::calibrator {

/// @brief Monotonic version identifier assigned to each committed calibration table.
/// @satisfies REQ-DS-001-06
using TableGeneration = uint64_t;

/// @brief Required byte length of one complete calibration table payload.
/// @satisfies REQ-DS-001-06
inline constexpr uint32_t kExpectedLutPayloadBytes = 2816U;

/// @brief Build a neutral identity calibration table for non-blocking startup.
/// @return Valid identity `CalibrationLut` leaving all colour channels unchanged.
/// @satisfies REQ-DS-001-06
[[nodiscard]] constexpr colour::CalibrationLut makeIdentityTable() noexcept
{
    colour::CalibrationLut table { };
    table.magic           = colour::kCalibrationLutMagic;
    table.vcgtEntries     = colour::kVcgtEntryCount;
    table.gridDimension3d = colour::kLut3dGridDim;
    table.payloadBytes    = kExpectedLutPayloadBytes;
    for (size_t i = 0U; i < colour::kVcgtEntryCount; ++i) {
        const uint8_t value = static_cast<uint8_t>(i);
        table.vcgtRed[i]    = value;
        table.vcgtGreen[i]  = value;
        table.vcgtBlue[i]   = value;
    }
    return table;
}

/// @brief Validate header fields and `3D` `LUT` delta sentinels in `table`.
/// @param table Candidate calibration payload to inspect.
/// @return True when header dimensions, byte length, and lattice deltas are valid.
/// @satisfies REQ-DS-001-06
[[nodiscard]] constexpr bool validateCalibrationTable(const colour::CalibrationLut& table) noexcept
{
    if ((table.magic != colour::kCalibrationLutMagic) || (table.vcgtEntries != colour::kVcgtEntryCount)
        || (table.gridDimension3d != colour::kLut3dGridDim) || (table.payloadBytes != kExpectedLutPayloadBytes)) {
        return false;
    }
    for (size_t i = 0U; i < table.lut3dNodes.size(); ++i) {
        const colour::Lut3dDelta node = table.lut3dNodes[i];
        if ((node.dr == -128) || (node.dg == -128) || (node.db == -128) || (node.reserved != 0)) {
            return false;
        }
    }
    return true;
}

/// @brief Immutable point-in-time snapshot taken once per output frame.
/// @satisfies REQ-DS-001-06
struct CalibrationSnapshot {
    /// @brief Monotonic generation number identifying this table revision.
    TableGeneration generation { 1ULL };
    /// @brief True while the default boot identity table remains active.
    bool isBootIdentity { true };
    /// @brief Complete calibration payload snapshotted for frame rendering.
    colour::CalibrationLut table { };
};

/// @brief Caller badge and capability pair supplied for live table replacement.
/// @satisfies REQ-DS-001-06
struct CalibratorCredentials {
    /// @brief Authenticated kernel-stamped badge identifier.
    uint64_t callerBadge { 0ULL };
    /// @brief Calibrator capability descriptor held by the caller.
    isolation::CapabilityDescriptor capability { };
};

/// @brief Store booting with an identity table and supporting live authenticated swaps.
/// @satisfies REQ-DS-001-06
class CalibrationTableStore final {
public:
    /// @brief Construct a store preloaded with the boot identity table (`gen = 1`).
    constexpr CalibrationTableStore() noexcept
        : m_activeTable(makeIdentityTable())
    {
    }

    /// @brief Atomically replace the active table after authority and payload checks.
    /// @param authority Configured `displaycal` authority guard.
    /// @param credentials Caller badge and calibrator capability descriptor.
    /// @param nextTable Candidate replacement calibration payload.
    /// @return True when the replacement commits and increments generation.
    [[nodiscard]] constexpr bool replaceTable(CalibrationAuthority& authority, const CalibratorCredentials& credentials,
        const colour::CalibrationLut& nextTable) noexcept
    {
        const CalibratorDecision decision
            = authority.authoriseTableUpdate(credentials.callerBadge, credentials.capability);
        if ((decision != CalibratorDecision::Authorised) || (!validateCalibrationTable(nextTable))) {
            ++m_rejectedCount;
            return false;
        }
        m_activeTable    = nextTable;
        m_isBootIdentity = false;
        ++m_generation;
        return true;
    }

    /// @brief Capture a consistent snapshot for one frame calibration pass.
    /// @return Snapshot containing active generation, boot flag, and table copy.
    [[nodiscard]] constexpr CalibrationSnapshot snapshot() const noexcept
    {
        return CalibrationSnapshot { m_generation, m_isBootIdentity, m_activeTable };
    }

    /// @brief Return a read-only reference to the active calibration table.
    /// @return Currently active calibration table.
    [[nodiscard]] constexpr const colour::CalibrationLut& activeTable() const noexcept
    {
        return m_activeTable;
    }

    /// @brief Return the active monotonic table generation identifier.
    /// @return Non-zero generation count starting at `1`.
    [[nodiscard]] constexpr TableGeneration generation() const noexcept
    {
        return m_generation;
    }

    /// @brief Return true while the initial boot identity table remains active.
    /// @return True before the first accepted live replacement.
    [[nodiscard]] constexpr bool isBootIdentity() const noexcept
    {
        return m_isBootIdentity;
    }

    /// @brief Return the count of rejected replacement attempts.
    /// @return Cumulative count of unauthorised or corrupt replacements.
    [[nodiscard]] constexpr uint32_t rejectedCount() const noexcept
    {
        return m_rejectedCount;
    }

private:
    /// @brief Active calibration table returned in frame snapshots.
    colour::CalibrationLut m_activeTable { };
    /// @brief Monotonic active table generation starting at `1`.
    TableGeneration m_generation { 1ULL };
    /// @brief True while the default boot identity table remains active.
    bool m_isBootIdentity { true };
    /// @brief Cumulative count of rejected replacement payloads.
    uint32_t m_rejectedCount { 0U };
};

/// @brief Delegate one live table replacement request to `store`.
/// @param store Target calibration table store.
/// @param authority Configured `displaycal` authority guard.
/// @param credentials Caller badge and calibrator capability descriptor.
/// @param nextTable Candidate replacement calibration payload.
/// @return True when replacement commits cleanly.
/// @satisfies REQ-DS-001-06
[[nodiscard]] constexpr bool replaceTable(CalibrationTableStore& store, CalibrationAuthority& authority,
    const CalibratorCredentials& credentials, const colour::CalibrationLut& nextTable) noexcept
{
    return store.replaceTable(authority, credentials, nextTable);
}

} // namespace dreadnought::calibrator
