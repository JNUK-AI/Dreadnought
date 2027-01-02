#pragma once

#include "dreadnought/calibrator/OutputCalibrationMap.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

/// @brief Badge-authenticated service supervision, session survival, snapshots, and calibration retention.
namespace dreadnought::supervision {

/// @brief Pinned calibration generation snapshot retained for one active output.
/// @satisfies REQ-DS-008-05
struct PinnedOutputCalibration {
    /// @brief Non-zero display output identifier.
    uint32_t outputId { 0U };
    /// @brief Last committed monotonic calibration table generation (`>= 1`).
    calibrator::TableGeneration pinnedGeneration { 0ULL };
    /// @brief True while the default boot identity table remains pinned.
    bool isBootIdentity { true };
    /// @brief True when this slot tracks an active pinned output.
    bool active { false };
};

/// @brief Summary emitted after preserving calibration generations across `displaycal` exit.
/// @satisfies REQ-DS-008-05
struct RetentionSummary {
    /// @brief Count of outputs retaining valid committed calibration tables.
    uint32_t retainedOutputCount { 0U };
    /// @brief Monotonic calibration service disconnect epoch counter.
    uint64_t calibratorDisconnectEpoch { 0ULL };
    /// @brief True when every pinned output retained its committed table generation.
    bool allGenerationsIntact { true };
};

/// @brief Guard retaining committed per-output calibration tables across `displaycal` restarts.
/// @satisfies REQ-DS-008-05
class CalibrationRetentionGuard final {
public:
    /// @brief Pin the current committed calibration generation for `outputId`.
    /// @param map Active per-output calibration map.
    /// @param outputId Non-zero display output identifier to pin.
    /// @return True when `outputId` exists in `map` and pinned within capacity.
    [[nodiscard]] constexpr bool pinCommittedOutput(
        const calibrator::OutputCalibrationMap& map, uint32_t outputId) noexcept
    {
        calibrator::CalibrationSnapshot snap { };
        if (!map.lookupOutputTable(outputId, snap)) {
            return false;
        }
        size_t freeSlot = calibrator::kMaxCalibratedOutputs;
        for (size_t i = 0U; i < calibrator::kMaxCalibratedOutputs; ++i) {
            if ((m_pinned[i].active) && (m_pinned[i].outputId == outputId)) {
                m_pinned[i]       = PinnedOutputCalibration { outputId, snap.generation, snap.isBootIdentity, true };
                m_pinnedTables[i] = snap.table;
                return true;
            }
            if ((!m_pinned[i].active) && (freeSlot == calibrator::kMaxCalibratedOutputs)) {
                freeSlot = i;
            }
        }
        if (freeSlot == calibrator::kMaxCalibratedOutputs) {
            return false;
        }
        m_pinned[freeSlot]       = PinnedOutputCalibration { outputId, snap.generation, snap.isBootIdentity, true };
        m_pinnedTables[freeSlot] = snap.table;
        ++m_pinnedCount;
        return true;
    }

    /// @brief Remove a pinned record when the physical display output disconnects.
    /// @param outputId Non-zero display output identifier.
    /// @return True when an active pin existed and was removed.
    [[nodiscard]] constexpr bool unpinDisconnectedOutput(uint32_t outputId) noexcept
    {
        for (size_t i = 0U; i < calibrator::kMaxCalibratedOutputs; ++i) {
            if ((m_pinned[i].active) && (m_pinned[i].outputId == outputId)) {
                m_pinned[i]       = PinnedOutputCalibration { };
                m_pinnedTables[i] = colour::CalibrationLut { };
                --m_pinnedCount;
                return true;
            }
        }
        return false;
    }

    /// @brief Record a `displaycal` disconnect and verify all pinned generations survive.
    /// @param map Active per-output calibration map kept untouched in the display server.
    /// @return Summary reporting retained count, disconnect epoch, and integrity status.
    [[nodiscard]] constexpr RetentionSummary retainOnCalibratorExit(
        const calibrator::OutputCalibrationMap& map) noexcept
    {
        ++m_disconnectEpoch;
        bool intact = true;
        for (size_t i = 0U; i < calibrator::kMaxCalibratedOutputs; ++i) {
            if (!m_pinned[i].active) {
                continue;
            }
            calibrator::CalibrationSnapshot snap { };
            if ((!map.lookupOutputTable(m_pinned[i].outputId, snap))
                || (snap.generation < m_pinned[i].pinnedGeneration)) {
                intact = false;
            } else {
                m_pinned[i].pinnedGeneration = snap.generation;
                m_pinned[i].isBootIdentity   = snap.isBootIdentity;
                m_pinnedTables[i]            = snap.table;
            }
        }
        return RetentionSummary { m_pinnedCount, m_disconnectEpoch, intact };
    }

    /// @brief Confirm that no pinned output reverted or disappeared after restart.
    /// @param map Active per-output calibration map after `displaycal` reconnects.
    /// @return True when every pinned output retains generation `>= pinnedGeneration`.
    [[nodiscard]] constexpr bool verifyRetentionAfterRestart(const calibrator::OutputCalibrationMap& map) const noexcept
    {
        for (size_t i = 0U; i < calibrator::kMaxCalibratedOutputs; ++i) {
            if (!m_pinned[i].active) {
                continue;
            }
            calibrator::CalibrationSnapshot snap { };
            if ((!map.lookupOutputTable(m_pinned[i].outputId, snap))
                || (snap.generation < m_pinned[i].pinnedGeneration)) {
                return false;
            }
        }
        return true;
    }

    /// @brief Read pinned generation metadata for one output identifier.
    /// @param outputId Non-zero display output identifier.
    /// @param outPinned Destination pinned record populated on success.
    /// @return True when `outputId` holds an active pin.
    [[nodiscard]] constexpr bool inspectPinnedOutput(
        uint32_t outputId, PinnedOutputCalibration& outPinned) const noexcept
    {
        for (size_t i = 0U; i < calibrator::kMaxCalibratedOutputs; ++i) {
            if ((m_pinned[i].active) && (m_pinned[i].outputId == outputId)) {
                outPinned = m_pinned[i];
                return true;
            }
        }
        outPinned = PinnedOutputCalibration { };
        return false;
    }

    /// @brief Restore any missing or reverted pinned output calibration tables.
    /// @param map Target per-output calibration map receiving restored tables.
    /// @param authority Configured `displaycal` authority guard.
    /// @param credentials Authorised calibrator badge and capability pair.
    /// @return Number of outputs restored from pinned snapshots.
    [[nodiscard]] constexpr uint32_t restorePinnedOutputs(calibrator::OutputCalibrationMap& map,
        calibrator::CalibrationAuthority& authority,
        const calibrator::CalibratorCredentials& credentials) const noexcept
    {
        uint32_t restored = 0U;
        for (size_t i = 0U; i < calibrator::kMaxCalibratedOutputs; ++i) {
            if (!m_pinned[i].active) {
                continue;
            }
            calibrator::CalibrationSnapshot snap { };
            const bool present = map.lookupOutputTable(m_pinned[i].outputId, snap);
            if ((!present) || (snap.generation < m_pinned[i].pinnedGeneration)) {
                if (map.bindOutputTable(m_pinned[i].outputId, authority, credentials, m_pinnedTables[i])) {
                    ++restored;
                }
            }
        }
        return restored;
    }

    /// @brief Return count of active pinned output calibration entries.
    /// @return Pinned output count bounded by `kMaxCalibratedOutputs`.
    [[nodiscard]] constexpr uint32_t pinnedCount() const noexcept
    {
        return m_pinnedCount;
    }

    /// @brief Return cumulative count of `displaycal` disconnect epochs observed.
    /// @return Disconnect epoch counter.
    [[nodiscard]] constexpr uint64_t disconnectEpoch() const noexcept
    {
        return m_disconnectEpoch;
    }

private:
    /// @brief Fixed array retaining pinned calibration generations per output.
    std::array<PinnedOutputCalibration, calibrator::kMaxCalibratedOutputs> m_pinned { };
    /// @brief Fixed array storing pinned calibration table payloads per output.
    std::array<colour::CalibrationLut, calibrator::kMaxCalibratedOutputs> m_pinnedTables { };
    /// @brief Active pinned output count.
    uint32_t m_pinnedCount { 0U };
    /// @brief Monotonic counter incremented on every `retainOnCalibratorExit`.
    uint64_t m_disconnectEpoch { 0ULL };
};

/// @brief Delegate calibration retention verification across `displaycal` exit to `guard`.
/// @param guard Active calibration retention guard.
/// @param map Active per-output calibration map held inside the display server.
/// @return Summary reporting retained count, disconnect epoch, and integrity status.
/// @satisfies REQ-DS-008-05
[[nodiscard]] constexpr RetentionSummary retainOnCalibratorExit(
    CalibrationRetentionGuard& guard, const calibrator::OutputCalibrationMap& map) noexcept
{
    return guard.retainOnCalibratorExit(map);
}

} // namespace dreadnought::supervision
