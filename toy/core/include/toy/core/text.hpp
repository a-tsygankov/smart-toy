// Bitmap text for the toy display: Latin and Cyrillic, anti-aliased, UTF-8.
// Portable (no platform headers); the glyphs are compiled in (font_data.inc).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace toy::core {

enum class FontSize : uint8_t { Small, Large };  // 15 px regular, 30 px bold

struct GlyphView {
    const uint8_t* bits = nullptr;  // 4 bits per pixel, high nibble first, rows padded to bytes
    int width = 0, height = 0, xOffset = 0, yOffset = 0, advance = 0;
    // Coverage 0..15 at (x, y) inside the glyph box.
    uint8_t coverage(int x, int y) const {
        const uint8_t b = bits[y * ((width + 1) / 2) + x / 2];
        return (x % 2 == 0) ? (b >> 4) : (b & 0x0F);
    }
};

// Decodes one UTF-8 code point at s[i] and advances i. Invalid bytes give U+FFFD.
uint32_t nextCodePoint(const std::string& s, size_t& i);

int lineHeight(FontSize size);
int ascent(FontSize size);
// Glyph for a code point; unknown characters fall back to '?'.
GlyphView glyph(FontSize size, uint32_t cp);
int textWidth(FontSize size, const std::string& utf8);

// Greedy word wrap to maxWidth pixels. Long words are split.
std::vector<std::string> wrapText(FontSize size, const std::string& utf8, int maxWidth);

// Draws text into an RGB565 framebuffer, blending over what is there.
// (x, y) is the top-left of the line box.
void drawText(std::vector<uint16_t>& fb, int fbWidth, int fbHeight, int x, int y, FontSize size,
              const std::string& utf8, uint16_t rgb565);

uint16_t blend565(uint16_t dst, uint16_t src, uint8_t alpha15);

}  // namespace toy::core
