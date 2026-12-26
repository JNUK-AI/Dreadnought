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
    0x81U,
    0x96U,
    0x13U,
    0x98U,
    0x4AU,
    0xC2U,
    0x82U,
    0xB0U,
    0xEFU,
    0x4AU,
    0xAAU,
    0x2CU,
    0xA8U,
    0xF1U,
    0xF6U,
    0xBAU,
    0xACU,
    0xBEU,
    0x70U,
    0x2CU,
    0x63U,
    0xD0U,
    0x46U,
    0x04U,
    0xB3U,
    0xE5U,
    0x0AU,
    0x1CU,
    0x90U,
    0x64U,
    0xE2U,
    0x6FU,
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
