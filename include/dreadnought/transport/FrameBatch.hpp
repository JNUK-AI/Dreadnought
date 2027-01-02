#pragma once

#include "dreadnought/proto/Bindings.hpp"
#include "dreadnought/transport/DamageAccumulator.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

/// @brief Bounded IPC framing, shared-memory transport, arenas, quotas, and tile damage.
namespace dreadnought::transport {

/// @brief Maximum drawing commands accumulated inside one frame batch.
/// @satisfies REQ-DS-003-01
inline constexpr size_t kMaxBatchCommands = 64U;

/// @brief Kind of queued command inside one per-frame surface batch.
/// @satisfies REQ-DS-003-01
enum class BatchCommandKind : uint8_t {
    /// @brief Attach a buffer identifier for the pending frame.
    AttachBuffer = 0U,
    /// @brief Mark one dirty surface rectangle requiring composition.
    DamageRegion = 1U,
    /// @brief Declare an opaque occlusion region hint.
    SetOpaqueRegion = 2U,
    /// @brief Request atomic presentation of the batched frame state.
    Present = 3U,
};

/// @brief Status code returned by `FrameBatch` recording and commit calls.
/// @satisfies REQ-DS-003-01
enum class BatchCommitStatus : uint8_t {
    /// @brief Operation completed cleanly.
    Ok = 0U,
    /// @brief Commit rejected because zero commands were queued.
    EmptyBatch = 1U,
    /// @brief Commit rejected because this frame already emitted one IPC message.
    AlreadyCommittedInFrame = 2U,
    /// @brief Batch reached `kMaxBatchCommands`.
    CommandLimitExceeded = 3U,
    /// @brief Surface identifier or frame sequence violated ordering rules.
    InvalidSurface = 4U,
    /// @brief Damage rectangle coordinates failed tile-grid validation.
    InvalidDamage = 5U,
};

/// @brief One drawing or state command queued before frame commit.
/// @satisfies REQ-DS-003-01
struct BatchCommand {
    /// @brief Command category selecting active payload fields.
    BatchCommandKind kind { BatchCommandKind::Present };
    /// @brief Buffer identifier associated with `AttachBuffer`.
    uint32_t bufferId { 0U };
    /// @brief Rectangle payload associated with damage or opaque commands.
    DamageRect rect { };
};

/// @brief Single batched IPC commit summary emitted once per surface per frame.
/// @satisfies REQ-DS-003-01
struct CommittedFrameMessage {
    /// @brief Wire header using `proto::DisplayOp::SubmitFrameBatch`.
    proto::DisplayMessageHeader header { };
    /// @brief Target non-zero surface identifier.
    uint32_t surfaceId { 0U };
    /// @brief Monotonic frame sequence number.
    uint64_t frameSequence { 0ULL };
    /// @brief Buffer identifier attached for this frame.
    uint32_t attachedBufferId { 0U };
    /// @brief Count of commands coalesced into this single commit.
    size_t commandCount { 0U };
    /// @brief Count of coalesced `64x64` pixel damage rectangles.
    size_t damageCount { 0U };
    /// @brief IPC message count emitted (always `1` on successful commit).
    uint32_t ipcMessageCount { 0U };
};

/// @brief Per-surface frame batcher enforcing one IPC commit message per frame.
/// @satisfies REQ-DS-003-01
class FrameBatch final {
public:
    /// @brief Construct a frame batcher bound to one surface identifier.
    /// @param surfaceId Non-zero target surface identifier.
    explicit constexpr FrameBatch(uint32_t surfaceId) noexcept
        : m_surfaceId(surfaceId)
    {
    }

    /// @brief Start recording a new frame with a strictly advancing sequence number.
    /// @param frameSequence Monotonic frame sequence greater than the last committed frame.
    /// @return `BatchCommitStatus::Ok` when the new batch is open for commands.
    [[nodiscard]] constexpr BatchCommitStatus beginFrame(uint64_t frameSequence) noexcept
    {
        if ((m_surfaceId == 0U) || (frameSequence <= m_lastCommittedFrame) || m_frameOpen) {
            return BatchCommitStatus::InvalidSurface;
        }
        m_frameSequence    = frameSequence;
        m_commandCount     = 0U;
        m_attachedBufferId = 0U;
        m_committed        = false;
        m_frameOpen        = true;
        m_damage.clear();
        return BatchCommitStatus::Ok;
    }

    /// @brief Append one command into the active frame batch before commit.
    /// @param command Drawing or metadata command to record.
    /// @return `BatchCommitStatus::Ok` on success, or an explicit rejection code.
    [[nodiscard]] constexpr BatchCommitStatus appendCommand(const BatchCommand& command) noexcept
    {
        if ((m_surfaceId == 0U) || ((!m_frameOpen) && (!m_committed))) {
            return BatchCommitStatus::InvalidSurface;
        }
        if (m_committed) {
            return BatchCommitStatus::AlreadyCommittedInFrame;
        }
        if (m_commandCount >= kMaxBatchCommands) {
            return BatchCommitStatus::CommandLimitExceeded;
        }
        if (command.kind > BatchCommandKind::Present) {
            return BatchCommitStatus::InvalidDamage;
        }
        if (command.kind == BatchCommandKind::DamageRegion) {
            if (!m_damage.recordRect(command.rect.x, command.rect.y, command.rect.width, command.rect.height)) {
                return BatchCommitStatus::InvalidDamage;
            }
        } else if (command.kind == BatchCommandKind::SetOpaqueRegion) {
            if (!isOpaqueRectValid(command.rect)) {
                return BatchCommitStatus::InvalidDamage;
            }
        } else if (command.kind == BatchCommandKind::AttachBuffer) {
            m_attachedBufferId = command.bufferId;
        } else {
            static_cast<void>(command);
        }
        m_commands[m_commandCount] = command;
        ++m_commandCount;
        return BatchCommitStatus::Ok;
    }

    /// @brief Finalise all queued commands into one IPC frame commit message.
    /// @param outMessage Destination commit summary populated on success.
    /// @return `BatchCommitStatus::Ok` on success, or an explicit rejection code.
    [[nodiscard]] constexpr BatchCommitStatus commitFrame(CommittedFrameMessage& outMessage) noexcept
    {
        if ((m_surfaceId == 0U) || ((!m_frameOpen) && (!m_committed))) {
            return BatchCommitStatus::InvalidSurface;
        }
        if (m_committed) {
            return BatchCommitStatus::AlreadyCommittedInFrame;
        }
        if (m_commandCount == 0U) {
            return BatchCommitStatus::EmptyBatch;
        }
        proto::DisplayMessageHeader hdr { };
        hdr.opcode       = static_cast<uint64_t>(proto::DisplayOp::SubmitFrameBatch);
        hdr.objectId     = static_cast<uint64_t>(m_surfaceId);
        hdr.payloadBytes = 0U;

        outMessage.header           = hdr;
        outMessage.surfaceId        = m_surfaceId;
        outMessage.frameSequence    = m_frameSequence;
        outMessage.attachedBufferId = m_attachedBufferId;
        outMessage.commandCount     = m_commandCount;
        outMessage.damageCount      = m_damage.rectCount();
        outMessage.ipcMessageCount  = 1U;

        m_committed          = true;
        m_frameOpen          = false;
        m_lastCommittedFrame = m_frameSequence;
        ++m_totalCommits;
        return BatchCommitStatus::Ok;
    }

    /// @brief Read one queued command by zero-based index.
    /// @param index Command index below `commandCount()`.
    /// @param outCmd Destination command written on success.
    /// @return True when `index` refers to a queued command.
    [[nodiscard]] constexpr bool commandAt(size_t index, BatchCommand& outCmd) const noexcept
    {
        if (index >= m_commandCount) {
            return false;
        }
        outCmd = m_commands[index];
        return true;
    }

    /// @brief Read one coalesced damage rectangle by zero-based index.
    /// @param index Rectangle index below `damageCount()`.
    /// @param outRect Destination rectangle written on success.
    /// @return True when `index` refers to an active damage rectangle.
    [[nodiscard]] constexpr bool damageRectAt(size_t index, DamageRect& outRect) const noexcept
    {
        return m_damage.rectAt(index, outRect);
    }

    /// @brief Return count of commands queued in the current frame.
    /// @return Queued command count bounded by `kMaxBatchCommands`.
    [[nodiscard]] constexpr size_t commandCount() const noexcept
    {
        return m_commandCount;
    }

    /// @brief Return count of coalesced damage rectangles in the current frame.
    /// @return Active damage rectangle count bounded by `kMaxDamageRects`.
    [[nodiscard]] constexpr size_t damageCount() const noexcept
    {
        return m_damage.rectCount();
    }

    /// @brief Return total committed frame messages emitted by this batcher.
    /// @return Monotonic count of successful `commitFrame` calls.
    [[nodiscard]] constexpr uint64_t totalCommits() const noexcept
    {
        return m_totalCommits;
    }

    /// @brief Test if the current frame already committed its single IPC message.
    /// @return True after `commitFrame` succeeds and before the next `beginFrame`.
    [[nodiscard]] constexpr bool isCommitted() const noexcept
    {
        return m_committed;
    }

private:
    /// @brief Validate non-zero opaque region dimensions within `kMaxDimensionPx`.
    /// @param rect Candidate opaque occlusion rectangle.
    /// @return True when width and height lie in `[1, kMaxDimensionPx]`.
    [[nodiscard]] static constexpr bool isOpaqueRectValid(const DamageRect& rect) noexcept
    {
        return (rect.width > 0U) && (rect.height > 0U) && (rect.width <= proto::kMaxDimensionPx)
            && (rect.height <= proto::kMaxDimensionPx);
    }

    /// @brief Target non-zero surface identifier.
    uint32_t m_surfaceId { 0U };
    /// @brief Current frame sequence number.
    uint64_t m_frameSequence { 0ULL };
    /// @brief Sequence number of the latest committed frame.
    uint64_t m_lastCommittedFrame { 0ULL };
    /// @brief Latest attached buffer identifier inside this batch.
    uint32_t m_attachedBufferId { 0U };
    /// @brief Fixed buffer holding queued batch commands.
    std::array<BatchCommand, kMaxBatchCommands> m_commands { };
    /// @brief Number of queued commands in `m_commands`.
    size_t m_commandCount { 0U };
    /// @brief Tile-aligned damage accumulator for the active frame.
    DamageAccumulator m_damage { };
    /// @brief Total committed frame messages emitted across all frames.
    uint64_t m_totalCommits { 0ULL };
    /// @brief True after committing the active frame.
    bool m_committed { false };
    /// @brief True while a frame batch is open between `beginFrame` and `commitFrame`.
    bool m_frameOpen { false };
};

} // namespace dreadnought::transport
