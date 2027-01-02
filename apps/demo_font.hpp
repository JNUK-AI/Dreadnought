#pragma once

#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

/// @brief Tiny zero-dependency `5x7` ASCII bitmap renderer for host demo overlays.
namespace dreadnought::demo_font {

/// @brief Glyph bitmap width in pixels.
inline constexpr uint32_t kGlyphWidth = 5U;

/// @brief Glyph bitmap height in pixels.
inline constexpr uint32_t kGlyphHeight = 7U;

/// @brief Fill a clipped axis-aligned rectangle with an `A8R8G8B8` colour.
/// @param pixels Mutable destination pixel span.
/// @param bufW Buffer width in pixels.
/// @param bufH Buffer height in pixels.
/// @param x Rectangle left coordinate.
/// @param y Rectangle top coordinate.
/// @param w Rectangle width in pixels.
/// @param h Rectangle height in pixels.
/// @param colour Packed `A8R8G8B8` fill colour.
inline void fillRect(std::span<uint32_t> pixels, uint32_t bufW, uint32_t bufH, int32_t x, int32_t y, uint32_t w,
    uint32_t h, uint32_t colour) noexcept
{
    if ((bufW == 0U) || (bufH == 0U) || (w == 0U) || (h == 0U)) {
        return;
    }
    const int64_t x0 = (x < 0) ? 0 : static_cast<int64_t>(x);
    const int64_t y0 = (y < 0) ? 0 : static_cast<int64_t>(y);
    const int64_t x1 = (static_cast<int64_t>(x) + static_cast<int64_t>(w) > static_cast<int64_t>(bufW))
        ? static_cast<int64_t>(bufW)
        : (static_cast<int64_t>(x) + static_cast<int64_t>(w));
    const int64_t y1 = (static_cast<int64_t>(y) + static_cast<int64_t>(h) > static_cast<int64_t>(bufH))
        ? static_cast<int64_t>(bufH)
        : (static_cast<int64_t>(y) + static_cast<int64_t>(h));
    if ((x0 >= x1) || (y0 >= y1)) {
        return;
    }
    for (int64_t row = y0; row < y1; ++row) {
        const size_t rowBase = static_cast<size_t>(row) * static_cast<size_t>(bufW);
        for (int64_t col = x0; col < x1; ++col) {
            const size_t idx = rowBase + static_cast<size_t>(col);
            if (idx < pixels.size()) {
                pixels[idx] = colour;
            }
        }
    }
}

/// @brief Draw a clipped rectangular border with thickness `thickness`.
/// @param pixels Mutable destination pixel span.
/// @param bufW Buffer width in pixels.
/// @param bufH Buffer height in pixels.
/// @param x Outer left coordinate.
/// @param y Outer top coordinate.
/// @param w Outer width in pixels.
/// @param h Outer height in pixels.
/// @param thickness Border stroke width in pixels.
/// @param colour Packed `A8R8G8B8` border colour.
inline void drawRectBorder(std::span<uint32_t> pixels, uint32_t bufW, uint32_t bufH, int32_t x, int32_t y, uint32_t w,
    uint32_t h, uint32_t thickness, uint32_t colour) noexcept
{
    if ((w == 0U) || (h == 0U) || (thickness == 0U)) {
        return;
    }
    const uint32_t clampedT = (thickness < w) ? ((thickness < h) ? thickness : h) : ((w < h) ? w : h);
    const int64_t bottomY   = static_cast<int64_t>(y) + static_cast<int64_t>(h - clampedT);
    const int64_t rightX    = static_cast<int64_t>(x) + static_cast<int64_t>(w - clampedT);
    fillRect(pixels, bufW, bufH, x, y, w, clampedT, colour);
    if ((bottomY >= INT32_MIN) && (bottomY <= INT32_MAX)) {
        fillRect(pixels, bufW, bufH, x, static_cast<int32_t>(bottomY), w, clampedT, colour);
    }
    fillRect(pixels, bufW, bufH, x, y, clampedT, h, colour);
    if ((rightX >= INT32_MIN) && (rightX <= INT32_MAX)) {
        fillRect(pixels, bufW, bufH, static_cast<int32_t>(rightX), y, clampedT, h, colour);
    }
}

/// @brief Return a `5x7` row-major glyph bitmap for uppercase ASCII and punctuation.
/// @param rawCh Input character (lowercased letters map to uppercase).
/// @return Seven `5`-bit row masks ordered top to bottom.
[[nodiscard]] inline std::array<uint8_t, 7U> glyphRows(char rawCh) noexcept
{
    const char ch = static_cast<char>(std::toupper(static_cast<unsigned char>(rawCh)));
    switch (ch) {
    case 'A':
        return { 0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 };
    case 'B':
        return { 0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E };
    case 'C':
        return { 0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E };
    case 'D':
        return { 0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C };
    case 'E':
        return { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F };
    case 'F':
        return { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10 };
    case 'G':
        return { 0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F };
    case 'H':
        return { 0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 };
    case 'I':
        return { 0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E };
    case 'J':
        return { 0x07, 0x02, 0x02, 0x02, 0x12, 0x12, 0x0C };
    case 'K':
        return { 0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11 };
    case 'L':
        return { 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F };
    case 'M':
        return { 0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11 };
    case 'N':
        return { 0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11 };
    case 'O':
        return { 0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E };
    case 'P':
        return { 0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10 };
    case 'Q':
        return { 0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D };
    case 'R':
        return { 0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11 };
    case 'S':
        return { 0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E };
    case 'T':
        return { 0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04 };
    case 'U':
        return { 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E };
    case 'V':
        return { 0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04 };
    case 'W':
        return { 0x11, 0x11, 0x11, 0x15, 0x15, 0x1B, 0x11 };
    case 'X':
        return { 0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11 };
    case 'Y':
        return { 0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04 };
    case 'Z':
        return { 0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F };
    case '0':
        return { 0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E };
    case '1':
        return { 0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E };
    case '2':
        return { 0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F };
    case '3':
        return { 0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E };
    case '4':
        return { 0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02 };
    case '5':
        return { 0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E };
    case '6':
        return { 0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E };
    case '7':
        return { 0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08 };
    case '8':
        return { 0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E };
    case '9':
        return { 0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C };
    case ':':
        return { 0x00, 0x04, 0x04, 0x00, 0x04, 0x04, 0x00 };
    case '.':
        return { 0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C };
    case ',':
        return { 0x00, 0x00, 0x00, 0x00, 0x04, 0x04, 0x08 };
    case '-':
        return { 0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00 };
    case '+':
        return { 0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00 };
    case '=':
        return { 0x00, 0x00, 0x1F, 0x00, 0x1F, 0x00, 0x00 };
    case '/':
        return { 0x01, 0x02, 0x02, 0x04, 0x08, 0x08, 0x10 };
    case '|':
        return { 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04 };
    case '[':
        return { 0x0E, 0x08, 0x08, 0x08, 0x08, 0x08, 0x0E };
    case ']':
        return { 0x0E, 0x02, 0x02, 0x02, 0x02, 0x02, 0x0E };
    case '#':
        return { 0x0A, 0x1F, 0x0A, 0x0A, 0x1F, 0x0A, 0x00 };
    case '(':
        return { 0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02 };
    case ')':
        return { 0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08 };
    case '_':
        return { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1F };
    case '?':
        return { 0x0E, 0x11, 0x01, 0x02, 0x04, 0x00, 0x04 };
    case '>':
        return { 0x10, 0x08, 0x04, 0x02, 0x04, 0x08, 0x10 };
    case '<':
        return { 0x02, 0x04, 0x08, 0x10, 0x08, 0x04, 0x02 };
    default:
        return { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
    }
}

/// @brief Render scaled ASCII text into an `A8R8G8B8` pixel buffer with clipping.
/// @param pixels Mutable destination pixel span.
/// @param bufW Buffer width in pixels.
/// @param bufH Buffer height in pixels.
/// @param x Baseline top-left horizontal pixel coordinate.
/// @param y Baseline top-left vertical pixel coordinate.
/// @param text ASCII string to draw.
/// @param colour Packed `A8R8G8B8` foreground colour.
/// @param scale Integer pixel scale factor (`>= 1`).
inline void drawText(std::span<uint32_t> pixels, uint32_t bufW, uint32_t bufH, int32_t x, int32_t y,
    std::string_view text, uint32_t colour, uint32_t scale = 1U) noexcept
{
    const uint32_t s      = (scale == 0U) ? 1U : scale;
    const int64_t advance = static_cast<int64_t>(kGlyphWidth + 1U) * static_cast<int64_t>(s);
    int64_t cursorX       = static_cast<int64_t>(x);
    for (const char ch : text) {
        if (cursorX >= static_cast<int64_t>(bufW)) {
            break;
        }
        if ((cursorX + advance) > 0) {
            const auto rows = glyphRows(ch);
            for (uint32_t ry = 0U; ry < kGlyphHeight; ++ry) {
                const uint8_t mask = rows[ry];
                for (uint32_t rx = 0U; rx < kGlyphWidth; ++rx) {
                    if ((mask & (1U << (kGlyphWidth - 1U - rx))) != 0U) {
                        const int64_t px = cursorX + (static_cast<int64_t>(rx) * static_cast<int64_t>(s));
                        const int64_t py
                            = static_cast<int64_t>(y) + (static_cast<int64_t>(ry) * static_cast<int64_t>(s));
                        if ((px >= INT32_MIN) && (px <= INT32_MAX) && (py >= INT32_MIN) && (py <= INT32_MAX)) {
                            fillRect(
                                pixels, bufW, bufH, static_cast<int32_t>(px), static_cast<int32_t>(py), s, s, colour);
                        }
                    }
                }
            }
        }
        cursorX += advance;
    }
}

} // namespace dreadnought::demo_font
