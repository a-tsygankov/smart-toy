#include "toy/core/eyes_renderer.hpp"

#include <algorithm>
#include <cmath>

namespace toy::core {

const char* toString(Expression e) {
    switch (e) {
        case Expression::Neutral: return "neutral";
        case Expression::Listening: return "listening";
        case Expression::Talking: return "talking";
        case Expression::Muted: return "muted";
        case Expression::Sleepy: return "sleepy";
        case Expression::Hot: return "hot";
        case Expression::Thinking: return "thinking";
    }
    return "?";
}

namespace {

struct Canvas {
    std::vector<uint16_t>& px;
    int w;
    int h;

    void fillEllipse(float cx, float cy, float rx, float ry, uint16_t color) {
        if (rx <= 0 || ry <= 0) return;
        int y0 = std::max(0, static_cast<int>(std::floor(cy - ry)));
        int y1 = std::min(h - 1, static_cast<int>(std::ceil(cy + ry)));
        for (int y = y0; y <= y1; ++y) {
            float dy = (y + 0.5f - cy) / ry;
            float t = 1.0f - dy * dy;
            if (t < 0) continue;
            float half = rx * std::sqrt(t);
            int x0 = std::max(0, static_cast<int>(std::lround(cx - half)));
            int x1 = std::min(w - 1, static_cast<int>(std::lround(cx + half)) - 1);
            for (int x = x0; x <= x1; ++x) px[static_cast<size_t>(y) * w + x] = color;
        }
    }

    void fillRect(float fx0, float fy0, float fx1, float fy1, uint16_t color) {
        int x0 = std::max(0, static_cast<int>(std::lround(fx0)));
        int y0 = std::max(0, static_cast<int>(std::lround(fy0)));
        int x1 = std::min(w, static_cast<int>(std::lround(fx1)));
        int y1 = std::min(h, static_cast<int>(std::lround(fy1)));
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x) px[static_cast<size_t>(y) * w + x] = color;
    }
};

}  // namespace

void EyesRenderer::render(std::vector<uint16_t>& fb, const hal::DisplayInfo& info, const EyePose& pose) const {
    const int w = info.width;
    const int h = info.height;
    const uint16_t kBackground = pose.background;
    fb.assign(static_cast<size_t>(w) * h, kBackground);
    Canvas c{fb, w, h};

    // Lay the eyes out inside the visible area: the inscribed circle on a round
    // panel, the full rectangle otherwise.
    float areaW = static_cast<float>(w);
    float areaH = static_cast<float>(h);
    if (info.shape == hal::DisplayShape::Round) {
        float d = std::min(areaW, areaH) * 0.86f;  // keep clear of the curved edge
        areaW = d;
        areaH = d;
    }
    const float unit = std::min(areaW / 2.0f, areaH);
    float rx = unit * 0.30f;
    float ry = unit * 0.40f;
    const float spacing = std::min(areaW * 0.25f, unit * 0.58f);
    const float cx = w / 2.0f;
    float cy = h / 2.0f + pose.shiftY * h;

    uint16_t white = rgb565(235, 240, 250);
    uint16_t iris = rgb565(40, 90, 200);
    uint16_t pupil = rgb565(10, 15, 40);
    float blink = std::clamp(pose.blink, 0.0f, 1.0f);
    float lookY = pose.lookY;

    switch (pose.expression) {
        case Expression::Neutral: break;
        case Expression::Listening:
            rx *= 1.08f;
            ry *= 1.12f;
            iris = rgb565(0, 170, 170);
            lookY = std::min(lookY, -0.35f);
            break;
        case Expression::Talking:
            cy -= unit * 0.06f * pose.level;
            ry *= 1.0f - 0.12f * pose.level;
            break;
        case Expression::Muted:
            blink = 1.0f;
            break;
        case Expression::Sleepy:
            blink = std::max(blink, 0.55f);
            iris = rgb565(70, 70, 140);
            break;
        case Expression::Hot:
            blink = std::max(blink, 0.4f);
            white = rgb565(255, 205, 190);
            iris = rgb565(200, 50, 30);
            break;
        case Expression::Thinking:
            rx *= 0.95f;
            ry *= 0.9f;
            lookY = -0.6f;
            break;
    }
    if (pose.customIris && pose.expression != Expression::Hot && pose.expression != Expression::Sleepy) iris = pose.iris;

    for (int side = -1; side <= 1; side += 2) {
        const float ex = cx + side * spacing;
        if (blink >= 0.98f) {
            // Closed eye: a thick lid line. Muted adds a red bar across both.
            c.fillRect(ex - rx, cy - unit * 0.025f, ex + rx, cy + unit * 0.025f, white);
            continue;
        }
        c.fillEllipse(ex, cy, rx, ry, white);
        const float ix = ex + pose.lookX * rx * 0.35f;
        const float iy = cy + lookY * ry * 0.35f;
        c.fillEllipse(ix, iy, rx * 0.55f, rx * 0.55f, iris);
        c.fillEllipse(ix, iy, rx * 0.28f, rx * 0.28f, pupil);
        c.fillEllipse(ix - rx * 0.18f, iy - rx * 0.20f, rx * 0.11f, rx * 0.11f, white);

        // Upper lid: cover the top of the eye.
        if (blink > 0.0f) c.fillRect(ex - rx - 1, cy - ry - 1, ex + rx + 1, cy - ry + 2 * ry * blink, kBackground);
        // Happy crescent while talking: cover the bottom with a background ellipse.
        if (pose.expression == Expression::Talking)
            c.fillEllipse(ex, cy + ry * 1.15f, rx * 1.3f, ry * 0.75f, kBackground);
    }

    if (pose.expression == Expression::Muted) {
        const uint16_t red = rgb565(220, 40, 40);
        c.fillEllipse(cx, cy + unit * 0.45f, unit * 0.07f, unit * 0.07f, red);
    }
}

}  // namespace toy::core
