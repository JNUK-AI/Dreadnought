#pragma once

#include "dreadnought/driver/ScanoutBackend.hpp"
#include "dreadnought/proto/OutputGeometryWire.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>

/// @brief Ring-3 scanout backend contracts, framebuffer driver, and output registry.
namespace dreadnought::driver {

/// @brief Required processor privilege level (`Ring-3`) for display drivers.
/// @satisfies REQ-DS-004-01
inline constexpr uint8_t kUserspaceRingCpl = 3U;

/// @brief Status codes reported during `Ring-3` framebuffer driver initialisation.
/// @satisfies REQ-DS-004-01
enum class DriverStatus : uint8_t {
    /// @brief Driver initialised cleanly inside `Ring-3`.
    Ok = 0U,
    /// @brief Initialisation rejected execution outside `Ring-3`.
    KernelRingRejected = 1U,
    /// @brief Supplied framebuffer mode failed geometry validation.
    InvalidMode = 2U,
    /// @brief Backing span held fewer bytes than required for one frame.
    BufferTooSmall = 3U,
    /// @brief Operation required prior successful driver initialisation.
    Uninitialised = 4U,
};

/// @brief Backing descriptor for one linear framebuffer scanout surface.
/// @satisfies REQ-DS-004-01
struct LinearFramebufferInfo {
    /// @brief Active mode configuration matching the backing buffer.
    OutputModeConfig modeConfig { };
    /// @brief Observed caller execution ring (`3` required for `Ring-3`).
    uint8_t ringCpl { kUserspaceRingCpl };
    /// @brief Writable span covering the mapped linear framebuffer bytes.
    std::span<uint8_t> framebufferBytes { };
};

/// @brief `Ring-3` linear framebuffer driver implementing `ScanoutBackend`.
/// @satisfies REQ-DS-004-01
class FramebufferDriver final : public ScanoutBackend {
public:
    /// @brief Construct an uninitialised `Ring-3` framebuffer driver.
    FramebufferDriver() noexcept = default;
    /// @brief Destroy framebuffer driver cleanly.
    ~FramebufferDriver() noexcept override = default;
    /// @brief Copy construction disabled to preserve unique backing span ownership.
    FramebufferDriver(const FramebufferDriver&) = delete;
    /// @brief Copy assignment disabled to preserve unique backing span ownership.
    FramebufferDriver& operator=(const FramebufferDriver&) = delete;
    /// @brief Move construction disabled for stable driver instances.
    FramebufferDriver(FramebufferDriver&&) noexcept = delete;
    /// @brief Move assignment disabled for stable driver instances.
    FramebufferDriver& operator=(FramebufferDriver&&) noexcept = delete;

    /// @brief Initialise the driver strictly at `Ring-3` with validated backing storage.
    /// @param info Linear framebuffer backing descriptor and execution ring.
    /// @return `DriverStatus::Ok` when validation succeeds.
    [[nodiscard]] DriverStatus initialise(const LinearFramebufferInfo& info) noexcept
    {
        if (info.ringCpl != kUserspaceRingCpl) {
            return DriverStatus::KernelRingRejected;
        }
        if ((!proto::validateOutputMode(info.modeConfig.mode)) || (!isValidFlipMode(info.modeConfig.flipMode))) {
            return DriverStatus::InvalidMode;
        }
        const uint64_t requiredBytes = static_cast<uint64_t>(info.modeConfig.mode.strideBytes)
            * static_cast<uint64_t>(info.modeConfig.mode.heightPx);
        if (static_cast<uint64_t>(info.framebufferBytes.size()) < requiredBytes) {
            return DriverStatus::BufferTooSmall;
        }
        m_modeConfig       = info.modeConfig;
        m_framebufferBytes = info.framebufferBytes;
        m_requiredBytes    = static_cast<size_t>(requiredBytes);
        m_initialised      = true;
        return DriverStatus::Ok;
    }

    /// @brief Return true when the driver completed `Ring-3` initialisation.
    /// @return Initialisation status flag.
    [[nodiscard]] bool isInitialised() const noexcept
    {
        return m_initialised;
    }

    /// @brief Update the active output mode while verifying backing buffer capacity.
    /// @param config Target mode configuration.
    /// @return `FlipResult::Ok` when the mode fits the mapped framebuffer span.
    [[nodiscard]] FlipResult configureMode(const OutputModeConfig& config) noexcept override
    {
        if (!m_initialised) {
            return FlipResult::DeviceFault;
        }
        if ((!proto::validateOutputMode(config.mode)) || (!isValidFlipMode(config.flipMode))) {
            return FlipResult::InvalidMode;
        }
        const uint64_t requiredBytes
            = static_cast<uint64_t>(config.mode.strideBytes) * static_cast<uint64_t>(config.mode.heightPx);
        if (static_cast<uint64_t>(m_framebufferBytes.size()) < requiredBytes) {
            return FlipResult::BufferMismatch;
        }
        m_modeConfig    = config;
        m_requiredBytes = static_cast<size_t>(requiredBytes);
        return FlipResult::Ok;
    }

    /// @brief Copy one completed off-screen backbuffer into the linear framebuffer.
    /// @param pixels Read-only span covering exactly one frame of bytes.
    /// @return `FlipResult::Ok` when copy and counter update succeed.
    [[nodiscard]] FlipResult presentBackbuffer(std::span<const uint8_t> pixels) noexcept override
    {
        if (!m_initialised) {
            return FlipResult::DeviceFault;
        }
        if (pixels.size() != m_requiredBytes) {
            return FlipResult::BufferMismatch;
        }
        std::copy_n(pixels.data(), m_requiredBytes, m_framebufferBytes.data());
        ++m_presentCount;
        return FlipResult::Ok;
    }

    /// @brief Return the active output mode configuration.
    /// @return Current `OutputModeConfig` value.
    [[nodiscard]] OutputModeConfig activeMode() const noexcept override
    {
        return m_modeConfig;
    }

    /// @brief Return total presented frame count.
    /// @return Count of accepted backbuffer presentations.
    [[nodiscard]] uint64_t presentCount() const noexcept override
    {
        return m_presentCount;
    }

private:
    /// @brief Return true when `flipMode` names a supported `VBlank` presentation mode.
    /// @param flipMode Candidate flip mode enumerator.
    /// @return True for `VBlankAtomic` or `VBlankScanlineFlush`.
    [[nodiscard]] static constexpr bool isValidFlipMode(FlipMode flipMode) noexcept
    {
        return (flipMode == FlipMode::VBlankAtomic) || (flipMode == FlipMode::VBlankScanlineFlush);
    }

    /// @brief Currently active mode and flip configuration.
    OutputModeConfig m_modeConfig { };
    /// @brief Caller-owned `Ring-3` framebuffer byte span.
    std::span<uint8_t> m_framebufferBytes { };
    /// @brief Required frame byte count for active mode.
    size_t m_requiredBytes { 0U };
    /// @brief Monotonic count of successful frame presentations.
    uint64_t m_presentCount { 0ULL };
    /// @brief True after successful `Ring-3` initialisation.
    bool m_initialised { false };
};

} // namespace dreadnought::driver
