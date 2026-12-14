#include "toy/core/scene_renderer.hpp"

#include <algorithm>
#include <cmath>

#include "toy/core/eyes_renderer.hpp"
#include "toy/core/text.hpp"

namespace toy::core {

const char* toString(SceneKind k) {
    switch (k) {
        case SceneKind::Eyes: return "eyes";
        case SceneKind::Caption: return "caption";
        case SceneKind::Number: return "number";
        case SceneKind::Colour: return "colour";
        case SceneKind::Celebrate: return "celebrate";
    }
    return "?";
}

const char* toString(Mood m) {
    switch (m) {
        case Mood::Neutral: return "neutral";
        case Mood::Happy: return "happy";
        case Mood::Excited: return "excited";
        case Mood::Sad: return "sad";
        case Mood::Surprised: return "surprised";
        case Mood::Curious: return "curious";
        case Mood::Sleepy: return "sleepy";
        case Mood::Caring: return "caring";
    }
    return "?";
}

bool parseMood(const std::string& s, Mood& out) {
    for (int i = 0; i < kMoodCount; ++i) {
        if (s == toString(static_cast<Mood>(i))) {
            out = static_cast<Mood>(i);
            return true;
        }
    }
    return false;
}

int luminance(uint32_t rgb) {
    return static_cast<int>(0.299 * ((rgb >> 16) & 0xFF) + 0.587 * ((rgb >> 8) & 0xFF) + 0.114 * (rgb & 0xFF));
}

namespace {

struct Panel {
    std::vector<uint16_t>& fb;
    int w, h;
    bool round;

    // Usable width of the row at y (the chord on a round panel), with a margin.
    int rowWidth(int y) const {
        if (!round) return w - 16;
        const float r = std::min(w, h) / 2.0f - 6.0f;
        const float dy = std::fabs(y - h / 2.0f);
        if (dy >= r) return 0;
        return static_cast<int>(2.0f * std::sqrt(r * r - dy * dy));
    }

    void disc(float cx, float cy, float rad, uint16_t c) {
        const int y0 = std::max(0, static_cast<int>(cy - rad)), y1 = std::min(h - 1, static_cast<int>(cy + rad));
        for (int y = y0; y <= y1; ++y) {
            const float dy = y + 0.5f - cy;
            const float half = std::sqrt(std::max(0.0f, rad * rad - dy * dy));
            const int x0 = std::max(0, static_cast<int>(std::lround(cx - half)));
            const int x1 = std::min(w - 1, static_cast<int>(std::lround(cx + half)) - 1);
            for (int x = x0; x <= x1; ++x) fb[static_cast<size_t>(y) * w + x] = c;
        }
    }

    // Centred text whose line box starts at top. Picks the large font if it fits,
    // otherwise wraps the small one. Returns the height used.
    int centred(int top, const std::string& text, uint16_t color, uint16_t shadow, int maxLines = 2) {
        FontSize size = FontSize::Large;
        int lh = lineHeight(size);
        int avail = std::min(rowWidth(top), rowWidth(top + lh));
        std::vector<std::string> lines;
        if (textWidth(size, text) <= avail) {
            lines.push_back(text);
        } else {
            size = FontSize::Small;
            lh = lineHeight(size);
            avail = std::min(rowWidth(top), rowWidth(top + lh * maxLines));
            lines = wrapText(size, text, std::max(avail, 40));
            if (static_cast<int>(lines.size()) > maxLines) lines.resize(static_cast<size_t>(maxLines));
        }
        int y = top;
        for (const auto& line : lines) {
            const int x = (w - textWidth(size, line)) / 2;
            drawText(fb, w, h, x + 1, y + 2, size, line, shadow);
            drawText(fb, w, h, x, y, size, line, color);
            y += lh;
        }
        return y - top;
    }
};

uint32_t hash32(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352d;
    x ^= x >> 15;
    x *= 0x846ca68b;
    x ^= x >> 16;
    return x;
}

}  // namespace

float SceneRenderer::eyeShift(const DisplayScene& scene) {
    return scene.kind == SceneKind::Eyes ? 0.0f : -0.06f;
}

void SceneRenderer::draw(std::vector<uint16_t>& fb, const hal::DisplayInfo& info, const DisplayScene& scene,
                         bool asking, uint16_t accent, uint64_t nowMs) const {
    Panel p{fb, info.width, info.height, info.shape == hal::DisplayShape::Round};
    const int w = p.w, h = p.h;
    const uint16_t white = rgb565(250, 250, 250);
    const uint16_t black = rgb565(0, 0, 0);

    switch (scene.kind) {
        case SceneKind::Eyes: break;
        case SceneKind::Caption:
            p.centred(static_cast<int>(h * 0.74f), scene.text, white, black);
            break;
        case SceneKind::Colour: {
            const bool light = luminance(scene.rgb) > 150;
            p.centred(static_cast<int>(h * 0.74f), scene.text, light ? black : white, light ? white : black);
            break;
        }
        case SceneKind::Number: {
            // The number under the eyes, and that many dots (candles) above them.
            const std::string num = std::to_string(scene.number);
            p.centred(static_cast<int>(h * 0.74f), scene.text.empty() ? num : num + " " + scene.text, white, black, 1);
            const int n = std::clamp(scene.number, 0, 12);
            if (n > 0) {
                const float y = h * 0.105f;  // above the brows
                const float span = std::min<float>(static_cast<float>(p.rowWidth(static_cast<int>(y))), w * 0.8f);
                const float step = std::min(span / n, h * 0.07f);
                const float rad = step * 0.36f;
                const float x0 = w / 2.0f - step * (n - 1) / 2.0f;
                for (int i = 0; i < n; ++i) {
                    // A little flame flicker on each candle.
                    const float flick = 0.15f * std::sin(static_cast<float>(nowMs) / 90.0f + i * 1.7f);
                    p.disc(x0 + i * step, y, rad * (1.0f + flick), rgb565(255, 190, 60));
                    p.disc(x0 + i * step, y + rad * 0.25f, rad * 0.45f, rgb565(255, 245, 200));
                }
            }
            break;
        }
        case SceneKind::Celebrate: {
            // Falling confetti in a few bright colours.
            const uint16_t colours[] = {rgb565(255, 80, 80), rgb565(255, 210, 60), rgb565(80, 220, 120),
                                        rgb565(80, 160, 255), rgb565(220, 110, 255), accent};
            const int count = 28;
            for (int i = 0; i < count; ++i) {
                const uint32_t r = hash32(static_cast<uint32_t>(i) * 2654435761u + 17);
                const float x = (r % 1000) / 1000.0f * w;
                const float speed = 0.03f + (r >> 10) % 100 / 2000.0f;
                const float y = std::fmod((r >> 20) % 1000 / 1000.0f * h + nowMs * speed, static_cast<float>(h));
                const float rad = std::max(2.0f, h * (0.010f + ((r >> 5) % 10) / 1000.0f));
                // Keep the confetti off the eyes.
                if (y > h * 0.18f && y < h * 0.74f && std::fabs(x - w / 2.0f) < w * 0.36f) continue;
                p.disc(x, y, rad, colours[i % 6]);
            }
            p.centred(static_cast<int>(h * 0.74f), scene.text, white, black);
            break;
        }
    }

    // Waiting for the child's answer: a small pulsing dot above the eyes.
    if (asking && scene.kind == SceneKind::Eyes) {
        const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(nowMs) / 250.0f);
        p.disc(w / 2.0f, h * 0.13f, h * (0.018f + 0.010f * pulse), accent);
    }
}

}  // namespace toy::core
