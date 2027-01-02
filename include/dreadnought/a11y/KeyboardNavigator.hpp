#pragma once

#include "dreadnought/isolation/InputFocusRouter.hpp"
#include "dreadnought/proto/OutputGeometryWire.hpp"
#include "dreadnought/wm/MonitorWorkspaceMap.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

/// @brief Keyboard navigation, accessible themes, semantic surface trees, and monochrome diagnostics.
namespace dreadnought::a11y {

/// @brief Minimum width or height preserved during keyboard-driven window resizing.
/// @satisfies REQ-DS-009-01
inline constexpr uint32_t kMinKeyboardExtentPx = 32U;

/// @brief Maximum surfaces tracked inside `KeyboardNavigator`.
/// @satisfies REQ-DS-009-01
inline constexpr size_t kMaxNavigableSurfaces = 32U;

/// @brief Keyboard-only window management action dispatched without pointer input.
/// @satisfies REQ-DS-009-01
enum class NavActionKind : uint8_t {
    /// @brief Advance focus to the next live surface on the active monitor.
    FocusNext = 0U,
    /// @brief Move focus back to the previous live surface on the active monitor.
    FocusPrev = 1U,
    /// @brief Switch the active workspace on `targetOutputId`.
    SwitchWorkspace = 2U,
    /// @brief Translate the focused surface by signed pixel deltas.
    MoveSurface = 3U,
    /// @brief Resize the focused surface by signed pixel deltas.
    ResizeSurface = 4U,
};

/// @brief Keyboard command payload targeting focus, workspace, or geometry state.
/// @satisfies REQ-DS-009-01
struct NavCommand {
    /// @brief Requested keyboard navigation action.
    NavActionKind action { NavActionKind::FocusNext };
    /// @brief Target display output identifier for workspace switching.
    uint32_t targetOutputId { 0U };
    /// @brief Target workspace identifier inside `[1, 16]`.
    wm::WorkspaceId targetWorkspace { 1U };
    /// @brief Signed horizontal move or resize delta in pixels.
    int32_t deltaX { 0 };
    /// @brief Signed vertical move or resize delta in pixels.
    int32_t deltaY { 0 };
    /// @brief Active monitor logical bounds clamping moves and resizes.
    proto::PixelRect32 outputBounds { };
};

/// @brief Tracked surface entry controllable strictly through keyboard commands.
/// @satisfies REQ-DS-009-01
struct NavSurfaceSlot {
    /// @brief Non-zero client surface identifier.
    uint32_t surfaceId { 0U };
    /// @brief Output identifier presenting this surface.
    uint32_t outputId { 0U };
    /// @brief Workspace identifier owning this surface.
    wm::WorkspaceId workspaceId { 1U };
    /// @brief Current logical bounds of this surface.
    proto::PixelRect32 bounds { };
    /// @brief True when this slot holds an active navigable surface.
    bool active { false };
};

/// @brief Result emitted after executing one pointer-free keyboard command.
/// @satisfies REQ-DS-009-01
struct NavResult {
    /// @brief True when the command mutated or confirmed valid navigation state.
    bool accepted { false };
    /// @brief Resulting focused surface identifier, or zero when unfocused.
    uint32_t focusedSurfaceId { 0U };
    /// @brief Active workspace identifier after workspace switching.
    wm::WorkspaceId activeWorkspace { 0U };
    /// @brief Resulting bounds of the focused surface after move or resize.
    proto::PixelRect32 updatedBounds { };
    /// @brief Count of pressed keys cleared during any focus transition.
    uint32_t releasedKeyCount { 0U };
};

/// @brief Pointer-free controller driving focus, workspaces, move, and resize from keys.
/// @satisfies REQ-DS-009-01
class KeyboardNavigator final {
public:
    /// @brief Translate `current` by signed deltas clamped strictly inside `output`.
    /// @param current Existing surface rectangle.
    /// @param deltaX Signed horizontal translation in pixels.
    /// @param deltaY Signed vertical translation in pixels.
    /// @param output Containing monitor logical bounds.
    /// @return Clamped rectangle fitting inside `output`.
    [[nodiscard]] static constexpr proto::PixelRect32 applyClampedMove(
        const proto::PixelRect32& current, int32_t deltaX, int32_t deltaY, const proto::PixelRect32& output) noexcept
    {
        if (!isValidScreenBounds(output)) {
            return current;
        }
        const uint32_t w   = clampU32(current.width, kMinKeyboardExtentPx, output.width);
        const uint32_t h   = clampU32(current.height, kMinKeyboardExtentPx, output.height);
        const int64_t minX = static_cast<int64_t>(output.x);
        const int64_t minY = static_cast<int64_t>(output.y);
        const int64_t maxX = minX + static_cast<int64_t>(output.width - w);
        const int64_t maxY = minY + static_cast<int64_t>(output.height - h);
        const int64_t rawX = static_cast<int64_t>(current.x) + static_cast<int64_t>(deltaX);
        const int64_t rawY = static_cast<int64_t>(current.y) + static_cast<int64_t>(deltaY);
        return proto::PixelRect32 {
            static_cast<int32_t>(clampI64(rawX, minX, maxX)),
            static_cast<int32_t>(clampI64(rawY, minY, maxY)),
            w,
            h,
        };
    }

    /// @brief Resize `current` by signed deltas within minimum extent and `output` bounds.
    /// @param current Existing surface rectangle.
    /// @param deltaW Signed width adjustment in pixels.
    /// @param deltaH Signed height adjustment in pixels.
    /// @param output Containing monitor logical bounds.
    /// @return Resized rectangle respecting minimum size and `output` edges.
    [[nodiscard]] static constexpr proto::PixelRect32 applyClampedResize(
        const proto::PixelRect32& current, int32_t deltaW, int32_t deltaH, const proto::PixelRect32& output) noexcept
    {
        if (!isValidScreenBounds(output)) {
            return current;
        }
        const int64_t minX  = static_cast<int64_t>(output.x);
        const int64_t minY  = static_cast<int64_t>(output.y);
        const int64_t maxX  = (minX + static_cast<int64_t>(output.width)) - static_cast<int64_t>(kMinKeyboardExtentPx);
        const int64_t maxY  = (minY + static_cast<int64_t>(output.height)) - static_cast<int64_t>(kMinKeyboardExtentPx);
        const int64_t x     = clampI64(static_cast<int64_t>(current.x), minX, maxX);
        const int64_t y     = clampI64(static_cast<int64_t>(current.y), minY, maxY);
        const int64_t maxW  = (minX + static_cast<int64_t>(output.width)) - x;
        const int64_t maxH  = (minY + static_cast<int64_t>(output.height)) - y;
        const int64_t rawW  = static_cast<int64_t>(current.width) + static_cast<int64_t>(deltaW);
        const int64_t rawH  = static_cast<int64_t>(current.height) + static_cast<int64_t>(deltaH);
        const int64_t nextW = clampI64(rawW, static_cast<int64_t>(kMinKeyboardExtentPx), maxW);
        const int64_t nextH = clampI64(rawH, static_cast<int64_t>(kMinKeyboardExtentPx), maxH);
        return proto::PixelRect32 {
            static_cast<int32_t>(x),
            static_cast<int32_t>(y),
            static_cast<uint32_t>(nextW),
            static_cast<uint32_t>(nextH),
        };
    }

    /// @brief Register or update one navigable surface entry.
    /// @param surfaceId Non-zero surface identifier.
    /// @param outputId Non-zero monitor identifier presenting this surface.
    /// @param bounds Initial non-empty logical bounds.
    /// @param workspaceId Optional workspace identifier inside `[1, 16]`.
    /// @return True when stored within `kMaxNavigableSurfaces`.
    [[nodiscard]] constexpr bool bindSurface(uint32_t surfaceId, uint32_t outputId, const proto::PixelRect32& bounds,
        wm::WorkspaceId workspaceId = 1U) noexcept
    {
        if ((surfaceId == 0U) || (outputId == 0U) || (workspaceId == 0U) || (workspaceId > wm::kMaxWorkspacesPerMonitor)
            || (!isValidScreenBounds(bounds))) {
            return false;
        }
        const size_t existing = findIndex(surfaceId);
        if (existing < m_count) {
            m_surfaces[existing].outputId    = outputId;
            m_surfaces[existing].workspaceId = workspaceId;
            m_surfaces[existing].bounds      = bounds;
            return true;
        }
        if (m_count >= kMaxNavigableSurfaces) {
            return false;
        }
        m_surfaces[m_count] = NavSurfaceSlot { surfaceId, outputId, workspaceId, bounds, true };
        ++m_count;
        return true;
    }

    /// @brief Remove one destroyed surface while compacting traversal order.
    /// @param surfaceId Non-zero target surface identifier.
    /// @return True when found and removed.
    [[nodiscard]] constexpr bool unbindSurface(uint32_t surfaceId) noexcept
    {
        const size_t idx = findIndex(surfaceId);
        if (idx >= m_count) {
            return false;
        }
        for (size_t i = idx; (i + 1U) < m_count; ++i) {
            m_surfaces[i] = m_surfaces[i + 1U];
        }
        --m_count;
        m_surfaces[m_count] = NavSurfaceSlot { };
        return true;
    }

    /// @brief Execute one keyboard-only navigation command across focus and workspace state.
    /// @param command Requested navigation action and payload.
    /// @param focusRouter Exclusive raw input focus router.
    /// @param workspaces Per-monitor active workspace router.
    /// @return `NavResult` describing updated focus, workspace, or geometry state.
    [[nodiscard]] constexpr NavResult dispatchNavCommand(const NavCommand& command,
        isolation::InputFocusRouter& focusRouter, wm::MonitorWorkspaceMap& workspaces) noexcept
    {
        NavResult result { };
        if (command.action == NavActionKind::SwitchWorkspace) {
            if (!workspaces.switchMonitorWorkspace(command.targetOutputId, command.targetWorkspace)) {
                return result;
            }
            result.accepted         = true;
            result.focusedSurfaceId = focusRouter.focusedSurface();
            result.activeWorkspace  = workspaces.activeWorkspaceFor(command.targetOutputId);
            ++m_dispatchedCount;
            return result;
        }
        if ((command.action == NavActionKind::FocusNext) || (command.action == NavActionKind::FocusPrev)) {
            return handleFocusCycle(command, focusRouter, workspaces);
        }
        if ((command.action == NavActionKind::MoveSurface) || (command.action == NavActionKind::ResizeSurface)) {
            return handleGeometryAction(command, focusRouter);
        }
        return result;
    }

    /// @brief Query active logical bounds for `surfaceId`.
    /// @param surfaceId Non-zero surface identifier to inspect.
    /// @param outBounds Destination bounds written on success.
    /// @return True when `surfaceId` is currently bound.
    [[nodiscard]] constexpr bool querySurfaceBounds(uint32_t surfaceId, proto::PixelRect32& outBounds) const noexcept
    {
        const size_t idx = findIndex(surfaceId);
        if (idx >= m_count) {
            outBounds = proto::PixelRect32 { };
            return false;
        }
        outBounds = m_surfaces[idx].bounds;
        return true;
    }

    /// @brief Return count of active keyboard-navigable surfaces.
    /// @return Bound surface count within `kMaxNavigableSurfaces`.
    [[nodiscard]] constexpr size_t surfaceCount() const noexcept
    {
        return m_count;
    }

    /// @brief Return cumulative count of accepted keyboard navigation commands.
    /// @return Dispatched command counter.
    [[nodiscard]] constexpr uint64_t dispatchedCount() const noexcept
    {
        return m_dispatchedCount;
    }

private:
    /// @brief Validate rectangle extents and signed `32`-bit right/bottom overflow bounds.
    /// @param bounds Candidate screen or surface rectangle.
    /// @return True when dimensions fit `[32, 16384]` and edges fit in `int32_t`.
    [[nodiscard]] static constexpr bool isValidScreenBounds(const proto::PixelRect32& bounds) noexcept
    {
        const bool dimsOk = (bounds.width >= kMinKeyboardExtentPx) && (bounds.width <= proto::kMaxDimensionPx)
            && (bounds.height >= kMinKeyboardExtentPx) && (bounds.height <= proto::kMaxDimensionPx);
        const int64_t edge = 2147483647LL;
        const bool edgeOk  = ((static_cast<int64_t>(bounds.x) + static_cast<int64_t>(bounds.width)) <= edge)
            && ((static_cast<int64_t>(bounds.y) + static_cast<int64_t>(bounds.height)) <= edge);
        return dimsOk && edgeOk;
    }

    /// @brief Clamp one signed `64`-bit integer inside `[minVal, maxVal]`.
    /// @param value Candidate integer value.
    /// @param minVal Inclusive lower bound.
    /// @param maxVal Inclusive upper bound.
    /// @return Clamped integer inside `[minVal, maxVal]`.
    [[nodiscard]] static constexpr int64_t clampI64(int64_t value, int64_t minVal, int64_t maxVal) noexcept
    {
        if (value < minVal) {
            return minVal;
        }
        if (value > maxVal) {
            return maxVal;
        }
        return value;
    }

    /// @brief Locate index of `surfaceId`, or `m_count` when absent.
    /// @param surfaceId Identifier to search.
    /// @return Active slot index or `m_count`.
    [[nodiscard]] constexpr size_t findIndex(uint32_t surfaceId) const noexcept
    {
        for (size_t i = 0U; i < m_count; ++i) {
            if (m_surfaces[i].surfaceId == surfaceId) {
                return i;
            }
        }
        return m_count;
    }

    /// @brief Clamp one unsigned `32`-bit integer inside `[minVal, maxVal]`.
    /// @param value Candidate integer value.
    /// @param minVal Inclusive lower bound.
    /// @param maxVal Inclusive upper bound.
    /// @return Clamped integer inside `[minVal, maxVal]`.
    [[nodiscard]] static constexpr uint32_t clampU32(uint32_t value, uint32_t minVal, uint32_t maxVal) noexcept
    {
        if (value < minVal) {
            return minVal;
        }
        if (value > maxVal) {
            return maxVal;
        }
        return value;
    }

    /// @brief Return true when `slot` matches the optional monitor and workspace filter.
    /// @param slot Candidate surface slot.
    /// @param outputFilter Non-zero monitor filter, or zero to match all monitors.
    /// @param activeWorkspace Active workspace on `outputFilter`.
    /// @return True when `slot` participates in focus cycling.
    [[nodiscard]] static constexpr bool matchesFilter(
        const NavSurfaceSlot& slot, uint32_t outputFilter, wm::WorkspaceId activeWorkspace) noexcept
    {
        if (outputFilter == 0U) {
            return true;
        }
        return (slot.outputId == outputFilter) && (slot.workspaceId == activeWorkspace);
    }

    /// @brief Cycle keyboard focus forward or backward across eligible surfaces.
    /// @param command Navigation command carrying action and optional monitor filter.
    /// @param focusRouter Exclusive raw input focus router.
    /// @param workspaces Per-monitor active workspace router.
    /// @return Result reporting updated focus and released key count.
    [[nodiscard]] constexpr NavResult handleFocusCycle(const NavCommand& command,
        isolation::InputFocusRouter& focusRouter, const wm::MonitorWorkspaceMap& workspaces) noexcept
    {
        NavResult result { };
        const wm::WorkspaceId activeWs
            = (command.targetOutputId != 0U) ? workspaces.activeWorkspaceFor(command.targetOutputId) : 0U;
        std::array<size_t, kMaxNavigableSurfaces> eligible { };
        size_t eligibleCount = 0U;
        for (size_t i = 0U; i < m_count; ++i) {
            if (matchesFilter(m_surfaces[i], command.targetOutputId, activeWs)) {
                eligible[eligibleCount] = i;
                ++eligibleCount;
            }
        }
        if (eligibleCount == 0U) {
            return result;
        }
        const uint32_t current = focusRouter.focusedSurface();
        size_t curPos          = eligibleCount;
        for (size_t pos = 0U; pos < eligibleCount; ++pos) {
            if (m_surfaces[eligible[pos]].surfaceId == current) {
                curPos = pos;
                break;
            }
        }
        const size_t nextPos                      = (curPos < eligibleCount)
            ? ((command.action == NavActionKind::FocusNext) ? ((curPos + 1U) % eligibleCount)
                                                            : ((curPos + eligibleCount - 1U) % eligibleCount))
            : ((command.action == NavActionKind::FocusNext) ? 0U : (eligibleCount - 1U));
        const size_t nextIdx                      = eligible[nextPos];
        const uint32_t nextId                     = m_surfaces[nextIdx].surfaceId;
        const isolation::KeyReleaseBatch released = focusRouter.setFocusedSurface(nextId);
        result.accepted                           = true;
        result.focusedSurfaceId                   = nextId;
        result.updatedBounds                      = m_surfaces[nextIdx].bounds;
        result.releasedKeyCount                   = static_cast<uint32_t>(released.count);
        ++m_dispatchedCount;
        return result;
    }

    /// @brief Apply a keyboard move or resize command to the currently focused surface.
    /// @param command Move or resize deltas and containing monitor bounds.
    /// @param focusRouter Exclusive raw input focus router.
    /// @return Result carrying updated logical bounds on success.
    [[nodiscard]] constexpr NavResult handleGeometryAction(
        const NavCommand& command, const isolation::InputFocusRouter& focusRouter) noexcept
    {
        NavResult result { };
        const size_t idx = findIndex(focusRouter.focusedSurface());
        if (idx >= m_count) {
            return result;
        }
        if (!isValidScreenBounds(command.outputBounds)) {
            return result;
        }
        const proto::PixelRect32 next = (command.action == NavActionKind::MoveSurface)
            ? applyClampedMove(m_surfaces[idx].bounds, command.deltaX, command.deltaY, command.outputBounds)
            : applyClampedResize(m_surfaces[idx].bounds, command.deltaX, command.deltaY, command.outputBounds);
        m_surfaces[idx].bounds        = next;
        result.accepted               = true;
        result.focusedSurfaceId       = m_surfaces[idx].surfaceId;
        result.updatedBounds          = next;
        ++m_dispatchedCount;
        return result;
    }

    /// @brief Compact array storing active keyboard-navigable surfaces.
    std::array<NavSurfaceSlot, kMaxNavigableSurfaces> m_surfaces { };
    /// @brief Count of active surface entries in `m_surfaces`.
    size_t m_count { 0U };
    /// @brief Cumulative count of accepted keyboard navigation commands.
    uint64_t m_dispatchedCount { 0ULL };
};

/// @brief Delegate one keyboard-only navigation command to `navigator`.
/// @param navigator Active keyboard navigation controller.
/// @param command Requested keyboard action and payload.
/// @param focusRouter Exclusive raw input focus router.
/// @param workspaces Per-monitor active workspace router.
/// @return `NavResult` describing updated state.
/// @satisfies REQ-DS-009-01
[[nodiscard]] constexpr NavResult dispatchNavCommand(KeyboardNavigator& navigator, const NavCommand& command,
    isolation::InputFocusRouter& focusRouter, wm::MonitorWorkspaceMap& workspaces) noexcept
{
    return navigator.dispatchNavCommand(command, focusRouter, workspaces);
}

} // namespace dreadnought::a11y
