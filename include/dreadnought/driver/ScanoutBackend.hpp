#pragma once

#include "dreadnought/proto/OutputGeometryWire.hpp"

#include <cstdint>
#include <span>

/// @brief Ring-3 scanout backend contracts, framebuffer driver, and output registry.
namespace dreadnought::driver {

/// @brief Synchronised presentation mechanism permitted across `ScanoutBackend`.
/// @satisfies REQ-DS-004-06
enum class FlipMode : uint8_t {
    /// @brief Atomic vertical-blanking page flip between off-screen buffers.
    VBlankAtomic = 0U,
    /// @brief Monotonic top-to-bottom flush anchored to a vertical-blanking epoch.
    VBlankScanlineFlush = 1U,
};

/// @brief Result code returned by abstract scanout backend operations.
/// @satisfies REQ-DS-004-06
enum class FlipResult : uint8_t {
    /// @brief Mode change or frame presentation succeeded cleanly.
    Ok = 0U,
    /// @brief Requested output mode failed validation checks.
    InvalidMode = 1U,
    /// @brief Supplied pixel buffer did not match active geometry.
    BufferMismatch = 2U,
    /// @brief Underlying display backend rejected the request.
    DeviceFault = 3U,
};

/// @brief Mode-setting configuration passed across `ScanoutBackend`.
/// @satisfies REQ-DS-004-06
struct OutputModeConfig {
    /// @brief Wire geometry descriptor defining resolution, stride, refresh, and scale.
    proto::OutputModeWire mode { };
    /// @brief Required `VBlank`-synchronised flip mode.
    FlipMode flipMode { FlipMode::VBlankAtomic };
};

/// @brief Abstract mode-setting and presentation contract isolating register `MMIO`.
/// @satisfies REQ-DS-004-06
class ScanoutBackend {
public:
    /// @brief Construct default scanout backend base instance.
    ScanoutBackend() noexcept = default;
    /// @brief Destroy scanout backend polymorphically.
    virtual ~ScanoutBackend() noexcept = default;
    /// @brief Copy construction disabled for polymorphic backend interfaces.
    ScanoutBackend(const ScanoutBackend&) = delete;
    /// @brief Copy assignment disabled for polymorphic backend interfaces.
    ScanoutBackend& operator=(const ScanoutBackend&) = delete;
    /// @brief Move construction disabled for polymorphic backend interfaces.
    ScanoutBackend(ScanoutBackend&&) noexcept = delete;
    /// @brief Move assignment disabled for polymorphic backend interfaces.
    ScanoutBackend& operator=(ScanoutBackend&&) noexcept = delete;

    /// @brief Configure one active output mode on this backend.
    /// @param config Target validated mode and flip policy.
    /// @return `FlipResult::Ok` when mode-setting succeeds.
    [[nodiscard]] virtual FlipResult configureMode(const OutputModeConfig& config) noexcept = 0;

    /// @brief Present one completed off-screen pixel buffer during `VBlank`.
    /// @param pixels Read-only span containing packed `32`-bit scanout pixels.
    /// @return `FlipResult::Ok` when presentation succeeds.
    [[nodiscard]] virtual FlipResult presentBackbuffer(std::span<const uint8_t> pixels) noexcept = 0;

    /// @brief Return the currently configured output mode descriptor.
    /// @return Active `OutputModeConfig` record.
    [[nodiscard]] virtual OutputModeConfig activeMode() const noexcept = 0;

    /// @brief Return the count of successfully presented frames.
    /// @return Monotonic frame presentation counter.
    [[nodiscard]] virtual uint64_t presentCount() const noexcept = 0;
};

} // namespace dreadnought::driver
