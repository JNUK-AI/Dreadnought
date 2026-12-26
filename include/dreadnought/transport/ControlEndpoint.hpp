#pragma once

#include "dreadnought/isolation/CapabilityDescriptor.hpp"
#include "dreadnought/proto/Bindings.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

/// @brief Bounded IPC framing, shared-memory transport, arenas, quotas, and tile damage.
namespace dreadnought::transport {

/// @brief Explicit status code returned by `ControlEndpoint` dispatch validation.
/// @satisfies REQ-DS-003-03
enum class EndpointStatus : uint8_t {
    /// @brief Control message passed metadata, wire, and capability checks.
    Ok = 0U,
    /// @brief Endpoint is closed or unconfigured.
    EndpointClosed = 1U,
    /// @brief Kernel-stamped sender metadata contained a zero field.
    InvalidKernelMetadata = 2U,
    /// @brief Wire header failed magic, version, opcode, or inline size checks.
    InvalidWireHeader = 3U,
    /// @brief Inline payload length disagreed with the encoded header field.
    PayloadLengthMismatch = 4U,
    /// @brief Caller lacked a valid capability descriptor for the target object.
    CapabilityDenied = 5U,
};

/// @brief Kernel-stamped IPC envelope wrapping one Dreadnought wire header and payload.
/// @satisfies REQ-DS-003-03
struct IpcEnvelope {
    /// @brief Kernel-stamped authenticated sender badge.
    uint64_t senderBadge { 0ULL };
    /// @brief Kernel-stamped sender thread identifier.
    uint64_t senderTid { 0ULL };
    /// @brief Kernel-stamped sender thread-group identifier.
    uint64_t senderTgid { 0ULL };
    /// @brief Encoded `32 B` wire message header.
    proto::EncodedHeader rawHeader { };
    /// @brief Inline payload bytes bounded by `proto::kDisplayMaxInlineBytes`.
    std::array<uint8_t, proto::kDisplayMaxInlineBytes> payload { };
    /// @brief Supplied inline payload byte count.
    size_t payloadLength { 0U };
};

/// @brief Validated control request emitted after endpoint checks succeed.
/// @satisfies REQ-DS-003-03
struct DecodedControlRequest {
    /// @brief Decoded `32 B` protocol header.
    proto::DisplayMessageHeader header { };
    /// @brief Strongly typed `DisplayOp` opcode.
    proto::DisplayOp opcode { proto::DisplayOp::CreateSurface };
    /// @brief Verified sender badge identifier.
    uint64_t senderBadge { 0ULL };
    /// @brief Verified sender thread identifier.
    uint64_t senderTid { 0ULL };
    /// @brief Verified sender thread-group identifier.
    uint64_t senderTgid { 0ULL };
};

/// @brief Return minimum capability permission bits required for a `DisplayOp` control call.
/// @param opcode Validated display control opcode.
/// @return Required permission mask within `isolation::kAllRightsMask`.
/// @satisfies REQ-DS-003-03
[[nodiscard]] constexpr uint32_t requiredRightsForOp(proto::DisplayOp opcode) noexcept
{
    struct OpRightEntry {
        proto::DisplayOp op;
        uint32_t rights;
    };
    constexpr std::array<OpRightEntry, 13U> kTable = { {
        { proto::DisplayOp::DestroySurface, isolation::kRightManage },
        { proto::DisplayOp::LoadCalibrationTable, isolation::kRightManage },
        { proto::DisplayOp::AttachWindowManager, isolation::kRightManage },
        { proto::DisplayOp::AdoptWmSnapshot, isolation::kRightManage },
        { proto::DisplayOp::Shutdown, isolation::kRightManage },
        { proto::DisplayOp::AssignColourSpace, isolation::kRightSubmit },
        { proto::DisplayOp::SubmitFrameBatch, isolation::kRightSubmit },
        { proto::DisplayOp::CommitLayoutTransaction, isolation::kRightSubmit },
        { proto::DisplayOp::ConfigureSurface, isolation::kRightSubmit },
        { proto::DisplayOp::AckConfigure, isolation::kRightSubmit },
        { proto::DisplayOp::AcquireSwapchainBuffer, isolation::kRightWrite },
        { proto::DisplayOp::ReleaseSwapchainBuffer, isolation::kRightWrite },
        { proto::DisplayOp::RegisterShortcut, isolation::kRightWrite },
    } };
    for (const OpRightEntry& entry : kTable) {
        if (entry.op == opcode) {
            return entry.rights;
        }
    }
    return isolation::kRightRead;
}

/// @brief Return required capability `ObjectKind` matching a `DisplayOp` control call.
/// @param opcode Validated display control opcode.
/// @return Expected object category required for authorisation.
/// @satisfies REQ-DS-003-03
[[nodiscard]] constexpr isolation::ObjectKind requiredKindForOp(proto::DisplayOp opcode) noexcept
{
    switch (opcode) {
    case proto::DisplayOp::LoadCalibrationTable:
        return isolation::ObjectKind::Calibrator;
    case proto::DisplayOp::AttachWindowManager:
    case proto::DisplayOp::CommitLayoutTransaction:
    case proto::DisplayOp::AdoptWmSnapshot:
        return isolation::ObjectKind::WindowManager;
    case proto::DisplayOp::Shutdown:
    case proto::DisplayOp::QuerySemanticTree:
        return isolation::ObjectKind::Control;
    case proto::DisplayOp::RegisterShortcut:
        return isolation::ObjectKind::Shortcut;
    case proto::DisplayOp::AcquireSwapchainBuffer:
    case proto::DisplayOp::ReleaseSwapchainBuffer:
        return isolation::ObjectKind::Buffer;
    case proto::DisplayOp::QueryOutputs:
        return isolation::ObjectKind::Output;
    default:
        return isolation::ObjectKind::Surface;
    }
}

/// @brief Single capability-checked control endpoint validating incoming `DisplayOp` envelopes.
/// @satisfies REQ-DS-003-03
class ControlEndpoint final {
public:
    /// @brief Construct one open control endpoint bound to `endpointId`.
    /// @param endpointId Non-zero endpoint identifier (`0` starts closed).
    explicit constexpr ControlEndpoint(uint64_t endpointId) noexcept
        : m_endpointId(endpointId)
        , m_open(endpointId != 0ULL)
    {
    }

    /// @brief Validate kernel metadata, wire header, payload length, and object capability.
    /// @param envelope Incoming kernel-stamped IPC message envelope.
    /// @param targetCap Capability descriptor referencing the target object.
    /// @param hasCapability True when the caller presented `targetCap`.
    /// @param outRequest Destination validated request written on success.
    /// @return `EndpointStatus::Ok` when accepted, or an explicit denial code.
    [[nodiscard]] constexpr EndpointStatus dispatchControlMessage(const IpcEnvelope& envelope,
        const isolation::CapabilityDescriptor& targetCap, bool hasCapability,
        DecodedControlRequest& outRequest) noexcept
    {
        if (!m_open) {
            return EndpointStatus::EndpointClosed;
        }
        if ((envelope.senderBadge == 0ULL) || (envelope.senderTid == 0ULL) || (envelope.senderTgid == 0ULL)) {
            return EndpointStatus::InvalidKernelMetadata;
        }
        proto::DisplayMessageHeader decoded { };
        if (!proto::decodeHeader(envelope.rawHeader, decoded)) {
            return EndpointStatus::InvalidWireHeader;
        }
        if (envelope.payloadLength != static_cast<size_t>(decoded.payloadBytes)) {
            return EndpointStatus::PayloadLengthMismatch;
        }
        const auto op = static_cast<proto::DisplayOp>(decoded.opcode);
        if (!authoriseObject(op, decoded.objectId, envelope.senderBadge, targetCap, hasCapability)) {
            return EndpointStatus::CapabilityDenied;
        }
        outRequest.header      = decoded;
        outRequest.opcode      = op;
        outRequest.senderBadge = envelope.senderBadge;
        outRequest.senderTid   = envelope.senderTid;
        outRequest.senderTgid  = envelope.senderTgid;
        ++m_dispatchedCount;
        return EndpointStatus::Ok;
    }

    /// @brief Close this control endpoint to reject all subsequent messages.
    constexpr void close() noexcept
    {
        m_open = false;
    }

    /// @brief Test if this control endpoint accepts incoming messages.
    /// @return True when open.
    [[nodiscard]] constexpr bool isOpen() const noexcept
    {
        return m_open;
    }

    /// @brief Return count of control messages accepted by this endpoint.
    /// @return Monotonic dispatch counter.
    [[nodiscard]] constexpr uint64_t dispatchedCount() const noexcept
    {
        return m_dispatchedCount;
    }

    /// @brief Return endpoint identifier bound at construction.
    /// @return Configured endpoint identifier.
    [[nodiscard]] constexpr uint64_t endpointId() const noexcept
    {
        return m_endpointId;
    }

private:
    /// @brief Check session-level exemptions or strict object capability ownership.
    /// @param opcode Decoded `DisplayOp` opcode.
    /// @param objectId Target object identifier carried in the header.
    /// @param senderBadge Authenticated caller badge.
    /// @param targetCap Presented capability descriptor.
    /// @param hasCapability True when a descriptor was supplied.
    /// @return True when the caller holds authority for `opcode` on `objectId`.
    [[nodiscard]] static constexpr bool authoriseObject(proto::DisplayOp opcode, uint64_t objectId,
        uint64_t senderBadge, const isolation::CapabilityDescriptor& targetCap, bool hasCapability) noexcept
    {
        const bool isSessionOp
            = (opcode == proto::DisplayOp::CreateSurface) || (opcode == proto::DisplayOp::QueryOutputs);
        if (isSessionOp && (objectId == 0ULL)) {
            return true;
        }
        if ((!hasCapability) || (objectId == 0ULL)) {
            return false;
        }
        const uint64_t expectedId = static_cast<uint64_t>(targetCap.slotIndex) + 1ULL;
        if ((expectedId != objectId) || (targetCap.kind != requiredKindForOp(opcode))) {
            return false;
        }
        return isolation::validateDescriptor(targetCap, senderBadge, requiredRightsForOp(opcode));
    }

    /// @brief Stable endpoint identifier.
    uint64_t m_endpointId { 0ULL };
    /// @brief Count of accepted control requests.
    uint64_t m_dispatchedCount { 0ULL };
    /// @brief Open flag controlling message acceptance.
    bool m_open { false };
};

} // namespace dreadnought::transport
