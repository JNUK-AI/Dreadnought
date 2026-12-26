#pragma once

#include "dreadnought/transport/SharedBuffer.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

/// @brief Bounded IPC framing, shared-memory transport, arenas, quotas, and tile damage.
namespace dreadnought::transport {

/// @brief Default byte alignment for sub-region surface slices (`64 B`).
/// @satisfies REQ-DS-003-05
inline constexpr uint32_t kArenaAlignmentBytes = 64U;

/// @brief Maximum concurrent surface slices tracked inside one arena region.
/// @satisfies REQ-DS-003-05
inline constexpr size_t kMaxArenaSlices = 16U;

/// @brief Round `byteCount` up to the nearest multiple of power-of-two `alignment`.
/// @param byteCount Non-zero requested byte count.
/// @param alignment Power-of-two alignment in bytes.
/// @return Aligned byte count, or `0` on zero input, invalid alignment, or overflow.
/// @satisfies REQ-DS-003-05
[[nodiscard]] constexpr uint32_t alignUpBytes(uint32_t byteCount, uint32_t alignment) noexcept
{
    if ((byteCount == 0U) || (alignment == 0U) || ((alignment & (alignment - 1U)) != 0U)) {
        return 0U;
    }
    const uint64_t aligned
        = (static_cast<uint64_t>(byteCount) + alignment - 1ULL) & ~(static_cast<uint64_t>(alignment) - 1ULL);
    if (aligned > static_cast<uint64_t>(kMaxSharedRegionBytes)) {
        return 0U;
    }
    return static_cast<uint32_t>(aligned);
}

/// @brief Descriptor for one aligned slice allocated inside a shared-memory arena.
/// @satisfies REQ-DS-003-05
struct ArenaSlice {
    /// @brief Monotonic non-zero slice identifier.
    uint32_t sliceId { 0U };
    /// @brief Backing shared-memory region identifier.
    uint32_t regionId { 0U };
    /// @brief Aligned starting byte offset inside the region.
    uint32_t byteOffset { 0U };
    /// @brief Original requested byte length.
    uint32_t byteLength { 0U };
    /// @brief Aligned reserved byte length rounded up to `kArenaAlignmentBytes`.
    uint32_t alignedLength { 0U };
    /// @brief True when this slice remains allocated.
    bool active { false };
};

/// @brief Bump sub-region arena packing aligned slices with in-place exact-size reuse.
/// @satisfies REQ-DS-003-05
class SubRegionArena final {
public:
    /// @brief Construct an uninitialised sub-region arena.
    constexpr SubRegionArena() noexcept = default;

    /// @brief Initialise the arena over one bounded shared-memory region.
    /// @param regionId Non-zero backing shared-memory region identifier.
    /// @param capacityBytes Region capacity aligned to `kArenaAlignmentBytes` up to `4194304 B`.
    /// @return True when region identifier and capacity pass validation.
    [[nodiscard]] constexpr bool init(uint32_t regionId, uint32_t capacityBytes) noexcept
    {
        if ((regionId == 0U) || (capacityBytes == 0U)) {
            return false;
        }
        if ((capacityBytes > kMaxSharedRegionBytes) || ((capacityBytes % kArenaAlignmentBytes) != 0U)) {
            return false;
        }
        for (size_t i = 0U; i < m_slotCount; ++i) {
            m_slices[i] = ArenaSlice { };
        }
        m_regionId    = regionId;
        m_capacity    = capacityBytes;
        m_usedBytes   = 0U;
        m_bumpOffset  = 0U;
        m_slotCount   = 0U;
        m_activeCount = 0U;
        m_nextSliceId = 0U;
        m_initialised = true;
        return true;
    }

    /// @brief Allocate one `64 B`-aligned non-overlapping slice by hole reuse or bump append.
    /// @param requestedBytes Non-zero byte length requested by the caller.
    /// @param outSlice Destination slice descriptor populated on success.
    /// @return True when capacity and slice table limits allow allocation.
    [[nodiscard]] constexpr bool allocateSlice(uint32_t requestedBytes, ArenaSlice& outSlice) noexcept
    {
        if ((!m_initialised) || (m_activeCount >= kMaxArenaSlices)) {
            return false;
        }
        const uint32_t alignedLen = alignUpBytes(requestedBytes, kArenaAlignmentBytes);
        if ((alignedLen == 0U) || (alignedLen > m_capacity)) {
            return false;
        }
        if ((m_activeCount < m_slotCount) && reuseInactiveSlot(requestedBytes, alignedLen, outSlice)) {
            return true;
        }
        const uint64_t nextEnd = static_cast<uint64_t>(m_bumpOffset) + static_cast<uint64_t>(alignedLen);
        if ((m_slotCount >= kMaxArenaSlices) || (nextEnd > static_cast<uint64_t>(m_capacity))) {
            return false;
        }
        ++m_nextSliceId;
        const ArenaSlice slice {
            m_nextSliceId,
            m_regionId,
            m_bumpOffset,
            requestedBytes,
            alignedLen,
            true,
        };
        storeSliceAt(m_slotCount, slice);
        ++m_slotCount;
        m_bumpOffset += alignedLen;
        m_usedBytes += alignedLen;
        ++m_activeCount;
        outSlice = slice;
        return true;
    }

    /// @brief Release one active slice and reset bump storage when the arena becomes empty.
    /// @param sliceId Non-zero slice identifier returned by `allocateSlice`.
    /// @return True when the matching active slice was released.
    [[nodiscard]] constexpr bool releaseSlice(uint32_t sliceId) noexcept
    {
        if ((!m_initialised) || (sliceId == 0U)) {
            return false;
        }
        for (size_t i = 0U; i < m_slotCount; ++i) {
            if ((m_slices[i].active) && (m_slices[i].sliceId == sliceId)) {
                m_slices[i].active = false;
                m_usedBytes -= m_slices[i].alignedLength;
                --m_activeCount;
                if (m_activeCount == 0U) {
                    m_slotCount  = 0U;
                    m_bumpOffset = 0U;
                }
                return true;
            }
        }
        return false;
    }

    /// @brief Return count of active slices inside this arena.
    /// @return Active slice count bounded by `kMaxArenaSlices`.
    [[nodiscard]] constexpr size_t activeSliceCount() const noexcept
    {
        return m_activeCount;
    }

    /// @brief Return total aligned bytes reserved by active slices.
    /// @return Reserved bytes bounded by `capacityBytes()`.
    [[nodiscard]] constexpr uint32_t usedBytes() const noexcept
    {
        return m_usedBytes;
    }

    /// @brief Return total byte capacity configured for this arena.
    /// @return Arena capacity in bytes.
    [[nodiscard]] constexpr uint32_t capacityBytes() const noexcept
    {
        return m_capacity;
    }

    /// @brief Read one active slice descriptor at slot index `index`.
    /// @param index Zero-based slot index below `kMaxArenaSlices`.
    /// @param outSlice Destination descriptor written on success.
    /// @return True when `index` holds an active slice.
    [[nodiscard]] constexpr bool sliceAt(size_t index, ArenaSlice& outSlice) const noexcept
    {
        for (size_t i = 0U; i < m_slotCount; ++i) {
            if ((i == index) && m_slices[i].active) {
                outSlice = m_slices[i];
                return true;
            }
        }
        return false;
    }

private:
    /// @brief Store `slice` at `targetIdx` using constant unrolled slot indices.
    /// @param targetIdx Validated slot index below `kMaxArenaSlices`.
    /// @param slice Validated slice descriptor to write.
    constexpr void storeSliceAt(size_t targetIdx, const ArenaSlice& slice) noexcept
    {
        for (size_t i = 0U; i < kMaxArenaSlices; ++i) {
            if (i == targetIdx) {
                m_slices[i] = slice;
                return;
            }
        }
    }
    /// @brief Reuse an inactive slot large enough for `alignedLen` without wasting table slots.
    /// @param requestedBytes Original requested byte length.
    /// @param alignedLen Aligned reservation length in bytes.
    /// @param outSlice Destination descriptor written on reuse.
    /// @return True when an existing hole accommodated the allocation.
    [[nodiscard]] constexpr bool reuseInactiveSlot(
        uint32_t requestedBytes, uint32_t alignedLen, ArenaSlice& outSlice) noexcept
    {
        for (size_t i = 0U; i < m_slotCount; ++i) {
            if ((!m_slices[i].active) && (m_slices[i].alignedLength >= alignedLen)) {
                ++m_nextSliceId;
                m_slices[i].sliceId    = m_nextSliceId;
                m_slices[i].byteLength = requestedBytes;
                m_slices[i].active     = true;
                m_usedBytes += m_slices[i].alignedLength;
                ++m_activeCount;
                outSlice = m_slices[i];
                return true;
            }
        }
        return false;
    }

    /// @brief Fixed table of active and reusable arena slice descriptors.
    std::array<ArenaSlice, kMaxArenaSlices> m_slices { };
    /// @brief Backing shared-memory region identifier.
    uint32_t m_regionId { 0U };
    /// @brief Total aligned arena capacity in bytes.
    uint32_t m_capacity { 0U };
    /// @brief Sum of aligned lengths across active slices.
    uint32_t m_usedBytes { 0U };
    /// @brief Next append byte offset for fresh bump allocations.
    uint32_t m_bumpOffset { 0U };
    /// @brief High-water slot count inside `m_slices`.
    size_t m_slotCount { 0U };
    /// @brief Active slice count in `m_slices`.
    size_t m_activeCount { 0U };
    /// @brief Monotonic slice identifier generator.
    uint32_t m_nextSliceId { 0U };
    /// @brief True after successful `init`.
    bool m_initialised { false };
};

} // namespace dreadnought::transport
