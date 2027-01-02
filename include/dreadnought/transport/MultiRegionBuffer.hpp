#pragma once

#include "dreadnought/proto/OutputGeometryWire.hpp"
#include "dreadnought/transport/SharedBuffer.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

/// @brief Bounded IPC framing, shared-memory transport, arenas, quotas, and tile damage.
namespace dreadnought::transport {

/// @brief Maximum shared-memory segments joined to form one surface frame.
/// @satisfies REQ-DS-003-04
inline constexpr size_t kMaxSegmentsPerFrame = 16U;

/// @brief Maximum aggregate frame byte size across `16` segments (`67108864 B`).
/// @satisfies REQ-DS-003-04
inline constexpr uint64_t kMaxMultiRegionFrameBytes
    = static_cast<uint64_t>(kMaxSegmentsPerFrame) * static_cast<uint64_t>(kMaxSharedRegionBytes);

/// @brief One shared-memory segment attached to a multi-region frame buffer.
/// @satisfies REQ-DS-003-04
struct BufferSegment {
    /// @brief Non-zero shared-memory region identifier.
    uint32_t regionId { 0U };
    /// @brief Segment byte length bounded by `kMaxSharedRegionBytes`.
    size_t byteLength { 0U };
    /// @brief Caller-owned backing byte span.
    std::span<uint8_t> data { };
    /// @brief True when this slot holds an attached segment.
    bool attached { false };
};

/// @brief Resolved segment index and offset locating one pixel row span.
/// @satisfies REQ-DS-003-04
struct PixelSpanLocation {
    /// @brief Zero-based index into attached segments.
    size_t segmentIndex { 0U };
    /// @brief Byte offset within the resolved segment.
    size_t segmentByteOffset { 0U };
    /// @brief Remaining contiguous bytes available from that offset.
    size_t contiguousBytes { 0U };
};

/// @brief Compute minimum `4194304 B` shared-memory segments needed for `totalFrameBytes`.
/// @param totalFrameBytes Aggregate frame byte count.
/// @return Segment count rounded up, or `0` when input is zero.
/// @satisfies REQ-DS-003-04
[[nodiscard]] constexpr size_t requiredSegmentsForBytes(uint64_t totalFrameBytes) noexcept
{
    if (totalFrameBytes == 0ULL) {
        return 0U;
    }
    const uint64_t segCap       = static_cast<uint64_t>(kMaxSharedRegionBytes);
    const uint64_t fullSegments = totalFrameBytes / segCap;
    const uint64_t rem          = totalFrameBytes % segCap;
    return static_cast<size_t>(fullSegments + ((rem != 0ULL) ? 1ULL : 0ULL));
}

/// @brief Multi-region pixel buffer joining up to `16` bounded shared-memory segments.
/// @satisfies REQ-DS-003-04
class MultiRegionBuffer final {
public:
    /// @brief Construct an unconfigured multi-region frame buffer.
    constexpr MultiRegionBuffer() noexcept = default;

    /// @brief Configure image geometry and required segment count before attachment.
    /// @param widthPx Active frame width in pixels.
    /// @param heightPx Active frame height in pixels.
    /// @param strideBytes Row stride in bytes (`4 B` aligned).
    /// @param segmentCount Expected segment count in `[1, kMaxSegmentsPerFrame]`.
    /// @param format Packed `32`-bit pixel format.
    /// @return True when geometry fits inside `kMaxMultiRegionFrameBytes` and `segmentCount`.
    [[nodiscard]] constexpr bool configureLayout(
        uint32_t widthPx, uint32_t heightPx, uint32_t strideBytes, size_t segmentCount, PixelFormat format) noexcept
    {
        if (!isGeometryAndFormatValid(widthPx, heightPx, strideBytes, format)) {
            return false;
        }
        const uint64_t totalBytes = static_cast<uint64_t>(strideBytes) * static_cast<uint64_t>(heightPx);
        const size_t minSegments  = requiredSegmentsForBytes(totalBytes);
        if ((totalBytes > kMaxMultiRegionFrameBytes) || (segmentCount < minSegments)
            || (segmentCount > kMaxSegmentsPerFrame)) {
            return false;
        }
        for (size_t i = 0U; i < m_expectedSegments; ++i) {
            m_segments[i] = BufferSegment { };
        }
        m_widthPx          = widthPx;
        m_heightPx         = heightPx;
        m_strideBytes      = strideBytes;
        m_expectedSegments = segmentCount;
        m_totalFrameBytes  = totalBytes;
        m_attachedCount    = 0U;
        m_configured       = true;
        return true;
    }

    /// @brief Attach one bounded shared-memory segment into slot `index`.
    /// @param index Zero-based segment slot below `segmentCount()`.
    /// @param regionId Non-zero unique shared-memory region identifier.
    /// @param memory Backing byte span bounded by `kMaxSharedRegionBytes`.
    /// @return True when slot, uniqueness, alignment, and capacity checks pass.
    [[nodiscard]] constexpr bool attachSegment(size_t index, uint32_t regionId, std::span<uint8_t> memory) noexcept
    {
        if ((!m_configured) || (index >= m_expectedSegments) || (regionId == 0U)) {
            return false;
        }
        if ((memory.empty()) || (memory.size() > kMaxSharedRegionBytes) || ((memory.size() % 4U) != 0U)) {
            return false;
        }
        if (m_segments[index].attached || hasRegionId(regionId)) {
            return false;
        }
        m_segments[index] = BufferSegment { regionId, memory.size(), memory, true };
        ++m_attachedCount;
        return true;
    }

    /// @brief Test if all expected segments are attached with enough aggregate bytes.
    /// @return True when every slot is populated and capacity covers `totalFrameBytes()`.
    [[nodiscard]] constexpr bool isComplete() const noexcept
    {
        if ((!m_configured) || (m_attachedCount != m_expectedSegments)) {
            return false;
        }
        uint64_t attachedBytes = 0ULL;
        for (size_t i = 0U; i < m_expectedSegments; ++i) {
            attachedBytes += static_cast<uint64_t>(m_segments[i].byteLength);
        }
        return attachedBytes >= m_totalFrameBytes;
    }

    /// @brief Map a linear byte offset to its owning segment and contiguous byte span.
    /// @param byteOffset Zero-based byte offset within the aggregate frame.
    /// @param outLocation Destination segment coordinates written on success.
    /// @return True when the offset resolves inside an attached segment.
    [[nodiscard]] constexpr bool resolvePixelSpan(uint64_t byteOffset, PixelSpanLocation& outLocation) const noexcept
    {
        if ((!isComplete()) || (byteOffset >= m_totalFrameBytes)) {
            return false;
        }
        uint64_t cursor = byteOffset;
        for (size_t i = 0U; i < m_expectedSegments; ++i) {
            const uint64_t segLen = static_cast<uint64_t>(m_segments[i].byteLength);
            if (cursor < segLen) {
                const size_t localOffset      = static_cast<size_t>(cursor);
                outLocation.segmentIndex      = i;
                outLocation.segmentByteOffset = localOffset;
                outLocation.contiguousBytes   = m_segments[i].byteLength - localOffset;
                return true;
            }
            cursor -= segLen;
        }
        return false;
    }

    /// @brief Write one packed `32`-bit pixel at `(x, y)` across the segment array.
    /// @param x Horizontal pixel coordinate below `widthPx`.
    /// @param y Vertical pixel coordinate below `heightPx`.
    /// @param pixel Source `32`-bit pixel value.
    /// @return True when the pixel resolves cleanly within one attached segment.
    [[nodiscard]] constexpr bool writePixel32(uint32_t x, uint32_t y, uint32_t pixel) noexcept
    {
        PixelSpanLocation loc { };
        if (!locatePixel(x, y, loc)) {
            return false;
        }
        std::span<uint8_t> seg          = m_segments[loc.segmentIndex].data;
        seg[loc.segmentByteOffset + 0U] = static_cast<uint8_t>(pixel & 0xFFU);
        seg[loc.segmentByteOffset + 1U] = static_cast<uint8_t>((pixel >> 8U) & 0xFFU);
        seg[loc.segmentByteOffset + 2U] = static_cast<uint8_t>((pixel >> 16U) & 0xFFU);
        seg[loc.segmentByteOffset + 3U] = static_cast<uint8_t>((pixel >> 24U) & 0xFFU);
        ++m_writeCount;
        return true;
    }

    /// @brief Read one packed `32`-bit pixel at `(x, y)` across the segment array.
    /// @param x Horizontal pixel coordinate below `widthPx`.
    /// @param y Vertical pixel coordinate below `heightPx`.
    /// @param outPixel Destination `32`-bit pixel value written on success.
    /// @return True when the pixel resolves cleanly within one attached segment.
    [[nodiscard]] constexpr bool readPixel32(uint32_t x, uint32_t y, uint32_t& outPixel) const noexcept
    {
        PixelSpanLocation loc { };
        if (!locatePixel(x, y, loc)) {
            return false;
        }
        const std::span<uint8_t> seg = m_segments[loc.segmentIndex].data;
        const uint32_t b0            = static_cast<uint32_t>(seg[loc.segmentByteOffset + 0U]);
        const uint32_t b1            = static_cast<uint32_t>(seg[loc.segmentByteOffset + 1U]) << 8U;
        const uint32_t b2            = static_cast<uint32_t>(seg[loc.segmentByteOffset + 2U]) << 16U;
        const uint32_t b3            = static_cast<uint32_t>(seg[loc.segmentByteOffset + 3U]) << 24U;
        outPixel                     = b0 | b1 | b2 | b3;
        return true;
    }

    /// @brief Return configured segment count.
    /// @return Expected segment count bounded by `kMaxSegmentsPerFrame`.
    [[nodiscard]] constexpr size_t segmentCount() const noexcept
    {
        return m_expectedSegments;
    }

    /// @brief Return aggregate frame byte length.
    /// @return Frame size in bytes bounded by `kMaxMultiRegionFrameBytes`.
    [[nodiscard]] constexpr uint64_t totalFrameBytes() const noexcept
    {
        return m_totalFrameBytes;
    }

    /// @brief Return total completed pixel writes through this multi-region buffer.
    /// @return Monotonic write counter.
    [[nodiscard]] constexpr uint64_t writeCount() const noexcept
    {
        return m_writeCount;
    }

private:
    /// @brief Validate image dimensions, row stride alignment, and pixel format.
    /// @param widthPx Active frame width in pixels.
    /// @param heightPx Active frame height in pixels.
    /// @param strideBytes Row stride in bytes (`4 B` aligned).
    /// @param format Packed `32`-bit pixel format.
    /// @return True when geometry and format lie inside protocol limits.
    [[nodiscard]] static constexpr bool isGeometryAndFormatValid(
        uint32_t widthPx, uint32_t heightPx, uint32_t strideBytes, PixelFormat format) noexcept
    {
        if ((format == PixelFormat::Invalid) || (format > PixelFormat::A2R10G10B10)) {
            return false;
        }
        if ((widthPx == 0U) || (heightPx == 0U) || (widthPx > proto::kMaxDimensionPx)
            || (heightPx > proto::kMaxDimensionPx)) {
            return false;
        }
        const uint64_t minStride = static_cast<uint64_t>(widthPx) * proto::kBytesPerPixel32;
        return ((strideBytes % 4U) == 0U) && (static_cast<uint64_t>(strideBytes) >= minStride);
    }

    /// @brief Test if `regionId` is already attached in any active slot.
    /// @param regionId Candidate region identifier.
    /// @return True when duplicate.
    [[nodiscard]] constexpr bool hasRegionId(uint32_t regionId) const noexcept
    {
        for (size_t i = 0U; i < m_expectedSegments; ++i) {
            if ((m_segments[i].attached) && (m_segments[i].regionId == regionId)) {
                return true;
            }
        }
        return false;
    }

    /// @brief Locate segment and byte offset for one `4 B` pixel coordinate.
    /// @param x Horizontal pixel coordinate.
    /// @param y Vertical pixel coordinate.
    /// @param outLocation Resolved segment coordinates.
    /// @return True when all four pixel bytes stay contiguous inside one segment.
    [[nodiscard]] constexpr bool locatePixel(uint32_t x, uint32_t y, PixelSpanLocation& outLocation) const noexcept
    {
        if ((x >= m_widthPx) || (y >= m_heightPx)) {
            return false;
        }
        const uint64_t offset = (static_cast<uint64_t>(y) * static_cast<uint64_t>(m_strideBytes))
            + (static_cast<uint64_t>(x) * proto::kBytesPerPixel32);
        return resolvePixelSpan(offset, outLocation) && (outLocation.contiguousBytes >= 4U);
    }

    /// @brief Fixed array of attached shared-memory segment descriptors.
    std::array<BufferSegment, kMaxSegmentsPerFrame> m_segments { };
    /// @brief Frame width in pixels.
    uint32_t m_widthPx { 0U };
    /// @brief Frame height in pixels.
    uint32_t m_heightPx { 0U };
    /// @brief Row stride in bytes.
    uint32_t m_strideBytes { 0U };
    /// @brief Expected segment count for this layout.
    size_t m_expectedSegments { 0U };
    /// @brief Current count of populated segment slots.
    size_t m_attachedCount { 0U };
    /// @brief Total required frame bytes.
    uint64_t m_totalFrameBytes { 0ULL };
    /// @brief Count of completed pixel writes.
    uint64_t m_writeCount { 0ULL };
    /// @brief True after successful `configureLayout`.
    bool m_configured { false };
};

} // namespace dreadnought::transport
