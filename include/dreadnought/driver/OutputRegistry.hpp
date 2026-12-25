#pragma once

#include "dreadnought/proto/OutputGeometryWire.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

/// @brief Ring-3 scanout backend contracts, framebuffer driver, and output registry.
namespace dreadnought::driver {

/// @brief Maximum concurrent display outputs tracked by `OutputRegistry`.
/// @satisfies REQ-DS-004-07
inline constexpr size_t kMaxOutputs = 8U;

/// @brief Maximum queued topology hotplug events before back-pressure rejection.
/// @satisfies REQ-DS-004-07
inline constexpr size_t kMaxTopologyEvents = 16U;

/// @brief Kind of display output hotplug topology change.
/// @satisfies REQ-DS-004-07
enum class TopologyEventKind : uint8_t {
    /// @brief A new display output connected to the registry.
    Connected = 0U,
    /// @brief A previously connected display output disconnected.
    Removed = 1U,
};

/// @brief Status code returned by `OutputRegistry` mutations.
/// @satisfies REQ-DS-004-07
enum class RegistryStatus : uint8_t {
    /// @brief Operation completed cleanly.
    Ok = 0U,
    /// @brief Output descriptor failed geometry validation.
    InvalidOutput = 1U,
    /// @brief Output identifier already exists in the registry.
    DuplicateOutput = 2U,
    /// @brief Requested output identifier is not connected.
    UnknownOutput = 3U,
    /// @brief Connected output table reached `kMaxOutputs`.
    CapacityExhausted = 4U,
    /// @brief Topology event queue reached `kMaxTopologyEvents`.
    EventQueueFull = 5U,
};

/// @brief Metadata record for one connected display output.
/// @satisfies REQ-DS-004-07
struct OutputDescriptor {
    /// @brief Validated wire mode descriptor including output identifier.
    proto::OutputModeWire mode { };
    /// @brief Monotonic connection generation number.
    uint64_t generation { 0ULL };
    /// @brief True when this table slot holds an active output.
    bool connected { false };
};

/// @brief Topology event emitted whenever a monitor connects or disconnects.
/// @satisfies REQ-DS-004-07
struct OutputTopologyEvent {
    /// @brief Output identifier affected by the topology change.
    uint32_t outputId { 0U };
    /// @brief Connection or removal event kind.
    TopologyEventKind kind { TopologyEventKind::Connected };
    /// @brief Generation tag associated with the affected output.
    uint64_t generation { 0ULL };
};

/// @brief Bounded registry tracking connected outputs and hotplug topology events.
/// @satisfies REQ-DS-004-07
class OutputRegistry final {
public:
    /// @brief Construct an empty output registry.
    constexpr OutputRegistry() noexcept = default;

    /// @brief Register one newly connected display output and enqueue a topology event.
    /// @param mode Validated output mode descriptor.
    /// @return `RegistryStatus::Ok` on success, or an explicit rejection code.
    [[nodiscard]] constexpr RegistryStatus connectOutput(const proto::OutputModeWire& mode) noexcept
    {
        if (!proto::validateOutputMode(mode)) {
            return RegistryStatus::InvalidOutput;
        }
        if (m_eventCount >= kMaxTopologyEvents) {
            return RegistryStatus::EventQueueFull;
        }
        if (findIndex(mode.outputId) < kMaxOutputs) {
            return RegistryStatus::DuplicateOutput;
        }
        const size_t freeIdx = findFreeIndex();
        if (freeIdx >= kMaxOutputs) {
            return RegistryStatus::CapacityExhausted;
        }
        ++m_nextGeneration;
        m_outputs[freeIdx] = OutputDescriptor { mode, m_nextGeneration, true };
        ++m_connectedCount;
        enqueueEvent(OutputTopologyEvent { mode.outputId, TopologyEventKind::Connected, m_nextGeneration });
        return RegistryStatus::Ok;
    }

    /// @brief Disconnect one active display output and enqueue a removal event.
    /// @param outputId Non-zero identifier of the monitor to remove.
    /// @return `RegistryStatus::Ok` on success, or an explicit rejection code.
    [[nodiscard]] constexpr RegistryStatus removeOutput(uint32_t outputId) noexcept
    {
        if (m_eventCount >= kMaxTopologyEvents) {
            return RegistryStatus::EventQueueFull;
        }
        const size_t idx = findIndex(outputId);
        if (idx >= kMaxOutputs) {
            return RegistryStatus::UnknownOutput;
        }
        const uint64_t gen = m_outputs[idx].generation;
        m_outputs[idx]     = OutputDescriptor { };
        --m_connectedCount;
        enqueueEvent(OutputTopologyEvent { outputId, TopologyEventKind::Removed, gen });
        return RegistryStatus::Ok;
    }

    /// @brief Look up one connected output descriptor by identifier.
    /// @param outputId Identifier of the output to inspect.
    /// @param outDescriptor Destination record written when found.
    /// @return True when the output is connected.
    [[nodiscard]] constexpr bool findOutput(uint32_t outputId, OutputDescriptor& outDescriptor) const noexcept
    {
        const size_t idx = findIndex(outputId);
        if (idx >= kMaxOutputs) {
            return false;
        }
        outDescriptor = m_outputs[idx];
        return true;
    }

    /// @brief Pop the oldest pending topology event in first-in first-out order.
    /// @param outEvent Destination event record written when available.
    /// @return True when an event was dequeued.
    [[nodiscard]] constexpr bool popEvent(OutputTopologyEvent& outEvent) noexcept
    {
        if (m_eventCount == 0U) {
            return false;
        }
        outEvent    = m_events[m_eventHead];
        m_eventHead = (m_eventHead + 1U) % kMaxTopologyEvents;
        --m_eventCount;
        return true;
    }

    /// @brief Return count of currently connected display outputs.
    /// @return Active output count bounded by `kMaxOutputs`.
    [[nodiscard]] constexpr size_t connectedCount() const noexcept
    {
        return m_connectedCount;
    }

    /// @brief Return count of queued topology events awaiting consumption.
    /// @return Pending event count bounded by `kMaxTopologyEvents`.
    [[nodiscard]] constexpr size_t pendingEventCount() const noexcept
    {
        return m_eventCount;
    }

private:
    /// @brief Return slot index of outputId, or `kMaxOutputs` when absent.
    /// @param outputId Identifier to search.
    /// @return Slot index or `kMaxOutputs`.
    [[nodiscard]] constexpr size_t findIndex(uint32_t outputId) const noexcept
    {
        for (size_t i = 0U; i < kMaxOutputs; ++i) {
            if ((m_outputs[i].connected) && (m_outputs[i].mode.outputId == outputId)) {
                return i;
            }
        }
        return kMaxOutputs;
    }

    /// @brief Return first unoccupied output slot, or `kMaxOutputs` when full.
    /// @return Slot index or `kMaxOutputs`.
    [[nodiscard]] constexpr size_t findFreeIndex() const noexcept
    {
        for (size_t i = 0U; i < kMaxOutputs; ++i) {
            if (!m_outputs[i].connected) {
                return i;
            }
        }
        return kMaxOutputs;
    }

    /// @brief Append one event to the circular topology queue.
    /// @param event Topology event to store.
    constexpr void enqueueEvent(const OutputTopologyEvent& event) noexcept
    {
        m_events[m_eventTail] = event;
        m_eventTail           = (m_eventTail + 1U) % kMaxTopologyEvents;
        ++m_eventCount;
    }

    /// @brief Fixed table of connected output descriptors.
    std::array<OutputDescriptor, kMaxOutputs> m_outputs { };
    /// @brief Fixed circular queue holding pending hotplug events.
    std::array<OutputTopologyEvent, kMaxTopologyEvents> m_events { };
    /// @brief Number of active outputs in `m_outputs`.
    size_t m_connectedCount { 0U };
    /// @brief Next generation identifier assigned on connect.
    uint64_t m_nextGeneration { 0ULL };
    /// @brief Read cursor for `m_events`.
    size_t m_eventHead { 0U };
    /// @brief Write cursor for `m_events`.
    size_t m_eventTail { 0U };
    /// @brief Count of unread events in `m_events`.
    size_t m_eventCount { 0U };
};

} // namespace dreadnought::driver
