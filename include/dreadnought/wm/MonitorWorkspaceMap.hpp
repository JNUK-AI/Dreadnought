#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

/// @brief Split-process window manager authority, layout, workspaces, placement, and `SSD` chrome.
namespace dreadnought::wm {

/// @brief Stable workspace identifier (`1..kMaxWorkspacesPerMonitor`).
/// @satisfies REQ-DS-007-02
using WorkspaceId = uint32_t;

/// @brief Maximum connected monitors tracked inside `MonitorWorkspaceMap`.
/// @satisfies REQ-DS-007-02
inline constexpr size_t kMaxWorkspaceMonitors = 8U;

/// @brief Maximum independent workspaces addressable on each monitor.
/// @satisfies REQ-DS-007-02
inline constexpr WorkspaceId kMaxWorkspacesPerMonitor = 16U;

/// @brief Per-monitor binding tracking active and previous workspace IDs.
/// @satisfies REQ-DS-007-02
struct MonitorWorkspaceSlot {
    /// @brief Non-zero display output identifier.
    uint32_t outputId { 0U };
    /// @brief Active workspace identifier displayed on this monitor.
    WorkspaceId activeWorkspace { 1U };
    /// @brief Previously active workspace identifier for quick toggle back.
    WorkspaceId previousWorkspace { 1U };
    /// @brief True when this slot tracks a connected monitor.
    bool bound { false };
};

/// @brief Router switching active workspaces independently per connected monitor.
/// @satisfies REQ-DS-007-02
class MonitorWorkspaceMap final {
public:
    /// @brief Bind one connected monitor starting on `initialWorkspace`.
    /// @param outputId Non-zero display output identifier.
    /// @param initialWorkspace Workspace identifier inside `[1, 16]`.
    /// @return True when bound within `kMaxWorkspaceMonitors`.
    [[nodiscard]] constexpr bool bindMonitor(uint32_t outputId, WorkspaceId initialWorkspace) noexcept
    {
        if ((outputId == 0U) || (!isValidWorkspace(initialWorkspace))) {
            return false;
        }
        size_t freeSlot = kMaxWorkspaceMonitors;
        for (size_t i = 0U; i < kMaxWorkspaceMonitors; ++i) {
            if ((m_slots[i].bound) && (m_slots[i].outputId == outputId)) {
                return false;
            }
            if ((!m_slots[i].bound) && (freeSlot == kMaxWorkspaceMonitors)) {
                freeSlot = i;
            }
        }
        if (freeSlot == kMaxWorkspaceMonitors) {
            return false;
        }
        m_slots[freeSlot] = MonitorWorkspaceSlot { outputId, initialWorkspace, initialWorkspace, true };
        ++m_boundCount;
        return true;
    }

    /// @brief Unbind one disconnected monitor from workspace routing.
    /// @param outputId Non-zero display output identifier.
    /// @return True when found and unbound.
    [[nodiscard]] constexpr bool unbindMonitor(uint32_t outputId) noexcept
    {
        const size_t idx = findSlot(outputId);
        if (idx == kMaxWorkspaceMonitors) {
            return false;
        }
        m_slots[idx] = MonitorWorkspaceSlot { };
        --m_boundCount;
        return true;
    }

    /// @brief Switch the active workspace strictly on `outputId`.
    /// @param outputId Non-zero target display output identifier.
    /// @param targetWorkspace Workspace identifier inside `[1, 16]`.
    /// @return True when switched without disturbing any other monitor.
    [[nodiscard]] constexpr bool switchMonitorWorkspace(uint32_t outputId, WorkspaceId targetWorkspace) noexcept
    {
        const size_t idx = findSlot(outputId);
        if ((idx == kMaxWorkspaceMonitors) || (!isValidWorkspace(targetWorkspace))) {
            return false;
        }
        if (m_slots[idx].activeWorkspace != targetWorkspace) {
            m_slots[idx].previousWorkspace = m_slots[idx].activeWorkspace;
            m_slots[idx].activeWorkspace   = targetWorkspace;
            ++m_totalSwitches;
        }
        return true;
    }

    /// @brief Query active workspace identifier displayed on `outputId`.
    /// @param outputId Non-zero target display output identifier.
    /// @return Active workspace identifier, or zero when unbound.
    [[nodiscard]] constexpr WorkspaceId activeWorkspaceFor(uint32_t outputId) const noexcept
    {
        const size_t idx = findSlot(outputId);
        if (idx == kMaxWorkspaceMonitors) {
            return 0U;
        }
        return m_slots[idx].activeWorkspace;
    }

    /// @brief Query previously active workspace identifier for `outputId`.
    /// @param outputId Non-zero target display output identifier.
    /// @return Previous workspace identifier, or zero when unbound.
    [[nodiscard]] constexpr WorkspaceId previousWorkspaceFor(uint32_t outputId) const noexcept
    {
        const size_t idx = findSlot(outputId);
        if (idx == kMaxWorkspaceMonitors) {
            return 0U;
        }
        return m_slots[idx].previousWorkspace;
    }

    /// @brief Return count of currently bound monitors.
    /// @return Bound monitor count bounded by `kMaxWorkspaceMonitors`.
    [[nodiscard]] constexpr uint32_t boundMonitorCount() const noexcept
    {
        return m_boundCount;
    }

    /// @brief Return cumulative count of workspace switches executed.
    /// @return Total switch transitions across all monitors.
    [[nodiscard]] constexpr uint64_t totalSwitches() const noexcept
    {
        return m_totalSwitches;
    }

private:
    /// @brief Return true when `workspaceId` falls inside `[1, kMaxWorkspacesPerMonitor]`.
    /// @param workspaceId Candidate workspace identifier.
    /// @return Validity flag.
    [[nodiscard]] static constexpr bool isValidWorkspace(WorkspaceId workspaceId) noexcept
    {
        return (workspaceId >= 1U) && (workspaceId <= kMaxWorkspacesPerMonitor);
    }

    /// @brief Return slot index for `outputId`, or `kMaxWorkspaceMonitors`.
    /// @param outputId Identifier to search.
    /// @return Slot index or sentinel capacity value.
    [[nodiscard]] constexpr size_t findSlot(uint32_t outputId) const noexcept
    {
        if (outputId == 0U) {
            return kMaxWorkspaceMonitors;
        }
        for (size_t i = 0U; i < kMaxWorkspaceMonitors; ++i) {
            if ((m_slots[i].bound) && (m_slots[i].outputId == outputId)) {
                return i;
            }
        }
        return kMaxWorkspaceMonitors;
    }

    /// @brief Fixed table binding monitors to independent workspace slots.
    std::array<MonitorWorkspaceSlot, kMaxWorkspaceMonitors> m_slots { };
    /// @brief Active bound monitor count.
    uint32_t m_boundCount { 0U };
    /// @brief Cumulative workspace switch counter.
    uint64_t m_totalSwitches { 0ULL };
};

/// @brief Delegate one per-monitor workspace switch to `router`.
/// @param router Target monitor workspace map.
/// @param outputId Non-zero target display output identifier.
/// @param targetWorkspace Target workspace identifier inside `[1, 16]`.
/// @return True when switched cleanly.
/// @satisfies REQ-DS-007-02
[[nodiscard]] constexpr bool switchMonitorWorkspace(
    MonitorWorkspaceMap& router, uint32_t outputId, WorkspaceId targetWorkspace) noexcept
{
    return router.switchMonitorWorkspace(outputId, targetWorkspace);
}

} // namespace dreadnought::wm
