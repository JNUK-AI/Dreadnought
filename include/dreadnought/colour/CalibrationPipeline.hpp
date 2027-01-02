#pragma once

#include "dreadnought/proto/OutputGeometryWire.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

/// @brief Colour spaces, legacy `sRGB` fallback, linear-light blending, and tile calibration.
namespace dreadnought::colour {

/// @brief Magic tag identifying a valid `CalibrationLut` payload (`"CLUT"`).
/// @satisfies REQ-DS-001-02
inline constexpr uint32_t kCalibrationLutMagic = 0x434C5554U;

/// @brief Tile width and height in pixels for dirty-tile calibration passes.
/// @satisfies REQ-DS-001-02
inline constexpr uint32_t kCalibrationTilePx = 64U;

/// @brief Number of entries per channel in the `1D` `VCGT` table.
/// @satisfies REQ-DS-001-02
inline constexpr uint32_t kVcgtEntryCount = 256U;

/// @brief Grid side length of the compact `3D` `LUT` delta cube.
/// @satisfies REQ-DS-001-02
inline constexpr uint32_t kLut3dGridDim = 8U;

/// @brief Signed channel adjustment stored at one `3D` `LUT` lattice node.
/// @satisfies REQ-DS-001-02
struct Lut3dDelta {
    /// @brief Signed red delta in `[-127, 127]`.
    int8_t dr { 0 };
    /// @brief Signed green delta in `[-127, 127]`.
    int8_t dg { 0 };
    /// @brief Signed blue delta in `[-127, 127]`.
    int8_t db { 0 };
    /// @brief Reserved padding byte, equal to zero.
    int8_t reserved { 0 };
};

/// @brief Combined `1D` `VCGT` and `3D` `LUT` display calibration payload.
/// @satisfies REQ-DS-001-02
struct CalibrationLut {
    /// @brief Format magic equal to `kCalibrationLutMagic`.
    uint32_t magic { kCalibrationLutMagic };
    /// @brief Channel entry count equal to `kVcgtEntryCount`.
    uint32_t vcgtEntries { kVcgtEntryCount };
    /// @brief Lattice edge size equal to `kLut3dGridDim`.
    uint32_t gridDimension3d { kLut3dGridDim };
    /// @brief Total payload byte count (`2816 B`).
    uint32_t payloadBytes { 2816U };
    /// @brief One-dimensional red `VCGT` transfer table.
    std::array<uint8_t, kVcgtEntryCount> vcgtRed { };
    /// @brief One-dimensional green `VCGT` transfer table.
    std::array<uint8_t, kVcgtEntryCount> vcgtGreen { };
    /// @brief One-dimensional blue `VCGT` transfer table.
    std::array<uint8_t, kVcgtEntryCount> vcgtBlue { };
    /// @brief Compact `8x8x8` `3D` `LUT` signed delta lattice.
    std::array<Lut3dDelta, 512U> lut3dNodes { };
};

/// @brief Non-owning view over an `A8R8G8B8` frame buffer for calibration passes.
/// @satisfies REQ-DS-001-02
struct FrameSurfaceView {
    /// @brief Mutable pixel span backing the frame buffer.
    std::span<uint32_t> pixels { };
    /// @brief Active frame width in pixels.
    uint32_t widthPx { 0U };
    /// @brief Active frame height in pixels.
    uint32_t heightPx { 0U };
    /// @brief Scanline pitch in `32`-bit pixels.
    uint32_t stridePixels { 0U };
};

/// @brief Dirty-tile calibration stage enforcing post-compositing execution before scanout.
/// @satisfies REQ-DS-001-02
class CalibrationPipeline final {
public:
    /// @brief Start one frame calibration pass tied to a snapshotted table generation.
    /// @param tableGeneration Non-zero active calibration table generation.
    /// @param dirtyTileCount Number of dirty `64x64` tiles requiring calibration.
    /// @return True when the frame calibration pass opens cleanly.
    [[nodiscard]] constexpr bool beginFrame(uint64_t tableGeneration, uint32_t dirtyTileCount) noexcept
    {
        if (tableGeneration == 0ULL) {
            return false;
        }
        m_activeGeneration = tableGeneration;
        m_expectedTiles    = dirtyTileCount;
        m_calibratedTiles  = 0U;
        if (m_hasSeenTiles) {
            m_seenTiles.fill(0ULL);
            m_hasSeenTiles = false;
        }
        m_frameOpen = true;
        return true;
    }

    /// @brief Apply `1D` `VCGT` and `3D` `LUT` calibration to one dirty `64x64` tile.
    /// @param frame Target off-screen frame buffer view.
    /// @param dirtyTile Tile-aligned rectangle clipped to frame bounds.
    /// @param lut Valid calibration table snapshotted for this frame.
    /// @return True when all pixels inside `dirtyTile` receive calibration.
    [[nodiscard]] constexpr bool applyTileCalibration(
        FrameSurfaceView& frame, const proto::PixelRect32& dirtyTile, const CalibrationLut& lut) noexcept
    {
        if ((!m_frameOpen) || (!isHeaderValid(lut)) || (!isTileValid(frame, dirtyTile))) {
            return false;
        }
        applyPixels(frame, dirtyTile, lut);
        if (markTileCalibrated(dirtyTile)) {
            ++m_calibratedTiles;
        }
        m_totalPixelsCalibrated += static_cast<uint64_t>(dirtyTile.width) * static_cast<uint64_t>(dirtyTile.height);
        return true;
    }

    /// @brief Return true when every expected dirty tile finished calibration.
    /// @return True when scanout can proceed legally.
    [[nodiscard]] constexpr bool isReadyForScanout() const noexcept
    {
        return (m_frameOpen) && (m_calibratedTiles >= m_expectedTiles);
    }

    /// @brief Close the active frame pass and mark it cleared for scanout.
    /// @return True when calibration completed before scanout was requested.
    [[nodiscard]] constexpr bool finishScanout() noexcept
    {
        if (!isReadyForScanout()) {
            return false;
        }
        m_frameOpen = false;
        return true;
    }

    /// @brief Return the number of dirty tiles calibrated in the active frame.
    /// @return Calibrated tile count.
    [[nodiscard]] constexpr uint32_t calibratedTiles() const noexcept
    {
        return m_calibratedTiles;
    }

    /// @brief Return total pixels calibrated across all frames.
    /// @return Cumulative calibrated pixel count.
    [[nodiscard]] constexpr uint64_t totalPixelsCalibrated() const noexcept
    {
        return m_totalPixelsCalibrated;
    }

    /// @brief Return the table generation snapshotted for the active frame.
    /// @return Active generation number, or zero before the first frame.
    [[nodiscard]] constexpr uint64_t activeGeneration() const noexcept
    {
        return m_activeGeneration;
    }

private:
    /// @brief Return true when `lut` carries expected header dimensions and byte size.
    /// @param lut Candidate calibration table header to inspect.
    /// @return True when header metadata matches fixed layout constants.
    [[nodiscard]] static constexpr bool isHeaderValid(const CalibrationLut& lut) noexcept
    {
        const bool magicOk = lut.magic == kCalibrationLutMagic;
        const bool sizeOk  = (lut.vcgtEntries == kVcgtEntryCount) && (lut.gridDimension3d == kLut3dGridDim)
            && (lut.payloadBytes == 2816U);
        return magicOk && sizeOk;
    }

    /// @brief Return true when `frame` holds valid dimensions, stride, and backing span.
    /// @param frame Target pixel buffer view.
    /// @return True when pixel storage covers `stridePixels * heightPx`.
    [[nodiscard]] static constexpr bool isFrameViewValid(const FrameSurfaceView& frame) noexcept
    {
        if ((frame.widthPx == 0U) || (frame.heightPx == 0U) || (frame.widthPx > proto::kMaxDimensionPx)
            || (frame.heightPx > proto::kMaxDimensionPx) || (frame.stridePixels < frame.widthPx)) {
            return false;
        }
        const uint64_t requiredPixels
            = static_cast<uint64_t>(frame.stridePixels) * static_cast<uint64_t>(frame.heightPx);
        return static_cast<uint64_t>(frame.pixels.size()) >= requiredPixels;
    }

    /// @brief Return true when `dirtyTile` fits safely inside `frame`.
    /// @param frame Target pixel buffer view.
    /// @param tile Candidate tile-aligned damage rectangle.
    /// @return True when tile origin, alignment, extent, and backing span are valid.
    [[nodiscard]] static constexpr bool isTileValid(
        const FrameSurfaceView& frame, const proto::PixelRect32& tile) noexcept
    {
        if ((!isFrameViewValid(frame)) || (tile.x < 0) || (tile.y < 0)) {
            return false;
        }
        const uint32_t ux = static_cast<uint32_t>(tile.x);
        const uint32_t uy = static_cast<uint32_t>(tile.y);
        if (((ux % kCalibrationTilePx) != 0U) || ((uy % kCalibrationTilePx) != 0U)) {
            return false;
        }
        const bool sizeOk = (tile.width > 0U) && (tile.height > 0U) && (tile.width <= kCalibrationTilePx)
            && (tile.height <= kCalibrationTilePx);
        const uint64_t endX = static_cast<uint64_t>(ux) + static_cast<uint64_t>(tile.width);
        const uint64_t endY = static_cast<uint64_t>(uy) + static_cast<uint64_t>(tile.height);
        return sizeOk && (endX <= static_cast<uint64_t>(frame.widthPx))
            && (endY <= static_cast<uint64_t>(frame.heightPx));
    }

    /// @brief Clamp an adjusted integer channel value to `[0, 255]`.
    /// @param base Unsigned channel value from the `1D` `VCGT` table.
    /// @param delta Signed lattice correction from the `3D` `LUT`.
    /// @return Clamped `8`-bit channel value stored in a `uint32_t`.
    [[nodiscard]] static constexpr uint32_t clampChannel(uint32_t base, int8_t delta) noexcept
    {
        const int32_t sum = static_cast<int32_t>(base) + static_cast<int32_t>(delta);
        if (sum < 0) {
            return 0U;
        } else if (sum > 255) {
            return 255U;
        } else {
            return static_cast<uint32_t>(sum);
        }
    }

    /// @brief Transform every pixel inside one validated dirty tile in place.
    /// @param frame Mutable frame buffer view.
    /// @param tile Validated tile rectangle.
    /// @param lut Validated calibration table.
    static constexpr void applyPixels(
        FrameSurfaceView& frame, const proto::PixelRect32& tile, const CalibrationLut& lut) noexcept
    {
        uint32_t* const base       = frame.pixels.data();
        const uint8_t* const vr    = lut.vcgtRed.data();
        const uint8_t* const vg    = lut.vcgtGreen.data();
        const uint8_t* const vb    = lut.vcgtBlue.data();
        const Lut3dDelta* const l3 = lut.lut3dNodes.data();
        const uint32_t startX      = static_cast<uint32_t>(tile.x);
        const uint32_t startY      = static_cast<uint32_t>(tile.y);

        for (uint32_t rowIdx = 0U; rowIdx < tile.height; ++rowIdx) {
            const size_t rowOffset = (static_cast<size_t>(startY + rowIdx) * static_cast<size_t>(frame.stridePixels))
                + static_cast<size_t>(startX);
            uint32_t* const row = base + rowOffset;
            for (uint32_t colIdx = 0U; colIdx < tile.width; ++colIdx) {
                const uint32_t px      = row[colIdx];
                const uint32_t alpha   = px & 0xFF000000U;
                const uint32_t r1      = static_cast<uint32_t>(vr[(px >> 16U) & 0xFFU]);
                const uint32_t g1      = static_cast<uint32_t>(vg[(px >> 8U) & 0xFFU]);
                const uint32_t b1      = static_cast<uint32_t>(vb[px & 0xFFU]);
                const uint32_t lutIdx  = ((r1 >> 5U) << 6U) | ((g1 >> 5U) << 3U) | (b1 >> 5U);
                const Lut3dDelta delta = l3[lutIdx];
                const uint32_t r2      = clampChannel(r1, delta.dr);
                const uint32_t g2      = clampChannel(g1, delta.dg);
                const uint32_t b2      = clampChannel(b1, delta.db);
                row[colIdx]            = alpha | (r2 << 16U) | (g2 << 8U) | b2;
            }
        }
    }

    /// @brief Record a tile coordinate in the `65536`-bit per-frame deduplication set.
    /// @param tile Validated dirty tile rectangle.
    /// @return True when this tile was not yet calibrated during the active frame.
    [[nodiscard]] constexpr bool markTileCalibrated(const proto::PixelRect32& tile) noexcept
    {
        const uint32_t tx = static_cast<uint32_t>(tile.x) / kCalibrationTilePx;
        const uint32_t ty = static_cast<uint32_t>(tile.y) / kCalibrationTilePx;
        if ((tx >= 256U) || (ty >= 256U)) {
            return true;
        }
        const size_t index = (static_cast<size_t>(ty) << 8U) | static_cast<size_t>(tx);
        const size_t word  = index >> 6U;
        const uint64_t bit = 1ULL << (index & 63U);
        if ((m_seenTiles[word] & bit) != 0ULL) {
            return false;
        }
        m_seenTiles[word] |= bit;
        m_hasSeenTiles = true;
        return true;
    }

    /// @brief Table generation snapshotted for the active frame pass.
    uint64_t m_activeGeneration { 0ULL };
    /// @brief Dirty tile count expected before scanout clearance.
    uint32_t m_expectedTiles { 0U };
    /// @brief Distinct dirty tile count calibrated in the active frame pass.
    uint32_t m_calibratedTiles { 0U };
    /// @brief Cumulative pixel count calibrated across all frames.
    uint64_t m_totalPixelsCalibrated { 0ULL };
    /// @brief Fixed `65536`-bit set preventing duplicate tile aliasing up to `16384x16384`.
    std::array<uint64_t, 1024U> m_seenTiles { };
    /// @brief True when `m_seenTiles` holds at least one marked tile bit.
    bool m_hasSeenTiles { false };
    /// @brief True while one frame calibration pass remains open.
    bool m_frameOpen { false };
};

/// @brief Delegate one dirty-tile calibration pass to `pipeline`.
/// @param pipeline Active frame calibration pipeline instance.
/// @param frame Target off-screen frame buffer view.
/// @param dirtyTile Tile-aligned damage rectangle.
/// @param lut Valid calibration table snapshotted for this frame.
/// @return True when calibration succeeds on `dirtyTile`.
/// @satisfies REQ-DS-001-02
[[nodiscard]] constexpr bool applyTileCalibration(CalibrationPipeline& pipeline, FrameSurfaceView& frame,
    const proto::PixelRect32& dirtyTile, const CalibrationLut& lut) noexcept
{
    return pipeline.applyTileCalibration(frame, dirtyTile, lut);
}

} // namespace dreadnought::colour
