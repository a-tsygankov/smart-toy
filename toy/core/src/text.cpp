#include "toy/core/text.hpp"

#include <algorithm>

namespace toy::core {
namespace {

struct Glyph {
    uint32_t cp;
    uint32_t offset;
    uint8_t w, h;
    int8_t xo, yo;
    uint8_t adv;
};

struct FontData {
    const Glyph* glyphs;
    size_t count;
    const uint8_t* bits;
    uint8_t lineHeight;
    uint8_t ascent;
};

#include "font_data.inc"

const FontData& font(FontSize s) { return s == FontSize::Large ? kLarge : kSmall; }

const Glyph* find(const FontData& f, uint32_t cp) {
    const Glyph* end = f.glyphs + f.count;
    const Glyph* g = std::lower_bound(f.glyphs, end, cp, [](const Glyph& a, uint32_t c) { return a.cp < c; });
    return (g != end && g->cp == cp) ? g : nullptr;
}

}  // namespace

uint32_t nextCodePoint(const std::string& s, size_t& i) {
    const auto b = [&](size_t k) { return static_cast<uint8_t>(s[k]); };
    const uint8_t c = b(i);
    if (c < 0x80) {
        ++i;
        return c;
    }
    int extra = (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : -1;
    if (extra < 0 || i + static_cast<size_t>(extra) >= s.size()) {
        ++i;
        return 0xFFFD;
    }
    uint32_t cp = c & (0x3F >> extra);
    for (int k = 1; k <= extra; ++k) {
        const uint8_t cc = b(i + k);
        if ((cc & 0xC0) != 0x80) {
            ++i;
            return 0xFFFD;
        }
        cp = (cp << 6) | (cc & 0x3F);
    }
    i += static_cast<size_t>(extra) + 1;
    return cp;
}

int lineHeight(FontSize size) { return font(size).lineHeight; }
int ascent(FontSize size) { return font(size).ascent; }

GlyphView glyph(FontSize size, uint32_t cp) {
    const FontData& f = font(size);
    const Glyph* g = find(f, cp);
    if (!g) g = find(f, '?');
    GlyphView v;
    v.bits = f.bits + g->offset;
    v.width = g->w;
    v.height = g->h;
    v.xOffset = g->xo;
    v.yOffset = g->yo;
    v.advance = g->adv;
    return v;
}

int textWidth(FontSize size, const std::string& utf8) {
    int w = 0;
    for (size_t i = 0; i < utf8.size();) w += glyph(size, nextCodePoint(utf8, i)).advance;
    return w;
}

std::vector<std::string> wrapText(FontSize size, const std::string& utf8, int maxWidth) {
    std::vector<std::string> lines;
    std::string line, word;
    int lineW = 0, wordW = 0;
    const int spaceW = glyph(size, ' ').advance;
    auto flushWord = [&]() {
        if (word.empty()) return;
        if (!line.empty() && lineW + spaceW + wordW > maxWidth) {
            lines.push_back(line);
            line.clear();
            lineW = 0;
        }
        if (!line.empty()) {
            line += ' ';
            lineW += spaceW;
        }
        line += word;
        lineW += wordW;
        word.clear();
        wordW = 0;
    };
    for (size_t i = 0; i < utf8.size();) {
        const size_t start = i;
        const uint32_t cp = nextCodePoint(utf8, i);
        if (cp == ' ' || cp == '\n') {
            flushWord();
            if (cp == '\n') {
                lines.push_back(line);
                line.clear();
                lineW = 0;
            }
            continue;
        }
        const int adv = glyph(size, cp).advance;
        if (wordW + adv > maxWidth && !word.empty()) flushWord();  // split a very long word
        if (line.empty() && wordW + adv > maxWidth && !word.empty()) flushWord();
        word.append(utf8, start, i - start);
        wordW += adv;
    }
    flushWord();
    if (!line.empty()) lines.push_back(line);
    return lines;
}

uint16_t blend565(uint16_t dst, uint16_t src, uint8_t a) {
    if (a >= 15) return src;
    if (a == 0) return dst;
    const int r = ((src >> 11) * a + (dst >> 11) * (15 - a)) / 15;
    const int g = (((src >> 5) & 0x3F) * a + ((dst >> 5) & 0x3F) * (15 - a)) / 15;
    const int b = ((src & 0x1F) * a + (dst & 0x1F) * (15 - a)) / 15;
    return static_cast<uint16_t>((r << 11) | (g << 5) | b);
}

void drawText(std::vector<uint16_t>& fb, int fbW, int fbH, int x, int y, FontSize size, const std::string& utf8,
              uint16_t color) {
    for (size_t i = 0; i < utf8.size();) {
        const GlyphView g = glyph(size, nextCodePoint(utf8, i));
        for (int gy = 0; gy < g.height; ++gy) {
            const int py = y + g.yOffset + gy;
            if (py < 0 || py >= fbH) continue;
            for (int gx = 0; gx < g.width; ++gx) {
                const int px = x + g.xOffset + gx;
                if (px < 0 || px >= fbW) continue;
                const uint8_t a = g.coverage(gx, gy);
                if (a == 0) continue;
                uint16_t& d = fb[static_cast<size_t>(py) * fbW + px];
                d = blend565(d, color, a);
            }
        }
        x += g.advance;
    }
}

}  // namespace toy::core
