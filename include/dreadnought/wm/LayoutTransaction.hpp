#pragma once

#include "dreadnought/proto/OutputGeometryWire.hpp"
#include "dreadnought/wm/WmSessionAuthority.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

/// @brief Split-process window manager authority, layout, workspaces, placement, and `SSD` chrome.
namespace dreadnought::wm {

/// @brief Strictly increasing serial identifying one layout transaction commit.
/// @satisfies REQ-DS-006-02
using TransactionSerial = uint64_t;

/// @brief Maximum layout operations packed inside one atomic transaction.
/// @satisfies REQ-DS-006-02
inline constexpr size_t kMaxLayoutOpsPerTx = 64U;

/// @brief Category of state change encoded inside one layout transaction entry.
/// @satisfies REQ-DS-006-02
enum class LayoutOpKind : uint8_t {
    /// @brief Move or resize one surface geometry target.
    SetBounds = 0U,
    /// @brief Assign one surface to a target workspace identifier.
    AssignWorkspace = 1U,
    /// @brief Transfer logical focus onto one target surface.
    SetFocus = 2U,
    /// @brief Raise one floating surface above sibling floating windows.
    RaiseSurface = 3U,
};

/// @brief Single asynchronous window manager layout operation.
/// @satisfies REQ-DS-006-02
struct LayoutOp {
    /// @brief Category of layout mutation requested.
    LayoutOpKind kind { LayoutOpKind::SetBounds };
    /// @brief Non-zero target surface identifier.
    uint32_t surfaceId { 0U };
    /// @brief Target workspace identifier for `AssignWorkspace`.
    uint32_t workspaceId { 0U };
    /// @brief Requested logical bounds for `SetBounds`.
    proto::PixelRect32 bounds { };
};

/// @brief Return true when `candidate` strictly exceeds `lastCommitted`.
/// @param candidate Serial attached to the incoming transaction.
/// @param lastCommitted Latest accepted transaction serial.
/// @return True when `candidate > lastCommitted`.
/// @satisfies REQ-DS-006-02
[[nodiscard]] constexpr bool validateMonotonicSerial(
    TransactionSerial candidate, TransactionSerial lastCommitted) noexcept
{
    return candidate > lastCommitted;
}

/// @brief Bounded asynchronous batch of layout and focus updates sharing one serial.
/// @satisfies REQ-DS-006-02
struct LayoutTransaction {
    /// @brief Strictly increasing serial identifying this transaction.
    TransactionSerial serial { 0ULL };
    /// @brief Fixed array holding queued layout operations.
    std::array<LayoutOp, kMaxLayoutOpsPerTx> ops { };
    /// @brief Number of valid operations inside `ops`.
    size_t opCount { 0U };
};

/// @brief Asynchronous queue committing monotonic `WM` transactions off the frame path.
/// @satisfies REQ-DS-006-02
class LayoutTransactionQueue final {
public:
    /// @brief Start one empty transaction stamped with a strictly newer serial.
    /// @param serial Proposed monotonic serial greater than `lastCommittedSerial()`.
    /// @param outTx Destination transaction initialised on success.
    /// @return True when `serial` passes monotonicity checks.
    [[nodiscard]] constexpr bool beginTransaction(TransactionSerial serial, LayoutTransaction& outTx) const noexcept
    {
        if (!validateMonotonicSerial(serial, m_lastCommittedSerial)) {
            outTx = LayoutTransaction { };
            return false;
        }
        outTx        = LayoutTransaction { };
        outTx.serial = serial;
        return true;
    }

    /// @brief Append one valid layout operation to `tx` within capacity.
    /// @param tx Destination transaction batch under construction.
    /// @param operation Validated operation record to append.
    /// @return True when capacity and surface identifier validation pass.
    [[nodiscard]] static constexpr bool appendOp(LayoutTransaction& tx, const LayoutOp& operation) noexcept
    {
        if ((!isValidOp(operation)) || (tx.opCount >= kMaxLayoutOpsPerTx)) {
            return false;
        }
        tx.ops[tx.opCount] = operation;
        ++tx.opCount;
        return true;
    }

    /// @brief Validate authority and monotonicity before committing `tx`.
    /// @param authority Active window manager session authority.
    /// @param callerBadge Authenticated badge identifier of the sender.
    /// @param sessionGeneration Active capability generation tag.
    /// @param tx Completed transaction batch to commit.
    /// @return True when `tx` committed and advanced the serial watermark.
    [[nodiscard]] constexpr bool commitTransaction(const WmSessionAuthority& authority, uint64_t callerBadge,
        uint64_t sessionGeneration, const LayoutTransaction& tx) noexcept
    {
        if ((!authority.isAuthorisedSession(callerBadge, sessionGeneration))
            || (!validateMonotonicSerial(tx.serial, m_lastCommittedSerial))) {
            ++m_rejectedCount;
            return false;
        }
        if ((tx.opCount == 0U) || (tx.opCount > kMaxLayoutOpsPerTx)) {
            ++m_rejectedCount;
            return false;
        }
        for (size_t i = 0U; i < tx.opCount; ++i) {
            if (!isValidOp(tx.ops[i])) {
                ++m_rejectedCount;
                return false;
            }
        }
        for (size_t i = 0U; i < tx.opCount; ++i) {
            if (tx.ops[i].kind == LayoutOpKind::SetFocus) {
                m_lastFocusedSurfaceId = tx.ops[i].surfaceId;
            }
        }
        m_lastCommittedSerial = tx.serial;
        ++m_committedCount;
        return true;
    }

    /// @brief Return latest committed monotonic layout transaction serial.
    /// @return Watermark serial, or zero before the first commit.
    [[nodiscard]] constexpr TransactionSerial lastCommittedSerial() const noexcept
    {
        return m_lastCommittedSerial;
    }

    /// @brief Return latest surface identifier targeted by a `SetFocus` op.
    /// @return Last focused surface identifier, or zero when unset.
    [[nodiscard]] constexpr uint32_t lastFocusedSurfaceId() const noexcept
    {
        return m_lastFocusedSurfaceId;
    }

    /// @brief Return cumulative count of accepted layout transactions.
    /// @return Committed transaction counter.
    [[nodiscard]] constexpr uint64_t committedCount() const noexcept
    {
        return m_committedCount;
    }

    /// @brief Return cumulative count of rejected layout transactions.
    /// @return Rejected transaction counter.
    [[nodiscard]] constexpr uint64_t rejectedCount() const noexcept
    {
        return m_rejectedCount;
    }

private:
    /// @brief Validate operation kind, target surface identifier, and `SetBounds` extent.
    /// @param op Candidate layout operation record.
    /// @return True when operation fields satisfy protocol limits.
    [[nodiscard]] static constexpr bool isValidOp(const LayoutOp& op) noexcept
    {
        if ((op.surfaceId == 0U) || (op.kind > LayoutOpKind::RaiseSurface)) {
            return false;
        }
        return (op.kind != LayoutOpKind::SetBounds) || ((op.bounds.width > 0U) && (op.bounds.height > 0U));
    }

    /// @brief Highest accepted layout transaction serial committed so far.
    TransactionSerial m_lastCommittedSerial { 0ULL };
    /// @brief Most recent surface identifier requested for focus.
    uint32_t m_lastFocusedSurfaceId { 0U };
    /// @brief Total committed transactions.
    uint64_t m_committedCount { 0ULL };
    /// @brief Total rejected transactions.
    uint64_t m_rejectedCount { 0ULL };
};

} // namespace dreadnought::wm
