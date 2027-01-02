#pragma once

#include "dreadnought/calibrator/CalibrationTableStore.hpp"
#include "dreadnought/colour/CalibrationPipeline.hpp"
#include "dreadnought/proto/OutputGeometryWire.hpp"

#include <cstdint>

/// @brief Tear-free swapchain leases, off-screen composition, `VBlank` flips, and multi-output clipping.
namespace dreadnought::compositor {

/// @brief Target monitor viewport in logical desktop coordinates and physical pixels.
/// @satisfies REQ-DS-005-06
struct OutputClipViewport {
    /// @brief Non-zero target display output identifier.
    uint32_t outputId { 0U };
    /// @brief Output rectangle positioned inside the logical desktop graph.
    proto::PixelRect32 logicalBounds { };
    /// @brief Output horizontal backing resolution in physical pixels.
    uint32_t physicalWidthPx { 0U };
    /// @brief Output vertical backing resolution in physical pixels.
    uint32_t physicalHeightPx { 0U };
    /// @brief Milli-scale `HiDPI` density factor (`1000` equals `1.0x`).
    uint32_t scaleMilli { proto::kMinScaleMilli };
    /// @brief Active calibration table generation bound to this output.
    calibrator::TableGeneration calibrationGeneration { 1ULL };
};

/// @brief Tile-aligned clipped surface bounds paired with output scale and calibration.
/// @satisfies REQ-DS-005-06
struct ClippedTileBatch {
    /// @brief Target display output identifier.
    uint32_t outputId { 0U };
    /// @brief True when the surface overlaps this output viewport.
    bool intersects { false };
    /// @brief Tile-aligned clipped region inside output physical pixel bounds.
    proto::PixelRect32 physicalClipBounds { };
    /// @brief Number of `64x64` tile columns spanning `physicalClipBounds`.
    uint32_t tileCols { 0U };
    /// @brief Number of `64x64` tile rows spanning `physicalClipBounds`.
    uint32_t tileRows { 0U };
    /// @brief Total tile count (`tileCols * tileRows`).
    uint32_t tileCount { 0U };
    /// @brief Target output milli-scale density factor.
    uint32_t scaleMilli { proto::kMinScaleMilli };
    /// @brief Target output calibration table generation.
    calibrator::TableGeneration calibrationGeneration { 0ULL };
};

/// @brief Clipper splitting spanning surfaces into per-output scale-aware dirty tiles.
/// @satisfies REQ-DS-005-06
class MultiOutputClipper final {
public:
    /// @brief Clip one logical surface rectangle onto one target output tile grid.
    /// @param surfaceLogical Surface bounds in desktop logical pixel coordinates.
    /// @param viewport Target output logical bounds, physical size, scale, and calibration.
    /// @param outBatch Destination clipped tile batch populated on success.
    /// @return True when inputs validate cleanly (even when `outBatch.intersects` is false).
    [[nodiscard]] constexpr bool clipSurfaceToOutput(const proto::PixelRect32& surfaceLogical,
        const OutputClipViewport& viewport, ClippedTileBatch& outBatch) noexcept
    {
        outBatch = ClippedTileBatch { };
        if (!isViewportValid(viewport) || (surfaceLogical.width == 0U) || (surfaceLogical.height == 0U)) {
            return false;
        }
        outBatch.outputId              = viewport.outputId;
        outBatch.scaleMilli            = viewport.scaleMilli;
        outBatch.calibrationGeneration = viewport.calibrationGeneration;

        const int64_t sRight  = static_cast<int64_t>(surfaceLogical.x) + static_cast<int64_t>(surfaceLogical.width);
        const int64_t sBottom = static_cast<int64_t>(surfaceLogical.y) + static_cast<int64_t>(surfaceLogical.height);
        const int64_t oRight
            = static_cast<int64_t>(viewport.logicalBounds.x) + static_cast<int64_t>(viewport.logicalBounds.width);
        const int64_t oBottom
            = static_cast<int64_t>(viewport.logicalBounds.y) + static_cast<int64_t>(viewport.logicalBounds.height);
        const int64_t ovLeft = (static_cast<int64_t>(surfaceLogical.x) > static_cast<int64_t>(viewport.logicalBounds.x))
            ? static_cast<int64_t>(surfaceLogical.x)
            : static_cast<int64_t>(viewport.logicalBounds.x);
        const int64_t ovTop  = (static_cast<int64_t>(surfaceLogical.y) > static_cast<int64_t>(viewport.logicalBounds.y))
            ? static_cast<int64_t>(surfaceLogical.y)
            : static_cast<int64_t>(viewport.logicalBounds.y);
        const int64_t ovRight  = (sRight < oRight) ? sRight : oRight;
        const int64_t ovBottom = (sBottom < oBottom) ? sBottom : oBottom;
        if ((ovLeft >= ovRight) || (ovTop >= ovBottom)) {
            return true;
        }
        const uint32_t localW = static_cast<uint32_t>(ovRight - ovLeft);
        const uint32_t localH = static_cast<uint32_t>(ovBottom - ovTop);
        const proto::PixelRect32 localOverlap {
            static_cast<int32_t>(ovLeft - viewport.logicalBounds.x),
            static_cast<int32_t>(ovTop - viewport.logicalBounds.y),
            localW,
            localH,
        };
        populatePhysicalBatch(localOverlap, viewport, outBatch);
        if (outBatch.intersects) {
            ++m_clippedBatches;
        }
        return true;
    }

    /// @brief Materialise one clipped `64x64` physical tile rectangle by linear index.
    /// @param batch Clipped batch produced by `clipSurfaceToOutput`.
    /// @param tileIndex Zero-based index below `batch.tileCount`.
    /// @param outTile Destination tile rectangle clipped to `physicalClipBounds`.
    /// @return True when `tileIndex` addresses a valid tile inside `batch`.
    [[nodiscard]] static constexpr bool tileAt(
        const ClippedTileBatch& batch, uint32_t tileIndex, proto::PixelRect32& outTile) noexcept
    {
        if ((!batch.intersects) || (batch.tileCols == 0U) || (tileIndex >= batch.tileCount)) {
            outTile = proto::PixelRect32 { };
            return false;
        }
        const uint32_t col   = tileIndex % batch.tileCols;
        const uint32_t row   = tileIndex / batch.tileCols;
        const uint32_t tileX = static_cast<uint32_t>(batch.physicalClipBounds.x) + (col * colour::kCalibrationTilePx);
        const uint32_t tileY = static_cast<uint32_t>(batch.physicalClipBounds.y) + (row * colour::kCalibrationTilePx);
        const uint32_t endX  = static_cast<uint32_t>(batch.physicalClipBounds.x) + batch.physicalClipBounds.width;
        const uint32_t endY  = static_cast<uint32_t>(batch.physicalClipBounds.y) + batch.physicalClipBounds.height;
        const uint32_t remW  = endX - tileX;
        const uint32_t remH  = endY - tileY;
        outTile              = proto::PixelRect32 {
            static_cast<int32_t>(tileX),
            static_cast<int32_t>(tileY),
            (remW < colour::kCalibrationTilePx) ? remW : colour::kCalibrationTilePx,
            (remH < colour::kCalibrationTilePx) ? remH : colour::kCalibrationTilePx,
        };
        return true;
    }

    /// @brief Return cumulative count of intersecting output clip batches emitted.
    /// @return Monotonic intersecting batch count.
    [[nodiscard]] constexpr uint64_t clippedBatches() const noexcept
    {
        return m_clippedBatches;
    }

private:
    /// @brief Validate non-empty logical bounds and signed `32`-bit right/bottom edges.
    /// @param bounds Candidate logical viewport rectangle.
    /// @return True when dimensions fit `kMaxDimensionPx` and edges fit in `int32_t`.
    [[nodiscard]] static constexpr bool isLogicalBoundsValid(const proto::PixelRect32& bounds) noexcept
    {
        if ((bounds.width == 0U) || (bounds.height == 0U) || (bounds.width > proto::kMaxDimensionPx)
            || (bounds.height > proto::kMaxDimensionPx)) {
            return false;
        }
        const int64_t maxEdge = 2147483647LL;
        return ((static_cast<int64_t>(bounds.x) + static_cast<int64_t>(bounds.width)) <= maxEdge)
            && ((static_cast<int64_t>(bounds.y) + static_cast<int64_t>(bounds.height)) <= maxEdge);
    }

    /// @brief Validate viewport identifier, scale factor, calibration generation, and extents.
    /// @param viewport Candidate output viewport metadata.
    /// @return True when all viewport parameters stay within supported bounds.
    [[nodiscard]] static constexpr bool isViewportValid(const OutputClipViewport& viewport) noexcept
    {
        if ((viewport.outputId == 0U) || (viewport.calibrationGeneration == 0ULL)
            || (!isLogicalBoundsValid(viewport.logicalBounds))) {
            return false;
        }
        const uint32_t maxPhysical = proto::kMaxDimensionPx * 4U;
        if ((viewport.physicalWidthPx == 0U) || (viewport.physicalHeightPx == 0U)
            || (viewport.physicalWidthPx > maxPhysical) || (viewport.physicalHeightPx > maxPhysical)) {
            return false;
        }
        return proto::isValidScaleMilli(viewport.scaleMilli);
    }

    /// @brief Scale local logical bounds to physical pixels and snap outward to `64x64` tiles.
    /// @param localOverlap Overlap rectangle relative to viewport origin.
    /// @param viewport Target output metadata.
    /// @param outBatch Destination clipped tile batch.
    static constexpr void populatePhysicalBatch(
        const proto::PixelRect32& localOverlap, const OutputClipViewport& viewport, ClippedTileBatch& outBatch) noexcept
    {
        const uint64_t localLeft   = static_cast<uint64_t>(localOverlap.x);
        const uint64_t localTop    = static_cast<uint64_t>(localOverlap.y);
        const uint64_t localRight  = localLeft + static_cast<uint64_t>(localOverlap.width);
        const uint64_t localBottom = localTop + static_cast<uint64_t>(localOverlap.height);
        const uint64_t scale       = static_cast<uint64_t>(viewport.scaleMilli);
        const uint64_t physL       = (localLeft * scale) / 1000ULL;
        const uint64_t physT       = (localTop * scale) / 1000ULL;
        const uint64_t physR       = ((localRight * scale) + 999ULL) / 1000ULL;
        const uint64_t physB       = ((localBottom * scale) + 999ULL) / 1000ULL;
        const uint64_t maxW        = static_cast<uint64_t>(viewport.physicalWidthPx);
        const uint64_t maxH        = static_cast<uint64_t>(viewport.physicalHeightPx);
        const uint64_t clampR      = (physR < maxW) ? physR : maxW;
        const uint64_t clampB      = (physB < maxH) ? physB : maxH;
        const uint64_t tileSz      = static_cast<uint64_t>(colour::kCalibrationTilePx);
        const uint64_t snapL       = (physL / tileSz) * tileSz;
        const uint64_t snapT       = (physT / tileSz) * tileSz;
        const uint64_t snapEnd     = ceilDiv(clampR, tileSz) * tileSz;
        const uint64_t snapBot     = ceilDiv(clampB, tileSz) * tileSz;
        const uint64_t endX        = (snapEnd < maxW) ? snapEnd : maxW;
        const uint64_t endY        = (snapBot < maxH) ? snapBot : maxH;
        if ((snapL >= endX) || (snapT >= endY)) {
            return;
        }
        const uint32_t width        = static_cast<uint32_t>(endX - snapL);
        const uint32_t height       = static_cast<uint32_t>(endY - snapT);
        outBatch.intersects         = true;
        outBatch.physicalClipBounds = proto::PixelRect32 {
            static_cast<int32_t>(snapL),
            static_cast<int32_t>(snapT),
            width,
            height,
        };
        outBatch.tileCols  = static_cast<uint32_t>(ceilDiv(width, tileSz));
        outBatch.tileRows  = static_cast<uint32_t>(ceilDiv(height, tileSz));
        outBatch.tileCount = outBatch.tileCols * outBatch.tileRows;
    }

    /// @brief Compute overflow-safe ceiling division for positive divisors.
    /// @param numerator Non-negative dividend.
    /// @param divisor Positive divisor.
    /// @return Ceiling quotient without intermediate addition overflow.
    [[nodiscard]] static constexpr uint64_t ceilDiv(uint64_t numerator, uint64_t divisor) noexcept
    {
        return (numerator / divisor) + (((numerator % divisor) != 0ULL) ? 1ULL : 0ULL);
    }

    /// @brief Cumulative count of intersecting clipped batches produced.
    uint64_t m_clippedBatches { 0ULL };
};

/// @brief Delegate one multi-output clip operation to `clipper`.
/// @param clipper Active multi-output clipper instance.
/// @param surfaceLogical Surface bounds in desktop logical coordinates.
/// @param viewport Target output viewport metadata.
/// @param outBatch Destination clipped tile batch populated on success.
/// @return True when inputs validate cleanly.
/// @satisfies REQ-DS-005-06
[[nodiscard]] constexpr bool clipSurfaceToOutput(MultiOutputClipper& clipper, const proto::PixelRect32& surfaceLogical,
    const OutputClipViewport& viewport, ClippedTileBatch& outBatch) noexcept
{
    return clipper.clipSurfaceToOutput(surfaceLogical, viewport, outBatch);
}

} // namespace dreadnought::compositor
