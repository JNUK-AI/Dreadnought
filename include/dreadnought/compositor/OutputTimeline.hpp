#pragma once

#include "dreadnought/proto/OutputGeometryWire.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

/// @brief Tear-free swapchain leases, off-screen composition, `VBlank` flips, and multi-output clipping.
namespace dreadnought::compositor {

/// @brief Maximum connected display outputs with independent `VBlank` timelines.
/// @satisfies REQ-DS-005-05
inline constexpr size_t kMaxTimelineOutputs = 8U;

/// @brief Nanoseconds in one second for integer `VBlank` period maths.
/// @satisfies REQ-DS-005-05
inline constexpr uint64_t kNanosecondsPerSecond = 1000000000ULL;

/// @brief Configuration registering one output clock and its disjoint backbuffer pair.
/// @satisfies REQ-DS-005-05
struct OutputClockConfig {
    /// @brief Non-zero stable display output identifier.
    uint32_t outputId { 0U };
    /// @brief Vertical refresh frequency in hertz (`24..480`).
    uint32_t refreshHz { 60U };
    /// @brief First off-screen backbuffer identifier owned by this output.
    uint32_t backbufferIdA { 0U };
    /// @brief Second off-screen backbuffer identifier owned by this output.
    uint32_t backbufferIdB { 0U };
};

/// @brief Independent per-output `VBlank` phase and active backbuffer slot state.
/// @satisfies REQ-DS-005-05
struct OutputClockState {
    /// @brief Non-zero stable display output identifier.
    uint32_t outputId { 0U };
    /// @brief Vertical refresh frequency in hertz.
    uint32_t refreshHz { 60U };
    /// @brief Nominal period between `VBlank` edges in nanoseconds.
    uint64_t periodNs { 16666666ULL };
    /// @brief Next expected `VBlank` deadline timestamp in nanoseconds.
    uint64_t nextVBlankNs { 0ULL };
    /// @brief Monotonic vertical-blanking tick counter for this output.
    uint64_t vblankSequence { 0ULL };
    /// @brief Disjoint pair of backbuffer identifiers assigned to this output.
    std::array<uint32_t, 2U> backbufferIds { 0U, 0U };
    /// @brief Index (`0` or `1`) of the currently staged off-screen backbuffer.
    uint8_t activeSlot { 0U };
    /// @brief True when this table slot tracks an active output timeline.
    bool active { false };
};

/// @brief Scheduler driving independent backbuffers and `VBlank` clocks across outputs.
/// @satisfies REQ-DS-005-05
class OutputTimeline final {
public:
    /// @brief Configure one output clock while enforcing disjoint backbuffer ownership.
    /// @param config Output identifier, refresh rate, and distinct backbuffer pair.
    /// @param initialTimeNs Starting monotonic timestamp in nanoseconds.
    /// @return True when registered cleanly within `kMaxTimelineOutputs`.
    [[nodiscard]] constexpr bool configureOutput(const OutputClockConfig& config, uint64_t initialTimeNs) noexcept
    {
        if (!isConfigValid(config)) {
            return false;
        }
        size_t freeSlot = kMaxTimelineOutputs;
        for (size_t i = 0U; i < kMaxTimelineOutputs; ++i) {
            if (!m_outputs[i].active) {
                if (freeSlot == kMaxTimelineOutputs) {
                    freeSlot = i;
                }
                continue;
            }
            if ((m_outputs[i].outputId == config.outputId) || hasBufferCollision(m_outputs[i], config)) {
                return false;
            }
        }
        if (freeSlot == kMaxTimelineOutputs) {
            return false;
        }
        const uint64_t period = kNanosecondsPerSecond / static_cast<uint64_t>(config.refreshHz);
        const uint64_t nextNs = (initialTimeNs > (UINT64_MAX - period)) ? UINT64_MAX : (initialTimeNs + period);
        m_outputs[freeSlot]   = OutputClockState {
            config.outputId,
            config.refreshHz,
            period,
            nextNs,
            0ULL,
            { config.backbufferIdA, config.backbufferIdB },
            0U,
            true,
        };
        ++m_activeOutputCount;
        return true;
    }

    /// @brief Remove one disconnected output timeline and release its backbuffer IDs.
    /// @param outputId Non-zero identifier of the disconnected output.
    /// @return True when an active timeline existed and was cleared.
    [[nodiscard]] constexpr bool removeOutput(uint32_t outputId) noexcept
    {
        const size_t idx = findSlot(outputId);
        if (idx == kMaxTimelineOutputs) {
            return false;
        }
        m_outputs[idx] = OutputClockState { };
        --m_activeOutputCount;
        return true;
    }

    /// @brief Advance one output clock to `nowNs` without disturbing any other output.
    /// @param outputId Non-zero target display output identifier.
    /// @param nowNs Current monotonic timestamp in nanoseconds.
    /// @param outFired True when at least one `VBlank` boundary elapsed.
    /// @return True when `outputId` exists inside the timeline table.
    [[nodiscard]] constexpr bool advanceOutputClock(uint32_t outputId, uint64_t nowNs, bool& outFired) noexcept
    {
        outFired         = false;
        const size_t idx = findSlot(outputId);
        if (idx == kMaxTimelineOutputs) {
            return false;
        }
        OutputClockState& state = m_outputs[idx];
        if (nowNs >= state.nextVBlankNs) {
            const uint64_t delta   = nowNs - state.nextVBlankNs;
            const uint64_t ticks   = (delta / state.periodNs) + 1ULL;
            const uint64_t maxStep = (UINT64_MAX - state.nextVBlankNs) / state.periodNs;
            state.vblankSequence += ticks;
            state.nextVBlankNs = (ticks > maxStep) ? UINT64_MAX : (state.nextVBlankNs + (ticks * state.periodNs));
            state.activeSlot   = static_cast<uint8_t>((state.activeSlot == 0U) ? 1U : 0U);
            outFired           = true;
        }
        return true;
    }

    /// @brief Return the currently selected off-screen staging backbuffer for `outputId`.
    /// @param outputId Non-zero target display output identifier.
    /// @return Backbuffer identifier, or zero when `outputId` is inactive.
    [[nodiscard]] constexpr uint32_t stagingBackbufferId(uint32_t outputId) const noexcept
    {
        const size_t idx = findSlot(outputId);
        if (idx == kMaxTimelineOutputs) {
            return 0U;
        }
        return m_outputs[idx].backbufferIds[m_outputs[idx].activeSlot];
    }

    /// @brief Copy current clock state for one active display output.
    /// @param outputId Non-zero target display output identifier.
    /// @param outState Destination state record populated on success.
    /// @return True when `outputId` holds an active timeline.
    [[nodiscard]] constexpr bool queryClock(uint32_t outputId, OutputClockState& outState) const noexcept
    {
        const size_t idx = findSlot(outputId);
        if (idx == kMaxTimelineOutputs) {
            outState = OutputClockState { };
            return false;
        }
        outState = m_outputs[idx];
        return true;
    }

    /// @brief Return count of active independent output timelines.
    /// @return Active output count bounded by `kMaxTimelineOutputs`.
    [[nodiscard]] constexpr uint32_t activeOutputCount() const noexcept
    {
        return m_activeOutputCount;
    }

private:
    /// @brief Validate identifier, refresh rate bounds, and pair distinctness.
    /// @param config Candidate output clock configuration.
    /// @return True when all fields are valid and buffer IDs differ.
    [[nodiscard]] static constexpr bool isConfigValid(const OutputClockConfig& config) noexcept
    {
        if ((config.outputId == 0U) || (config.backbufferIdA == 0U) || (config.backbufferIdB == 0U)) {
            return false;
        }
        if (config.backbufferIdA == config.backbufferIdB) {
            return false;
        }
        return (config.refreshHz >= proto::kMinRefreshHz) && (config.refreshHz <= proto::kMaxRefreshHz);
    }

    /// @brief Test if `config` reuses any backbuffer owned by `existing`.
    /// @param existing Active output clock entry.
    /// @param config Candidate output clock configuration.
    /// @return True when either candidate buffer collides with `existing`.
    [[nodiscard]] static constexpr bool hasBufferCollision(
        const OutputClockState& existing, const OutputClockConfig& config) noexcept
    {
        const uint32_t a = existing.backbufferIds[0];
        const uint32_t b = existing.backbufferIds[1];
        return (config.backbufferIdA == a) || (config.backbufferIdA == b) || (config.backbufferIdB == a)
            || (config.backbufferIdB == b);
    }

    /// @brief Return slot index for `outputId`, or `kMaxTimelineOutputs` when absent.
    /// @param outputId Identifier to locate.
    /// @return Slot index or sentinel capacity value.
    [[nodiscard]] constexpr size_t findSlot(uint32_t outputId) const noexcept
    {
        if (outputId == 0U) {
            return kMaxTimelineOutputs;
        }
        for (size_t i = 0U; i < kMaxTimelineOutputs; ++i) {
            if ((m_outputs[i].active) && (m_outputs[i].outputId == outputId)) {
                return i;
            }
        }
        return kMaxTimelineOutputs;
    }

    /// @brief Fixed array storing independent per-output `VBlank` clocks.
    std::array<OutputClockState, kMaxTimelineOutputs> m_outputs { };
    /// @brief Active output count inside `m_outputs`.
    uint32_t m_activeOutputCount { 0U };
};

/// @brief Delegate one per-output `VBlank` clock advance to `timeline`.
/// @param timeline Active output timeline coordinator.
/// @param outputId Non-zero target display output identifier.
/// @param nowNs Current monotonic timestamp in nanoseconds.
/// @param outFired True when at least one `VBlank` boundary elapsed.
/// @return True when `outputId` exists in `timeline`.
/// @satisfies REQ-DS-005-05
[[nodiscard]] constexpr bool advanceOutputClock(
    OutputTimeline& timeline, uint32_t outputId, uint64_t nowNs, bool& outFired) noexcept
{
    return timeline.advanceOutputClock(outputId, nowNs, outFired);
}

} // namespace dreadnought::compositor
