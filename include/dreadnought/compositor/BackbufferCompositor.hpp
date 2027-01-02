#pragma once

#include "dreadnought/calibrator/CalibrationTableStore.hpp"
#include "dreadnought/colour/CalibrationPipeline.hpp"
#include "dreadnought/colour/PixelEncoding.hpp"
#include "dreadnought/proto/OutputGeometryWire.hpp"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>

/// @brief Tear-free swapchain leases, off-screen composition, `VBlank` flips, and multi-output clipping.
namespace dreadnought::compositor {

/// @brief Maximum surface layers composited onto one output backbuffer.
/// @satisfies REQ-DS-005-02
inline constexpr size_t kMaxCompositeLayers = 16U;

/// @brief Read-only view of one client surface layer staged for composition.
/// @satisfies REQ-DS-005-02
struct SurfaceLayerView {
    /// @brief Packed `32`-bit pixel source span.
    std::span<const uint32_t> pixels { };
    /// @brief Layer width in output pixels.
    uint32_t widthPx { 0U };
    /// @brief Layer height in output pixels.
    uint32_t heightPx { 0U };
    /// @brief Source scanline pitch in pixels.
    uint32_t stridePixels { 0U };
    /// @brief Destination horizontal origin in output pixels.
    int32_t dstX { 0 };
    /// @brief Destination vertical origin in output pixels.
    int32_t dstY { 0 };
    /// @brief Packed pixel format for decoding into linear light.
    colour::PixelEncodingKind encoding { colour::PixelEncodingKind::A8R8G8B8 };
    /// @brief True when layer skips alpha blending over background pixels.
    bool opaque { true };
};

/// @brief Off-screen backbuffer destination paired with the live scanout pointer guard.
/// @satisfies REQ-DS-005-02
struct BackbufferTarget {
    /// @brief Non-zero swapchain buffer identifier assigned to this backbuffer.
    uint32_t bufferId { 0U };
    /// @brief Mutable off-screen pixel buffer receiving blended and calibrated tiles.
    std::span<uint32_t> pixels { };
    /// @brief Active scanout base pointer rejected to prevent tearing aliasing.
    const uint32_t* activeScanoutPtr { nullptr };
    /// @brief Target backbuffer width in pixels.
    uint32_t widthPx { 0U };
    /// @brief Target backbuffer height in pixels.
    uint32_t heightPx { 0U };
    /// @brief Target scanline pitch in pixels.
    uint32_t stridePixels { 0U };
};

/// @brief Summary emitted after off-screen blending and dirty-tile calibration finish.
/// @satisfies REQ-DS-005-02
struct CompositedFrame {
    /// @brief Backbuffer identifier ready for `VBlank` scheduling.
    uint32_t bufferId { 0U };
    /// @brief Frame sequence identifier assigned to this composition pass.
    uint64_t frameSequence { 0ULL };
    /// @brief Calibration table generation snapshotted for this frame.
    calibrator::TableGeneration calibrationGeneration { 0ULL };
    /// @brief Number of dirty `64x64` tiles blended and calibrated.
    uint32_t tilesProcessed { 0U };
    /// @brief True when all writes targeted an off-screen non-aliased backbuffer.
    bool offscreenStaged { false };
    /// @brief True when calibration executed after blending on every dirty tile.
    bool calibratedBeforeScanout { false };
    /// @brief True when the frame passes every prerequisite for `VBlank` flip.
    bool readyForVBlankFlip { false };
};

/// @brief Input bundle describing layers, dirty tiles, and calibration snapshot.
/// @satisfies REQ-DS-005-02
struct DirtyTileBatchInput {
    /// @brief Ordered bottom-to-top surface layers to blend.
    std::span<const SurfaceLayerView> layers { };
    /// @brief Tile-aligned `64x64` dirty rectangles clipped to target dimensions.
    std::span<const proto::PixelRect32> dirtyTiles { };
    /// @brief Non-null pointer to the calibration table snapshot for this output frame.
    const calibrator::CalibrationSnapshot* calibration { nullptr };
    /// @brief Non-zero monotonic frame sequence identifier.
    uint64_t frameSequence { 0ULL };
};

/// @brief Off-screen compositor blending layers in linear light before dirty-tile calibration.
/// @satisfies REQ-DS-005-02
class BackbufferCompositor final {
public:
    /// @brief Blend all layers and calibrate every dirty tile strictly off-screen.
    /// @param target Off-screen backbuffer guarded against scanout pointer aliasing.
    /// @param input Layer stack, dirty tile list, calibration snapshot, and sequence.
    /// @param outFrame Destination summary populated on success.
    /// @return True when blending, calibration, and scanout clearance all succeed.
    [[nodiscard]] constexpr bool compositeDirtyTiles(
        BackbufferTarget& target, const DirtyTileBatchInput& input, CompositedFrame& outFrame) noexcept
    {
        outFrame = CompositedFrame { };
        if (!validateInputs(target, input)) {
            return false;
        }
        const uint32_t tileCount = static_cast<uint32_t>(input.dirtyTiles.size());
        if (!m_calibration.beginFrame(input.calibration->generation, tileCount)) {
            return false;
        }
        colour::FrameSurfaceView view { target.pixels, target.widthPx, target.heightPx, target.stridePixels };
        if (!processAllTiles(target, input, view)) {
            return false;
        }
        if (!m_calibration.finishScanout()) {
            return false;
        }
        outFrame = CompositedFrame {
            target.bufferId,
            input.frameSequence,
            input.calibration->generation,
            tileCount,
            true,
            true,
            true,
        };
        ++m_completedFrames;
        return true;
    }

    /// @brief Return total count of completed off-screen composited frames.
    /// @return Monotonic completed frame count.
    [[nodiscard]] constexpr uint64_t completedFrames() const noexcept
    {
        return m_completedFrames;
    }

private:
    /// @brief Build compile-time `8`-bit `sRGB` to `16`-bit linear lookup table.
    /// @tparam Is Compile-time index pack covering `0..255`.
    /// @return `256`-entry linear intensity table.
    template <size_t... Is>
    [[nodiscard]] static constexpr std::array<uint16_t, sizeof...(Is)> buildEotf8Table(
        std::index_sequence<Is...>) noexcept
    {
        return { colour::srgb16ToLinear16(static_cast<uint16_t>(Is * 257U))... };
    }

    /// @brief Build compile-time toe `OETF` table covering linear values `[0, 1023]`.
    /// @tparam Is Compile-time index pack covering `0..255`.
    /// @return `256`-entry `8`-bit `sRGB` toe table.
    template <size_t... Is>
    [[nodiscard]] static constexpr std::array<uint8_t, sizeof...(Is)> buildToeOetfTable(
        std::index_sequence<Is...>) noexcept
    {
        return { static_cast<uint8_t>(
            ((static_cast<uint32_t>(colour::linear16ToSrgb16(static_cast<uint16_t>((Is << 2U) | 1U))) * 255U) + 32895U)
            >> 16U)... };
    }

    /// @brief Build compile-time main `OETF` table covering linear values `[0, 65535]`.
    /// @tparam Is Compile-time index pack covering `0..255`.
    /// @return `256`-entry `8`-bit `sRGB` main table.
    template <size_t... Is>
    [[nodiscard]] static constexpr std::array<uint8_t, sizeof...(Is)> buildMainOetfTable(
        std::index_sequence<Is...>) noexcept
    {
        return { static_cast<uint8_t>(
            ((static_cast<uint32_t>(colour::linear16ToSrgb16(static_cast<uint16_t>((Is << 8U) | Is))) * 255U) + 32895U)
            >> 16U)... };
    }

    /// @brief Return true when active scanout does not overlap any pixel in `target`.
    /// @param target Off-screen backbuffer descriptor.
    /// @return True when both buffers occupy disjoint address ranges.
    [[nodiscard]] static constexpr bool isAliasFree(const BackbufferTarget& target) noexcept
    {
        if ((target.activeScanoutPtr == nullptr) || target.pixels.empty()) {
            return true;
        }
        if consteval {
            return target.activeScanoutPtr != target.pixels.data();
        } else {
            const std::uintptr_t dstStart  = std::bit_cast<std::uintptr_t>(target.pixels.data());
            const std::uintptr_t dstEnd    = dstStart + target.pixels.size_bytes();
            const std::uintptr_t scanStart = std::bit_cast<std::uintptr_t>(target.activeScanoutPtr);
            const uint64_t scanBytes       = static_cast<uint64_t>(target.stridePixels)
                * static_cast<uint64_t>(target.heightPx) * static_cast<uint64_t>(sizeof(uint32_t));
            const std::uintptr_t scanEnd = (scanBytes <= static_cast<uint64_t>(UINTPTR_MAX - scanStart))
                ? (scanStart + static_cast<std::uintptr_t>(scanBytes))
                : UINTPTR_MAX;
            const bool overlaps          = (scanStart < dstEnd) && (scanEnd > dstStart);
            return !overlaps;
        }
    }

    /// @brief Validate target buffer identifier, bounded dimensions, and scanline stride.
    /// @param target Off-screen backbuffer descriptor.
    /// @return True when target geometry satisfies protocol bounds.
    [[nodiscard]] static constexpr bool isTargetGeometryValid(const BackbufferTarget& target) noexcept
    {
        if ((target.bufferId == 0U) || (target.widthPx == 0U) || (target.heightPx == 0U)) {
            return false;
        }
        return (target.widthPx <= proto::kMaxDimensionPx) && (target.heightPx <= proto::kMaxDimensionPx)
            && (target.stridePixels >= target.widthPx);
    }

    /// @brief Validate target buffers, scanout non-aliasing, layer count, and snapshot.
    /// @param target Off-screen backbuffer descriptor.
    /// @param input Batch layers, dirty tiles, and calibration snapshot.
    /// @return True when inputs satisfy all off-screen staging preconditions.
    [[nodiscard]] static constexpr bool validateInputs(
        const BackbufferTarget& target, const DirtyTileBatchInput& input) noexcept
    {
        if ((!isTargetGeometryValid(target)) || (input.frameSequence == 0ULL)) {
            return false;
        }
        const uint64_t required = static_cast<uint64_t>(target.stridePixels) * static_cast<uint64_t>(target.heightPx);
        if ((static_cast<uint64_t>(target.pixels.size()) < required) || (!isAliasFree(target))
            || (input.layers.size() > kMaxCompositeLayers) || input.dirtyTiles.empty()) {
            return false;
        }
        return (input.calibration != nullptr) && (input.calibration->generation != 0ULL);
    }

    /// @brief Return true when `layer` holds valid dimensions and backing storage.
    /// @param layer Layer view to inspect.
    /// @return True when `layer` covers `stridePixels * heightPx` with a valid format.
    [[nodiscard]] static constexpr bool isLayerValid(const SurfaceLayerView& layer) noexcept
    {
        if ((layer.widthPx == 0U) || (layer.heightPx == 0U) || (layer.stridePixels < layer.widthPx)) {
            return false;
        }
        if ((layer.encoding != colour::PixelEncodingKind::A8R8G8B8)
            && (layer.encoding != colour::PixelEncodingKind::A2R10G10B10)) {
            return false;
        }
        const uint64_t required = static_cast<uint64_t>(layer.stridePixels) * static_cast<uint64_t>(layer.heightPx);
        return static_cast<uint64_t>(layer.pixels.size()) >= required;
    }

    /// @brief Blend one translucent `A8R8G8B8` pixel in `16`-bit linear light.
    /// @param srcPacked Source `A8R8G8B8` pixel word.
    /// @param dstPacked Destination `A8R8G8B8` pixel word.
    /// @return Composited opaque `A8R8G8B8` pixel word.
    [[nodiscard]] static constexpr uint32_t blendArgb8Linear(uint32_t srcPacked, uint32_t dstPacked) noexcept
    {
        static constexpr std::array<uint16_t, 256U> kEotf8    = buildEotf8Table(std::make_index_sequence<256U> { });
        static constexpr std::array<uint8_t, 256U> kToeOetf8  = buildToeOetfTable(std::make_index_sequence<256U> { });
        static constexpr std::array<uint8_t, 256U> kMainOetf8 = buildMainOetfTable(std::make_index_sequence<256U> { });

        const uint32_t sa    = ((srcPacked >> 24U) & 0xFFU) * 257U;
        const uint32_t invSa = 65535U - sa;
        const uint32_t lr    = ((static_cast<uint32_t>(kEotf8[(srcPacked >> 16U) & 0xFFU]) * sa)
                                   + (static_cast<uint32_t>(kEotf8[(dstPacked >> 16U) & 0xFFU]) * invSa) + 32768U)
            >> 16U;
        const uint32_t lg = ((static_cast<uint32_t>(kEotf8[(srcPacked >> 8U) & 0xFFU]) * sa)
                                + (static_cast<uint32_t>(kEotf8[(dstPacked >> 8U) & 0xFFU]) * invSa) + 32768U)
            >> 16U;
        const uint32_t lb = ((static_cast<uint32_t>(kEotf8[srcPacked & 0xFFU]) * sa)
                                + (static_cast<uint32_t>(kEotf8[dstPacked & 0xFFU]) * invSa) + 32768U)
            >> 16U;
        const uint32_t r8
            = (lr < 1024U) ? static_cast<uint32_t>(kToeOetf8[lr >> 2U]) : static_cast<uint32_t>(kMainOetf8[lr >> 8U]);
        const uint32_t g8
            = (lg < 1024U) ? static_cast<uint32_t>(kToeOetf8[lg >> 2U]) : static_cast<uint32_t>(kMainOetf8[lg >> 8U]);
        const uint32_t b8
            = (lb < 1024U) ? static_cast<uint32_t>(kToeOetf8[lb >> 2U]) : static_cast<uint32_t>(kMainOetf8[lb >> 8U]);
        return 0xFF000000U | (r8 << 16U) | (g8 << 8U) | b8;
    }

    /// @brief Blend one clipped horizontal span of `layer` onto `dstRow`.
    /// @param dstRow Mutable backbuffer row starting at the overlap origin.
    /// @param srcRow Read-only source layer row starting at the overlap origin.
    /// @param width Number of pixels inside the horizontal overlap.
    /// @param layer Layer metadata describing format and opacity.
    static constexpr void blendRow(
        uint32_t* dstRow, const uint32_t* srcRow, uint32_t width, const SurfaceLayerView& layer) noexcept
    {
        if (layer.encoding == colour::PixelEncodingKind::A2R10G10B10) {
            blendRow10Bit(dstRow, srcRow, width, layer.opaque);
            return;
        }
        if (layer.opaque) {
            for (uint32_t c = 0U; c < width; ++c) {
                dstRow[c] = srcRow[c] | 0xFF000000U;
            }
            return;
        }
        for (uint32_t c = 0U; c < width; ++c) {
            const uint32_t sp  = srcRow[c];
            const uint32_t sa8 = (sp >> 24U) & 0xFFU;
            if (sa8 == 255U) {
                dstRow[c] = sp;
            } else if (sa8 != 0U) {
                dstRow[c] = blendArgb8Linear(sp, dstRow[c]);
            } else {
                static_cast<void>(sp);
            }
        }
    }

    /// @brief Blend one horizontal span of `A2R10G10B10` pixels into an `A8R8G8B8` backbuffer.
    /// @param dstRow Mutable backbuffer row starting at the overlap origin.
    /// @param srcRow Read-only `10`-bit source row starting at the overlap origin.
    /// @param width Number of pixels inside the horizontal overlap.
    /// @param opaque When true, force source alpha to full coverage.
    static constexpr void blendRow10Bit(uint32_t* dstRow, const uint32_t* srcRow, uint32_t width, bool opaque) noexcept
    {
        for (uint32_t c = 0U; c < width; ++c) {
            colour::LinearRgba fg { };
            colour::LinearRgba bg { };
            const bool fgOk = colour::decodeToLinear(srcRow[c], colour::PixelEncodingKind::A2R10G10B10, fg);
            const bool bgOk = colour::decodeToLinear(dstRow[c], colour::PixelEncodingKind::A8R8G8B8, bg);
            if (fgOk && bgOk) {
                if (opaque) {
                    fg.a = colour::kLinearChannelMax;
                }
                const colour::LinearRgba mixed = colour::blendLinearOver(fg, bg);
                uint32_t packed                = 0U;
                if (colour::encodeFromLinear(mixed, colour::PixelEncodingKind::A8R8G8B8, packed)) {
                    dstRow[c] = packed;
                }
            }
        }
    }

    /// @brief Validate that a dirty tile lies strictly within target backbuffer bounds.
    /// @param target Off-screen backbuffer descriptor.
    /// @param tile Candidate dirty tile rectangle.
    /// @return True when tile origin, alignment, extent, and end edges lie in bounds.
    [[nodiscard]] static constexpr bool isTileInTarget(
        const BackbufferTarget& target, const proto::PixelRect32& tile) noexcept
    {
        if ((tile.x < 0) || (tile.y < 0) || (tile.width == 0U) || (tile.height == 0U)) {
            return false;
        }
        const uint32_t ux = static_cast<uint32_t>(tile.x);
        const uint32_t uy = static_cast<uint32_t>(tile.y);
        if (((ux % colour::kCalibrationTilePx) != 0U) || ((uy % colour::kCalibrationTilePx) != 0U)) {
            return false;
        }
        if ((tile.width > colour::kCalibrationTilePx) || (tile.height > colour::kCalibrationTilePx)) {
            return false;
        }
        const uint64_t endX = static_cast<uint64_t>(ux) + static_cast<uint64_t>(tile.width);
        const uint64_t endY = static_cast<uint64_t>(uy) + static_cast<uint64_t>(tile.height);
        return (endX <= static_cast<uint64_t>(target.widthPx)) && (endY <= static_cast<uint64_t>(target.heightPx));
    }

    /// @brief Composite one layer clipped against one dirty tile rectangle.
    /// @param target Off-screen backbuffer descriptor.
    /// @param tile Validated dirty tile rectangle.
    /// @param layer Validated surface layer view.
    static constexpr void blendLayerOntoTile(
        BackbufferTarget& target, const proto::PixelRect32& tile, const SurfaceLayerView& layer) noexcept
    {
        const int64_t lRight  = static_cast<int64_t>(layer.dstX) + static_cast<int64_t>(layer.widthPx);
        const int64_t lBottom = static_cast<int64_t>(layer.dstY) + static_cast<int64_t>(layer.heightPx);
        const int64_t tRight  = static_cast<int64_t>(tile.x) + static_cast<int64_t>(tile.width);
        const int64_t tBottom = static_cast<int64_t>(tile.y) + static_cast<int64_t>(tile.height);
        int64_t ovLeft        = (static_cast<int64_t>(tile.x) > static_cast<int64_t>(layer.dstX))
            ? static_cast<int64_t>(tile.x)
            : static_cast<int64_t>(layer.dstX);
        int64_t ovTop         = (static_cast<int64_t>(tile.y) > static_cast<int64_t>(layer.dstY))
            ? static_cast<int64_t>(tile.y)
            : static_cast<int64_t>(layer.dstY);
        int64_t ovRight       = (tRight < lRight) ? tRight : lRight;
        int64_t ovBottom      = (tBottom < lBottom) ? tBottom : lBottom;
        const int64_t maxW    = static_cast<int64_t>(target.widthPx);
        const int64_t maxH    = static_cast<int64_t>(target.heightPx);
        ovLeft                = (ovLeft < 0) ? 0 : ovLeft;
        ovTop                 = (ovTop < 0) ? 0 : ovTop;
        ovRight               = (ovRight > maxW) ? maxW : ovRight;
        ovBottom              = (ovBottom > maxH) ? maxH : ovBottom;
        if ((ovLeft >= ovRight) || (ovTop >= ovBottom)) {
            return;
        }
        const uint32_t ovW = static_cast<uint32_t>(ovRight - ovLeft);
        const uint32_t ovH = static_cast<uint32_t>(ovBottom - ovTop);
        const size_t dstX  = static_cast<size_t>(ovLeft);
        const size_t dstY  = static_cast<size_t>(ovTop);
        const size_t srcX  = static_cast<size_t>(ovLeft - static_cast<int64_t>(layer.dstX));
        const size_t srcY  = static_cast<size_t>(ovTop - static_cast<int64_t>(layer.dstY));
        for (uint32_t r = 0U; r < ovH; ++r) {
            const size_t dstOff = ((dstY + static_cast<size_t>(r)) * static_cast<size_t>(target.stridePixels)) + dstX;
            const size_t srcOff = ((srcY + static_cast<size_t>(r)) * static_cast<size_t>(layer.stridePixels)) + srcX;
            blendRow(target.pixels.data() + dstOff, layer.pixels.data() + srcOff, ovW, layer);
        }
    }

    /// @brief Reject out-of-bounds or duplicate dirty tiles before modifying target pixels.
    /// @param target Off-screen backbuffer descriptor.
    /// @param dirtyTiles Candidate dirty tile rectangles for the active frame.
    /// @return True when every dirty tile lies in bounds and appears exactly once.
    [[nodiscard]] constexpr bool validateAndDeduplicateTiles(
        const BackbufferTarget& target, std::span<const proto::PixelRect32> dirtyTiles) noexcept
    {
        if (m_batchHasSeen) {
            m_batchTileSeen.fill(0ULL);
            m_batchHasSeen = false;
        }
        for (size_t t = 0U; t < dirtyTiles.size(); ++t) {
            if (!isTileInTarget(target, dirtyTiles[t])) {
                return false;
            }
            const uint32_t tx = static_cast<uint32_t>(dirtyTiles[t].x) / colour::kCalibrationTilePx;
            const uint32_t ty = static_cast<uint32_t>(dirtyTiles[t].y) / colour::kCalibrationTilePx;
            if ((tx >= 256U) || (ty >= 256U)) {
                return false;
            }
            const size_t index = (static_cast<size_t>(ty) << 8U) | static_cast<size_t>(tx);
            const size_t word  = index >> 6U;
            const uint64_t bit = 1ULL << (index & 63U);
            if ((m_batchTileSeen[word] & bit) != 0ULL) {
                return false;
            }
            m_batchTileSeen[word] |= bit;
            m_batchHasSeen = true;
        }
        return true;
    }

    /// @brief Validate all layers and tiles before blending and calibrating sequentially.
    /// @param target Off-screen backbuffer descriptor.
    /// @param input Layer stack, dirty tiles, and calibration snapshot.
    /// @param view Non-owning calibration view wrapping `target`.
    /// @return True when every dirty tile blends and calibrates cleanly.
    [[nodiscard]] constexpr bool processAllTiles(
        BackbufferTarget& target, const DirtyTileBatchInput& input, colour::FrameSurfaceView& view) noexcept
    {
        for (size_t i = 0U; i < input.layers.size(); ++i) {
            if (!isLayerValid(input.layers[i])) {
                return false;
            }
        }
        if (!validateAndDeduplicateTiles(target, input.dirtyTiles)) {
            return false;
        }
        for (size_t t = 0U; t < input.dirtyTiles.size(); ++t) {
            const proto::PixelRect32 tile = input.dirtyTiles[t];
            for (size_t layerIdx = 0U; layerIdx < input.layers.size(); ++layerIdx) {
                blendLayerOntoTile(target, tile, input.layers[layerIdx]);
            }
            if (!m_calibration.applyTileCalibration(view, tile, input.calibration->table)) {
                return false;
            }
        }
        return true;
    }

    /// @brief Dirty-tile calibration stage executed strictly after layer blending.
    colour::CalibrationPipeline m_calibration { };
    /// @brief Cumulative count of completed off-screen composited frames.
    uint64_t m_completedFrames { 0ULL };
    /// @brief Fixed `65536`-bit batch deduplication table checked before blending.
    std::array<uint64_t, 1024U> m_batchTileSeen { };
    /// @brief True when `m_batchTileSeen` holds at least one marked tile bit.
    bool m_batchHasSeen { false };
};

/// @brief Delegate one off-screen dirty-tile composition pass to `compositor`.
/// @param compositor Active backbuffer compositor instance.
/// @param target Off-screen backbuffer descriptor.
/// @param input Layer stack, dirty tiles, and calibration snapshot.
/// @param outFrame Destination frame summary populated on success.
/// @return True when blending and calibration finish cleanly off-screen.
/// @satisfies REQ-DS-005-02
[[nodiscard]] constexpr bool compositeDirtyTiles(BackbufferCompositor& compositor, BackbufferTarget& target,
    const DirtyTileBatchInput& input, CompositedFrame& outFrame) noexcept
{
    return compositor.compositeDirtyTiles(target, input, outFrame);
}

} // namespace dreadnought::compositor
