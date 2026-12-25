#pragma once

#include "dreadnought/calibrator/CalibrationTableStore.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

/// @brief Badge-authenticated calibration authority, table store, and per-output bindings.
namespace dreadnought::calibrator {

/// @brief Maximum connected display outputs holding independent calibration tables.
/// @satisfies REQ-DS-001-07
inline constexpr size_t kMaxCalibratedOutputs = 8U;

/// @brief Isolated calibration slot bound to one connected output identifier.
/// @satisfies REQ-DS-001-07
struct OutputCalibrationSlot {
    /// @brief Non-zero display output identifier.
    uint32_t outputId { 0U };
    /// @brief True when this slot tracks an active output binding.
    bool bound { false };
    /// @brief Independent calibration table store for this output.
    CalibrationTableStore store { };
};

/// @brief Per-output map isolating calibration tables across connected monitors.
/// @satisfies REQ-DS-001-07
class OutputCalibrationMap final {
public:
    /// @brief Register one output with a fresh boot-identity calibration table.
    /// @param outputId Non-zero display output identifier.
    /// @return True when registered or already present within capacity.
    [[nodiscard]] constexpr bool registerOutput(uint32_t outputId) noexcept
    {
        if (outputId == 0U) {
            return false;
        }
        size_t freeSlot = kMaxCalibratedOutputs;
        for (size_t i = 0U; i < kMaxCalibratedOutputs; ++i) {
            if ((m_slots[i].bound) && (m_slots[i].outputId == outputId)) {
                return true;
            }
            if ((!m_slots[i].bound) && (freeSlot == kMaxCalibratedOutputs)) {
                freeSlot = i;
            }
        }
        if (freeSlot == kMaxCalibratedOutputs) {
            return false;
        }
        m_slots[freeSlot] = OutputCalibrationSlot { outputId, true, CalibrationTableStore { } };
        ++m_boundCount;
        return true;
    }

    /// @brief Bind or replace the calibration table for one output identifier.
    /// @param outputId Non-zero display output identifier.
    /// @param authority Configured `displaycal` authority guard.
    /// @param credentials Caller badge and calibrator capability descriptor.
    /// @param table Candidate calibration payload for `outputId`.
    /// @return True when `outputId` updates without modifying other outputs.
    [[nodiscard]] constexpr bool bindOutputTable(uint32_t outputId, CalibrationAuthority& authority,
        const CalibratorCredentials& credentials, const colour::CalibrationLut& table) noexcept
    {
        if (outputId == 0U) {
            return false;
        }
        size_t freeSlot = kMaxCalibratedOutputs;
        for (size_t i = 0U; i < kMaxCalibratedOutputs; ++i) {
            if ((m_slots[i].bound) && (m_slots[i].outputId == outputId)) {
                return m_slots[i].store.replaceTable(authority, credentials, table);
            }
            if ((!m_slots[i].bound) && (freeSlot == kMaxCalibratedOutputs)) {
                freeSlot = i;
            }
        }
        if (freeSlot == kMaxCalibratedOutputs) {
            return false;
        }
        CalibrationTableStore candidate { };
        if (!candidate.replaceTable(authority, credentials, table)) {
            return false;
        }
        m_slots[freeSlot] = OutputCalibrationSlot { outputId, true, candidate };
        ++m_boundCount;
        return true;
    }

    /// @brief Capture a snapshot of the calibration table bound to `outputId`.
    /// @param outputId Non-zero display output identifier.
    /// @param outSnapshot Destination snapshot populated on success.
    /// @return True when `outputId` holds an active binding.
    [[nodiscard]] constexpr bool lookupOutputTable(uint32_t outputId, CalibrationSnapshot& outSnapshot) const noexcept
    {
        if (outputId == 0U) {
            return false;
        }
        for (size_t i = 0U; i < kMaxCalibratedOutputs; ++i) {
            if ((m_slots[i].bound) && (m_slots[i].outputId == outputId)) {
                outSnapshot = m_slots[i].store.snapshot();
                return true;
            }
        }
        return false;
    }

    /// @brief Remove the calibration binding for one disconnected output.
    /// @param outputId Non-zero display output identifier.
    /// @return True when an active binding existed and was cleared.
    [[nodiscard]] constexpr bool clearOutputTable(uint32_t outputId) noexcept
    {
        if (outputId == 0U) {
            return false;
        }
        for (size_t i = 0U; i < kMaxCalibratedOutputs; ++i) {
            if ((m_slots[i].bound) && (m_slots[i].outputId == outputId)) {
                m_slots[i] = OutputCalibrationSlot { };
                --m_boundCount;
                return true;
            }
        }
        return false;
    }

    /// @brief Return the number of outputs holding active calibration bindings.
    /// @return Active bound output count in `[0, 8]`.
    [[nodiscard]] constexpr uint32_t boundCount() const noexcept
    {
        return m_boundCount;
    }

private:
    /// @brief Fixed table holding isolated per-output calibration stores.
    std::array<OutputCalibrationSlot, kMaxCalibratedOutputs> m_slots { };
    /// @brief Number of active bound output entries.
    uint32_t m_boundCount { 0U };
};

/// @brief Delegate one per-output calibration table bind to `map`.
/// @param map Target per-output calibration map.
/// @param outputId Non-zero display output identifier.
/// @param authority Configured `displaycal` authority guard.
/// @param credentials Caller badge and calibrator capability descriptor.
/// @param table Candidate calibration payload.
/// @return True when binding succeeds for `outputId`.
/// @satisfies REQ-DS-001-07
[[nodiscard]] constexpr bool bindOutputTable(OutputCalibrationMap& map, uint32_t outputId,
    CalibrationAuthority& authority, const CalibratorCredentials& credentials,
    const colour::CalibrationLut& table) noexcept
{
    return map.bindOutputTable(outputId, authority, credentials, table);
}

/// @brief Delegate one per-output calibration snapshot lookup to `map`.
/// @param map Source per-output calibration map.
/// @param outputId Non-zero display output identifier.
/// @param outSnapshot Destination snapshot populated on success.
/// @return True when `outputId` holds an active binding.
/// @satisfies REQ-DS-001-07
[[nodiscard]] constexpr bool lookupOutputTable(
    const OutputCalibrationMap& map, uint32_t outputId, CalibrationSnapshot& outSnapshot) noexcept
{
    return map.lookupOutputTable(outputId, outSnapshot);
}

/// @brief Delegate one per-output binding removal to `map`.
/// @param map Target per-output calibration map.
/// @param outputId Non-zero display output identifier.
/// @return True when an active binding existed and was cleared.
/// @satisfies REQ-DS-001-07
[[nodiscard]] constexpr bool clearOutputTable(OutputCalibrationMap& map, uint32_t outputId) noexcept
{
    return map.clearOutputTable(outputId);
}

} // namespace dreadnought::calibrator
