#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

/// @brief Protocol schema anchors and generated wire bindings.
namespace dreadnought::proto {

/// @brief Required count of authoritative interface definition files.
/// @satisfies REQ-DS-004-02
inline constexpr uint32_t kDisplayIdlFileCount = 1U;

/// @brief Schema version of `idl/display.idl`.
/// @satisfies REQ-DS-004-02
inline constexpr uint32_t kDisplayIdlSchemaVersion = 1U;

/// @brief Fixed `SHA-256` digest byte container for `idl/display.idl`.
/// @satisfies REQ-DS-004-02
using IdlDigestBytes = std::array<uint8_t, 32U>;

/// @brief Expected `SHA-256` digest pinned from `idl/display.idl`.
/// @satisfies REQ-DS-004-02
inline constexpr IdlDigestBytes kExpectedDisplayIdlSha256 = {
    0x2FU,
    0xFAU,
    0x12U,
    0x83U,
    0x95U,
    0x42U,
    0x80U,
    0xCEU,
    0x0EU,
    0x39U,
    0xBAU,
    0xDBU,
    0xE5U,
    0x3EU,
    0x82U,
    0xE9U,
    0x2EU,
    0x80U,
    0x95U,
    0x81U,
    0x25U,
    0x0EU,
    0xE6U,
    0x57U,
    0x00U,
    0x58U,
    0x39U,
    0x08U,
    0x83U,
    0x7AU,
    0xCEU,
    0xD2U,
};

/// @brief Verify that exactly one interface definition file matches the pinned digest.
/// @satisfies REQ-DS-004-02
/// @param candidate Observed `SHA-256` digest bytes.
/// @param observedIdlCount Count of interface definition files found in the build.
/// @return True when one file exists and matches the pinned digest byte for byte.
[[nodiscard]] constexpr bool verifyIdlDigest(const IdlDigestBytes& candidate, uint32_t observedIdlCount) noexcept
{
    if (observedIdlCount != kDisplayIdlFileCount) {
        return false;
    }
    for (size_t i = 0U; i < candidate.size(); ++i) {
        if (candidate[i] != kExpectedDisplayIdlSha256[i]) {
            return false;
        }
    }
    return true;
}

} // namespace dreadnought::proto
