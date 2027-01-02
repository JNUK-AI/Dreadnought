#pragma once

#include "dreadnought/proto/OutputGeometryWire.hpp"

#include <cstddef>
#include <cstdint>
#include <span>

/// @brief Bounded IPC framing, shared-memory transport, arenas, quotas, and tile damage.
namespace dreadnought::transport {

/// @brief Hardware virtual memory page size in bytes (`4 kB`).
/// @satisfies REQ-DS-003-02
inline constexpr size_t kSharedPageBytes = 4096U;

/// @brief Maximum `4 kB` pages allowed inside one `VictoriOS` shared-memory region.
/// @satisfies REQ-DS-003-02
inline constexpr size_t kMaxSharedRegionPages = 1024U;

/// @brief Maximum byte capacity of one `VictoriOS` shared-memory region (`4194304 B`).
/// @satisfies REQ-DS-003-02
inline constexpr size_t kMaxSharedRegionBytes = kMaxSharedRegionPages * kSharedPageBytes;

/// @brief Supported pixel encodings carried inside `32`-bit shared buffers.
/// @satisfies REQ-DS-003-02
enum class PixelFormat : uint8_t {
    /// @brief Uninitialised or unsupported pixel encoding.
    Invalid = 0U,
    /// @brief `8`-bit alpha, red, green, blue packed in `32` bits.
    A8R8G8B8 = 1U,
    /// @brief `8`-bit unused, red, green, blue packed in `32` bits.
    X8R8G8B8 = 2U,
    /// @brief `2`-bit alpha and `10`-bit colour channels packed in `32` bits.
    A2R10G10B10 = 3U,
};

/// @brief Access permission state modelling `kFlagSharedMaxWrite` sealing.
/// @satisfies REQ-DS-003-02
enum class BufferAccessMode : uint8_t {
    /// @brief Caller can read pixels only.
    ReadOnly = 0U,
    /// @brief Caller can read and write pixels before sealing.
    ReadWrite = 1U,
    /// @brief Write rights permanently sealed after frame submission.
    SealedReadOnly = 2U,
};

/// @brief Geometry, alignment, and permission descriptor for one shared-memory pixel view.
/// @satisfies REQ-DS-003-02
struct SharedBufferDesc {
    /// @brief Non-zero shared-memory region identifier.
    uint32_t regionId { 0U };
    /// @brief Active pixel width bounded by `proto::kMaxDimensionPx`.
    uint32_t widthPx { 0U };
    /// @brief Active pixel height bounded by `proto::kMaxDimensionPx`.
    uint32_t heightPx { 0U };
    /// @brief Byte distance between consecutive pixel rows (`4 B` aligned).
    uint32_t strideBytes { 0U };
    /// @brief Starting byte offset inside the backing shared-memory region.
    uint32_t byteOffset { 0U };
    /// @brief Packed `32`-bit pixel encoding.
    PixelFormat format { PixelFormat::Invalid };
    /// @brief Active read/write or sealed access state.
    BufferAccessMode accessMode { BufferAccessMode::ReadOnly };
};

/// @brief Bounds-checked shared-memory pixel view with irreversible write sealing.
/// @satisfies REQ-DS-003-02
class SharedBuffer final {
public:
    /// @brief Construct an unbound shared-memory buffer view.
    constexpr SharedBuffer() noexcept = default;

    /// @brief Bind a validated pixel descriptor to one caller-owned shared-memory span.
    /// @param desc Region descriptor specifying dimensions, stride, offset, and mode.
    /// @param regionMemory Backing byte span inside one shared-memory region.
    /// @return True when geometry, alignment, and byte bounds pass overflow-free checks.
    [[nodiscard]] constexpr bool bind(const SharedBufferDesc& desc, std::span<uint8_t> regionMemory) noexcept
    {
        if (m_valid && (m_desc.accessMode == BufferAccessMode::SealedReadOnly)) {
            return false;
        }
        if (!validateDescriptorGeometry(desc)) {
            return false;
        }
        const uint64_t requiredBytes = static_cast<uint64_t>(desc.strideBytes) * static_cast<uint64_t>(desc.heightPx);
        const uint64_t endByte       = static_cast<uint64_t>(desc.byteOffset) + requiredBytes;
        const uint64_t cap           = static_cast<uint64_t>(regionMemory.size());
        if ((cap > kMaxSharedRegionBytes) || (endByte > cap)) {
            return false;
        }
        m_desc       = desc;
        m_memory     = regionMemory.subspan(desc.byteOffset, static_cast<size_t>(requiredBytes));
        m_byteLength = static_cast<size_t>(requiredBytes);
        m_valid      = true;
        return true;
    }

    /// @brief Permanently seal write access on this view (models `kFlagSharedMaxWrite`).
    /// @return True when the view is valid and sealed.
    [[nodiscard]] constexpr bool sealReadOnly() noexcept
    {
        if (!m_valid) {
            return false;
        }
        m_desc.accessMode = BufferAccessMode::SealedReadOnly;
        return true;
    }

    /// @brief Release a bound buffer view after scanout retirement.
    constexpr void releaseAfterRetirement() noexcept
    {
        m_desc       = SharedBufferDesc { };
        m_memory     = std::span<uint8_t> { };
        m_byteLength = 0U;
        m_valid      = false;
    }

    /// @brief Read one packed `32`-bit little-endian pixel inside validated bounds.
    /// @param x Horizontal pixel coordinate below `widthPx`.
    /// @param y Vertical pixel coordinate below `heightPx`.
    /// @param outPixel Destination `32`-bit pixel value written on success.
    /// @return True when coordinates fall within the valid view.
    [[nodiscard]] constexpr bool readPixel32(uint32_t x, uint32_t y, uint32_t& outPixel) const noexcept
    {
        size_t offset = 0U;
        if (!pixelOffset(x, y, offset)) {
            return false;
        }
        const uint32_t b0 = static_cast<uint32_t>(m_memory[offset + 0U]);
        const uint32_t b1 = static_cast<uint32_t>(m_memory[offset + 1U]) << 8U;
        const uint32_t b2 = static_cast<uint32_t>(m_memory[offset + 2U]) << 16U;
        const uint32_t b3 = static_cast<uint32_t>(m_memory[offset + 3U]) << 24U;
        outPixel          = b0 | b1 | b2 | b3;
        return true;
    }

    /// @brief Write one packed `32`-bit little-endian pixel when write access stays open.
    /// @param x Horizontal pixel coordinate below `widthPx`.
    /// @param y Vertical pixel coordinate below `heightPx`.
    /// @param pixel Source `32`-bit pixel value.
    /// @return True when access is `ReadWrite` and coordinates fall within bounds.
    [[nodiscard]] constexpr bool writePixel32(uint32_t x, uint32_t y, uint32_t pixel) noexcept
    {
        if (m_desc.accessMode != BufferAccessMode::ReadWrite) {
            return false;
        }
        size_t offset = 0U;
        if (!pixelOffset(x, y, offset)) {
            return false;
        }
        m_memory[offset + 0U] = static_cast<uint8_t>(pixel & 0xFFU);
        m_memory[offset + 1U] = static_cast<uint8_t>((pixel >> 8U) & 0xFFU);
        m_memory[offset + 2U] = static_cast<uint8_t>((pixel >> 16U) & 0xFFU);
        m_memory[offset + 3U] = static_cast<uint8_t>((pixel >> 24U) & 0xFFU);
        ++m_writeCount;
        return true;
    }

    /// @brief Test if this buffer view holds a validated backing span.
    /// @return True after a successful `bind` call.
    [[nodiscard]] constexpr bool isValid() const noexcept
    {
        return m_valid;
    }

    /// @brief Return total mapped byte length of the bound pixel view.
    /// @return Byte length bounded by `kMaxSharedRegionBytes`.
    [[nodiscard]] constexpr size_t byteLength() const noexcept
    {
        return m_byteLength;
    }

    /// @brief Return total completed pixel writes performed through this view.
    /// @return Monotonic write counter.
    [[nodiscard]] constexpr uint64_t writeCount() const noexcept
    {
        return m_writeCount;
    }

    /// @brief Return current access mode of this buffer view.
    /// @return Active `BufferAccessMode` enumerator.
    [[nodiscard]] constexpr BufferAccessMode accessMode() const noexcept
    {
        return m_desc.accessMode;
    }

    /// @brief Return the validated descriptor bound to this view.
    /// @return Copy of the bound `SharedBufferDesc`.
    [[nodiscard]] constexpr SharedBufferDesc descriptor() const noexcept
    {
        return m_desc;
    }

private:
    /// @brief Validate dimensions, format, alignment, and stride without overflow.
    /// @param desc Candidate buffer descriptor.
    /// @return True when geometry invariants hold.
    [[nodiscard]] static constexpr bool validateDescriptorGeometry(const SharedBufferDesc& desc) noexcept
    {
        if ((desc.regionId == 0U) || (desc.format == PixelFormat::Invalid) || (desc.format > PixelFormat::A2R10G10B10)
            || (desc.accessMode > BufferAccessMode::SealedReadOnly)) {
            return false;
        }
        const bool dimsOk = (desc.widthPx > 0U) && (desc.heightPx > 0U) && (desc.widthPx <= proto::kMaxDimensionPx)
            && (desc.heightPx <= proto::kMaxDimensionPx);
        if (!dimsOk) {
            return false;
        }
        const uint64_t minStride = static_cast<uint64_t>(desc.widthPx) * proto::kBytesPerPixel32;
        const bool aligned       = ((desc.strideBytes % 4U) == 0U) && ((desc.byteOffset % 4U) == 0U);
        return aligned && (static_cast<uint64_t>(desc.strideBytes) >= minStride);
    }

    /// @brief Compute checked byte offset for pixel `(x, y)` inside `m_memory`.
    /// @param x Horizontal pixel coordinate.
    /// @param y Vertical pixel coordinate.
    /// @param outOffset Destination byte offset written on success.
    /// @return True when `(x, y)` lies strictly inside the bound image.
    [[nodiscard]] constexpr bool pixelOffset(uint32_t x, uint32_t y, size_t& outOffset) const noexcept
    {
        if ((!m_valid) || (x >= m_desc.widthPx) || (y >= m_desc.heightPx)) {
            return false;
        }
        const uint64_t offset = (static_cast<uint64_t>(y) * static_cast<uint64_t>(m_desc.strideBytes))
            + (static_cast<uint64_t>(x) * proto::kBytesPerPixel32);
        if ((offset + 4ULL) > static_cast<uint64_t>(m_byteLength)) {
            return false;
        }
        outOffset = static_cast<size_t>(offset);
        return true;
    }

    /// @brief Validated descriptor metadata.
    SharedBufferDesc m_desc { };
    /// @brief Non-owning subspan over the shared-memory backing bytes.
    std::span<uint8_t> m_memory { };
    /// @brief Byte length covered by `m_memory`.
    size_t m_byteLength { 0U };
    /// @brief Count of accepted `writePixel32` calls.
    uint64_t m_writeCount { 0ULL };
    /// @brief True after successful `bind`.
    bool m_valid { false };
};

} // namespace dreadnought::transport
