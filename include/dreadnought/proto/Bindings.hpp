#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

/// @brief Protocol schema anchors and generated wire bindings.
namespace dreadnought::proto {

/// @brief Magic tag identifying Dreadnought wire messages (`DRNT`).
inline constexpr uint32_t kDisplayWireMagic = 0x44524E54U;

/// @brief Wire protocol version encoded inside every message header.
inline constexpr uint32_t kDisplayProtocolVersion = 1U;

/// @brief Fixed wire header size in bytes.
inline constexpr size_t kDisplayMessageHeaderBytes = 32U;

/// @brief Maximum inline payload bytes permitted behind one header.
inline constexpr size_t kDisplayMaxInlineBytes = 256U;

/// @brief Control opcodes matching `models/sysml/abi/display_protocol.sysml`.
/// @satisfies REQ-DS-004-03
enum class DisplayOp : uint64_t {
    /// @brief Create a new client surface object.
    CreateSurface = 0x601ULL,
    /// @brief Destroy an owned client surface object.
    DestroySurface = 0x602ULL,
    /// @brief Assign one colour space identifier to a surface.
    AssignColourSpace = 0x603ULL,
    /// @brief Commit one batched surface frame update.
    SubmitFrameBatch = 0x604ULL,
    /// @brief Acquire a writable swapchain buffer lease.
    AcquireSwapchainBuffer = 0x605ULL,
    /// @brief Release a swapchain buffer after scanout retirement.
    ReleaseSwapchainBuffer = 0x606ULL,
    /// @brief Register a consented global shortcut binding.
    RegisterShortcut = 0x607ULL,
    /// @brief Replace active output calibration tables.
    LoadCalibrationTable = 0x608ULL,
    /// @brief Attach the authenticated window manager session.
    AttachWindowManager = 0x609ULL,
    /// @brief Commit an asynchronous layout transaction serial.
    CommitLayoutTransaction = 0x60AULL,
    /// @brief Send a surface resize proposal serial.
    ConfigureSurface = 0x60BULL,
    /// @brief Acknowledge a pending surface resize serial.
    AckConfigure = 0x60CULL,
    /// @brief Query connected display output descriptors.
    QueryOutputs = 0x60DULL,
    /// @brief Query authorised accessibility surface metadata.
    QuerySemanticTree = 0x60EULL,
    /// @brief Transmit an atomic topology and surface snapshot to a replacement window manager.
    AdoptWmSnapshot = 0x60FULL,
    /// @brief Stop the display server loop cleanly.
    Shutdown = 0x6FFULL,
};

/// @brief Fixed-layout header carried on every Dreadnought control message.
/// @satisfies REQ-DS-004-03
struct DisplayMessageHeader {
    /// @brief Protocol magic tag matching `kDisplayWireMagic`.
    uint32_t magic { kDisplayWireMagic };
    /// @brief Protocol version matching `kDisplayProtocolVersion`.
    uint32_t version { kDisplayProtocolVersion };
    /// @brief Reserved message flags word.
    uint32_t flags { 0U };
    /// @brief Inline payload byte count bounded by `kDisplayMaxInlineBytes`.
    uint32_t payloadBytes { 0U };
    /// @brief Operation code identifying the control request.
    uint64_t opcode { static_cast<uint64_t>(DisplayOp::CreateSurface) };
    /// @brief Target capability object identifier.
    uint64_t objectId { 0ULL };
};

static_assert(sizeof(DisplayMessageHeader) == 32U, "DisplayMessageHeader must be 32 B");

/// @brief Fixed byte buffer holding one encoded message header.
/// @satisfies REQ-DS-004-03
using EncodedHeader = std::array<uint8_t, kDisplayMessageHeaderBytes>;

/// @brief Table of valid `DisplayOp` values generated from `idl/display.idl`.
inline constexpr std::array<uint64_t, 16U> kKnownDisplayOps = {
    static_cast<uint64_t>(DisplayOp::CreateSurface),
    static_cast<uint64_t>(DisplayOp::DestroySurface),
    static_cast<uint64_t>(DisplayOp::AssignColourSpace),
    static_cast<uint64_t>(DisplayOp::SubmitFrameBatch),
    static_cast<uint64_t>(DisplayOp::AcquireSwapchainBuffer),
    static_cast<uint64_t>(DisplayOp::ReleaseSwapchainBuffer),
    static_cast<uint64_t>(DisplayOp::RegisterShortcut),
    static_cast<uint64_t>(DisplayOp::LoadCalibrationTable),
    static_cast<uint64_t>(DisplayOp::AttachWindowManager),
    static_cast<uint64_t>(DisplayOp::CommitLayoutTransaction),
    static_cast<uint64_t>(DisplayOp::ConfigureSurface),
    static_cast<uint64_t>(DisplayOp::AckConfigure),
    static_cast<uint64_t>(DisplayOp::QueryOutputs),
    static_cast<uint64_t>(DisplayOp::QuerySemanticTree),
    static_cast<uint64_t>(DisplayOp::AdoptWmSnapshot),
    static_cast<uint64_t>(DisplayOp::Shutdown),
};

/// @brief Return true when rawOpcode matches one defined `DisplayOp` enumerator.
/// @satisfies REQ-DS-004-03
/// @param rawOpcode Candidate 64-bit opcode value.
/// @return True when rawOpcode is valid.
[[nodiscard]] constexpr bool isKnownDisplayOp(uint64_t rawOpcode) noexcept
{
    for (const uint64_t validOp : kKnownDisplayOps) {
        if (rawOpcode == validOp) {
            return true;
        }
    }
    return false;
}

/// @brief Write one 32-bit value in little-endian byte order within bounds.
/// @satisfies REQ-DS-004-03
/// @param target Destination byte buffer.
/// @param offset Starting byte index.
/// @param value Source 32-bit unsigned value.
constexpr void writeLe32(EncodedHeader& target, size_t offset, uint32_t value) noexcept
{
    if ((offset + 4U) > kDisplayMessageHeaderBytes) {
        return;
    }
    target[offset + 0U] = static_cast<uint8_t>(value & 0xFFU);
    target[offset + 1U] = static_cast<uint8_t>((value >> 8U) & 0xFFU);
    target[offset + 2U] = static_cast<uint8_t>((value >> 16U) & 0xFFU);
    target[offset + 3U] = static_cast<uint8_t>((value >> 24U) & 0xFFU);
}

/// @brief Read one 32-bit value from little-endian byte order within bounds.
/// @satisfies REQ-DS-004-03
/// @param source Source byte buffer.
/// @param offset Starting byte index.
/// @return Decoded 32-bit unsigned value, or zero when out of bounds.
[[nodiscard]] constexpr uint32_t readLe32(const EncodedHeader& source, size_t offset) noexcept
{
    if ((offset + 4U) > kDisplayMessageHeaderBytes) {
        return 0U;
    }
    const uint32_t b0 = static_cast<uint32_t>(source[offset + 0U]);
    const uint32_t b1 = static_cast<uint32_t>(source[offset + 1U]) << 8U;
    const uint32_t b2 = static_cast<uint32_t>(source[offset + 2U]) << 16U;
    const uint32_t b3 = static_cast<uint32_t>(source[offset + 3U]) << 24U;
    return b0 | b1 | b2 | b3;
}

/// @brief Serialise a validated message header into a 32 B wire buffer.
/// @satisfies REQ-DS-004-03
/// @param header Header record to encode.
/// @param outBuffer Destination byte array.
/// @return True when header fields pass validation and encoding succeeds.
[[nodiscard]] constexpr bool encodeHeader(const DisplayMessageHeader& header, EncodedHeader& outBuffer) noexcept
{
    if ((header.magic != kDisplayWireMagic) || (header.version != kDisplayProtocolVersion)) {
        return false;
    }
    if ((header.payloadBytes > kDisplayMaxInlineBytes) || (!isKnownDisplayOp(header.opcode))) {
        return false;
    }
    writeLe32(outBuffer, 0U, header.magic);
    writeLe32(outBuffer, 4U, header.version);
    writeLe32(outBuffer, 8U, header.flags);
    writeLe32(outBuffer, 12U, header.payloadBytes);
    writeLe32(outBuffer, 16U, static_cast<uint32_t>(header.opcode & 0xFFFFFFFFULL));
    writeLe32(outBuffer, 20U, static_cast<uint32_t>((header.opcode >> 32U) & 0xFFFFFFFFULL));
    writeLe32(outBuffer, 24U, static_cast<uint32_t>(header.objectId & 0xFFFFFFFFULL));
    writeLe32(outBuffer, 28U, static_cast<uint32_t>((header.objectId >> 32U) & 0xFFFFFFFFULL));
    return true;
}

/// @brief Decode and validate a 32 B wire header buffer.
/// @satisfies REQ-DS-004-03
/// @param rawBuffer Source wire byte array.
/// @param outHeader Decoded header record written on success.
/// @return True when magic, version, opcode, and payload bounds pass validation.
[[nodiscard]] constexpr bool decodeHeader(const EncodedHeader& rawBuffer, DisplayMessageHeader& outHeader) noexcept
{
    const uint32_t magic        = readLe32(rawBuffer, 0U);
    const uint32_t version      = readLe32(rawBuffer, 4U);
    const uint32_t flags        = readLe32(rawBuffer, 8U);
    const uint32_t payloadBytes = readLe32(rawBuffer, 12U);
    const uint64_t opLo         = static_cast<uint64_t>(readLe32(rawBuffer, 16U));
    const uint64_t opHi         = static_cast<uint64_t>(readLe32(rawBuffer, 20U)) << 32U;
    const uint64_t objLo        = static_cast<uint64_t>(readLe32(rawBuffer, 24U));
    const uint64_t objHi        = static_cast<uint64_t>(readLe32(rawBuffer, 28U)) << 32U;
    const uint64_t opcode       = opLo | opHi;
    if ((magic != kDisplayWireMagic) || (version != kDisplayProtocolVersion)) {
        return false;
    }
    if ((payloadBytes > kDisplayMaxInlineBytes) || (!isKnownDisplayOp(opcode))) {
        return false;
    }
    outHeader.magic        = magic;
    outHeader.version      = version;
    outHeader.flags        = flags;
    outHeader.payloadBytes = payloadBytes;
    outHeader.opcode       = opcode;
    outHeader.objectId     = objLo | objHi;
    return true;
}

} // namespace dreadnought::proto
