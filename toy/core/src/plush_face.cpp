#include "toy/core/plush_face.hpp"

#include <algorithm>
#include <cmath>

namespace toy::core {

namespace {

struct Rgb {
    float r, g, b;
};

Rgb operator*(Rgb a, float k) { return {a.r * k, a.g * k, a.b * k}; }
Rgb mix(Rgb a, Rgb b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }
Rgb fromHex(uint32_t rgb) {
    return {((rgb >> 16) & 0xFF) / 255.0f, ((rgb >> 8) & 0xFF) / 255.0f, (rgb & 0xFF) / 255.0f};
}

float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
// Coverage of a pixel by a shape whose signed distance (pixels, negative
// inside) at the pixel centre is d: a one-pixel anti-aliased edge.
float cover(float d) { return clamp01(0.5f - d); }
float lerpf(float a, float b, float t) { return a + (b - a) * t; }

// Signed distance (approximate, pixels) to an axis-aligned ellipse.
float ellipseDist(float dx, float dy, float rx, float ry) {
    const float u = dx / rx, v = dy / ry;
    const float gx = u / rx, gy = v / ry;
    const float g = std::sqrt(gx * gx + gy * gy);
    if (g < 1e-6f) return -std::min(rx, ry);
    return (u * u + v * v - 1.0f) / (2.0f * g);
}

// Distance from p to the segment a-b.
float segmentDist(float px, float py, float ax, float ay, float bx, float by) {
    const float vx = bx - ax, vy = by - ay;
    const float wx = px - ax, wy = py - ay;
    const float len2 = vx * vx + vy * vy;
    const float t = len2 > 0 ? clamp01((wx * vx + wy * vy) / len2) : 0.0f;
    const float dx = wx - vx * t, dy = wy - vy * t;
    return std::sqrt(dx * dx + dy * dy);
}

uint32_t hash2(int x, int y) {
    uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

// 0..1 from a cell's hash.
float cell(int x, int y) { return (hash2(x, y) & 255) * (1.0f / 255.0f); }

// Combed fur, about -0.5..0.5: thin strands of uneven length that run along v,
// gathered into wider locks. u and v are in 240-pixel panel units.
class Fur {
public:
    float at(float u, float v) {
        const float su = u * 0.8f + 512.0f;
        const int strand = static_cast<int>(su);
        if (strand != strand_) {
            strand_ = strand;
            offset_ = 64.0f + cell(strand, 7) * 3.0f;
        }
        const float along = v * 0.11f + offset_;
        const int part = static_cast<int>(along);
        const float ft = along - static_cast<float>(part);
        const float fine = (cell(strand, part) - 0.5f) * (0.35f + 2.6f * ft * (1.0f - ft));  // lighter or darker, fading at both ends
        const float lu = u * 0.14f + v * 0.02f + 64.0f, lv = v * 0.045f + 64.0f;
        const int lx = static_cast<int>(lu), ly = static_cast<int>(lv);
        if (lx != lx_ || ly != ly_) {  // neighbouring pixels mostly share a lock
            lx_ = lx;
            ly_ = ly;
            a_ = cell(lx, ly);
            b_ = cell(lx + 1, ly);
            c_ = cell(lx, ly + 1);
            d_ = cell(lx + 1, ly + 1);
        }
        float fx = lu - static_cast<float>(lx), fy = lv - static_cast<float>(ly);
        fx = fx * fx * (3.0f - 2.0f * fx);
        fy = fy * fy * (3.0f - 2.0f * fy);
        return 0.6f * fine + 0.6f * (lerpf(lerpf(a_, b_, fx), lerpf(c_, d_, fx), fy) - 0.5f);
    }

private:
    int strand_ = -1, lx_ = -1, ly_ = -1;
    float offset_ = 0, a_ = 0, b_ = 0, c_ = 0, d_ = 0;
};

// 4x4 ordered dither, so soft gradients do not band in RGB565.
constexpr float kBayer[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};

uint16_t toRgb565(Rgb c, int x, int y, bool dither) {
    if (!dither) {
        const int r = static_cast<int>(clamp01(c.r) * 255.0f + 0.5f), g = static_cast<int>(clamp01(c.g) * 255.0f + 0.5f),
                  b = static_cast<int>(clamp01(c.b) * 255.0f + 0.5f);
        return static_cast<uint16_t>(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
    }
    const float d = (kBayer[(y & 3) * 4 + (x & 3)] + 0.5f) / 16.0f;
    const int r = std::min(31, static_cast<int>(clamp01(c.r) * 31.0f + d));
    const int g = std::min(63, static_cast<int>(clamp01(c.g) * 63.0f + d));
    const int b = std::min(31, static_cast<int>(clamp01(c.b) * 31.0f + d));
    return static_cast<uint16_t>((r << 11) | (g << 5) | b);
}

FaceShape lerpShape(const FaceShape& a, const FaceShape& b, float t) {
    FaceShape s;
    s.eyeScale = lerpf(a.eyeScale, b.eyeScale, t);
    s.lidUpper = lerpf(a.lidUpper, b.lidUpper, t);
    s.lidLower = lerpf(a.lidLower, b.lidLower, t);
    s.lidTilt = lerpf(a.lidTilt, b.lidTilt, t);
    s.pupil = lerpf(a.pupil, b.pupil, t);
    s.browRaise = lerpf(a.browRaise, b.browRaise, t);
    s.browAngle = lerpf(a.browAngle, b.browAngle, t);
    s.browAsym = lerpf(a.browAsym, b.browAsym, t);
    s.smile = lerpf(a.smile, b.smile, t);
    s.mouthOpen = lerpf(a.mouthOpen, b.mouthOpen, t);
    s.mouthRound = lerpf(a.mouthRound, b.mouthRound, t);
    s.blush = lerpf(a.blush, b.blush, t);
    s.tilt = lerpf(a.tilt, b.tilt, t);
    s.lookX = lerpf(a.lookX, b.lookX, t);
    s.lookY = lerpf(a.lookY, b.lookY, t);
    s.sparkle = lerpf(a.sparkle, b.sparkle, t);
    s.bounce = lerpf(a.bounce, b.bounce, t);
    s.sweat = lerpf(a.sweat, b.sweat, t);
    return s;
}

// The default fur: a warm honey plush.
constexpr uint32_t kFur = 0xF2B880;

}  // namespace

const char* toString(FaceStyle s) {
    switch (s) {
        case FaceStyle::Plush: return "plush";
        case FaceStyle::Classic: return "classic";
        case FaceStyle::Eye: return "eye";
    }
    return "?";
}

bool parseFaceStyle(const std::string& s, FaceStyle& out) {
    if (s == "plush") out = FaceStyle::Plush;
    else if (s == "classic") out = FaceStyle::Classic;
    else if (s == "eye" || s == "minion") out = FaceStyle::Eye;  // "minion": the front-link name
    else return false;
    return true;
}

FaceShape moodShape(Mood m) {
    FaceShape s;  // neutral: a calm, gentle smile
    switch (m) {
        case Mood::Neutral: break;
        case Mood::Happy:
            s.smile = 1.0f;
            s.lidLower = 0.32f;
            s.browRaise = 0.25f;
            s.blush = 0.6f;
            break;
        case Mood::Excited:
            s.smile = 1.0f;
            s.lidLower = 0.2f;
            s.eyeScale = 1.08f;
            s.browRaise = 0.55f;
            s.blush = 0.75f;
            s.sparkle = 1.0f;
            s.bounce = 1.0f;
            s.mouthOpen = 0.35f;
            s.pupil = 1.2f;
            break;
        case Mood::Sad:
            s.smile = -0.8f;
            s.lidUpper = 0.22f;
            s.lidTilt = 0.6f;
            s.browAngle = 0.8f;
            s.browRaise = -0.1f;
            s.blush = 0.1f;
            s.lookY = 0.35f;
            s.pupil = 1.12f;
            break;
        case Mood::Surprised:
            s.eyeScale = 1.14f;
            s.pupil = 0.72f;
            s.browRaise = 1.0f;
            s.smile = 0.0f;
            s.mouthOpen = 0.65f;
            s.mouthRound = 1.0f;
            s.blush = 0.3f;
            break;
        case Mood::Curious:
            s.browAsym = 1.0f;
            s.tilt = 0.16f;
            s.lookX = 0.3f;
            s.lookY = -0.25f;
            s.smile = 0.3f;
            s.mouthRound = 0.4f;
            break;
        case Mood::Sleepy:
            s.lidUpper = 0.56f;
            s.lidTilt = 0.4f;
            s.browAngle = 0.3f;
            s.browRaise = -0.35f;
            s.smile = 0.2f;
            s.lookY = 0.2f;
            s.blush = 0.2f;
            break;
        case Mood::Caring:
            s.smile = 0.8f;
            s.browAngle = 0.35f;
            s.lidLower = 0.15f;
            s.lidUpper = 0.1f;
            s.lidTilt = 0.2f;
            s.blush = 0.45f;
            s.pupil = 1.22f;
            s.tilt = -0.08f;
            break;
    }
    return s;
}

FaceShape PlushFaceRenderer::target(const EyePose& p) {
    FaceShape s = lerpShape(FaceShape{}, moodShape(p.mood), clamp01(p.moodLevel));
    switch (p.expression) {
        case Expression::Neutral: break;
        case Expression::Talking: break;  // the mouth follows the voice (draw)
        case Expression::Listening:
            // All ears: eyes a little wider, brows up, a small "o".
            s.eyeScale = std::max(s.eyeScale, 1.07f);
            s.browRaise = std::max(s.browRaise, 0.35f);
            s.lidUpper = std::min(s.lidUpper, 0.05f);
            s.mouthOpen = std::max(s.mouthOpen, 0.2f);
            s.mouthRound = 1.0f;
            s.pupil = std::max(s.pupil, 1.12f + 0.15f * clamp01(p.hearLevel));  // and wider with the child's voice
            s.lookY = std::min(s.lookY, -0.15f);
            break;
        case Expression::Thinking:
            s.browAsym = 1.0f;
            s.lookY = -0.55f;
            s.lidUpper = std::max(s.lidUpper, 0.12f);
            s.smile = 0.1f;
            s.mouthOpen = 0.0f;
            s.mouthRound = 0.4f;
            s.tilt = 0.06f;
            break;
        case Expression::Muted:
            s.lidUpper = 0.55f;
            s.lidLower = 0.45f;
            s.smile = 0.15f;
            s.mouthOpen = 0.0f;
            break;
        case Expression::Sleepy: s = moodShape(Mood::Sleepy); break;
        case Expression::Hot:
            s.lidUpper = 0.35f;
            s.lidTilt = 0.35f;
            s.blush = 1.0f;
            s.sweat = 1.0f;
            s.smile = -0.2f;
            s.browAngle = 0.5f;
            s.mouthOpen = 0.0f;
            break;
    }
    s.lookX = std::clamp(s.lookX + p.lookX, -1.0f, 1.0f);
    s.lookY = std::clamp(s.lookY + p.lookY, -1.0f, 1.0f);
    return s;
}

void PlushFaceRenderer::draw(std::vector<uint16_t>& fb, const hal::DisplayInfo& info, const EyePose& pose) {
    // Ease towards the target: about 0.1 s to get most of the way there.
    FaceShape want = target(pose);
    if (smooth_ && pose.expression != Expression::Thinking && pose.expression != Expression::Sleepy) {
        // The eyes dart somewhere near now and then, and often back.
        if (pose.nowMs >= nextGlanceMs_) {
            const uint32_t h = hash2(static_cast<int>(++glances_), 41);
            const float calm = pose.expression == Expression::Listening ? 0.4f : 1.0f;
            const bool home = glances_ % 3 == 0;
            glanceX_ = home ? 0.0f : ((h & 255) / 255.0f - 0.5f) * 0.5f * calm;
            glanceY_ = home ? 0.0f : (((h >> 8) & 255) / 255.0f - 0.5f) * 0.25f * calm;
            nextGlanceMs_ = pose.nowMs + 600 + (h >> 16) % 2000;
        }
        want.lookX = std::clamp(want.lookX + glanceX_, -1.0f, 1.0f);
        want.lookY = std::clamp(want.lookY + glanceY_, -1.0f, 1.0f);
    }
    if (!smooth_ || !started_) {
        cur_ = want;
    } else {
        const float dt = static_cast<float>(std::min<uint64_t>(pose.nowMs - lastMs_, 250));
        cur_ = lerpShape(cur_, want, 1.0f - std::exp(-dt / 90.0f));
    }
    started_ = true;
    lastMs_ = pose.nowMs;
    const FaceShape& f = cur_;

    const int w = info.width, h = info.height;
    fb.assign(static_cast<size_t>(w) * h, 0);
    if (w <= 0 || h <= 0) return;
    const bool round = info.shape == hal::DisplayShape::Round;
    const float S = std::min(w, h) * (round ? 1.0f : 0.95f);
    const float t = static_cast<float>(pose.nowMs % 1000000);

    // Panel and lighting.
    const float pcx = w / 2.0f, pcy = h / 2.0f;
    const float panelR = std::min(w, h) / 2.0f;
    const float ballR = round ? panelR * 1.02f : 0.55f * std::sqrt(static_cast<float>(w * w + h * h));
    const Rgb fur = pose.customSkin ? fromHex(pose.skinRgb) : fromHex(kFur);
    const bool flat = pose.flatSkin;
    const float unit = 240.0f / S;
    Fur combed;

    // The face moves as one: a hop when excited or talking, and a head tilt.
    const float level = pose.expression == Expression::Talking ? clamp01(pose.level) : 0.0f;
    const float hop = f.bounce * std::fabs(std::sin(t / 140.0f)) * S * 0.03f;
    const float ox = pcx;
    const float oy = pcy + pose.shiftY * h - hop - level * S * 0.012f;
    const float ct = std::cos(f.tilt), st = std::sin(f.tilt);

    // Eyes.
    const float eyeSep = S * 0.2f;
    const float eyeY = -S * 0.055f;
    const float erx = S * 0.125f * f.eyeScale, ery = S * 0.15f * f.eyeScale;
    const float line = std::max(1.0f, S * 0.016f);
    float lower = clamp01(f.lidLower);
    float upper = clamp01(f.lidUpper);
    const float blink = clamp01(pose.blink);
    // A blink: both lids meet a little below the middle, in a soft downward arc.
    lower += std::max(0.0f, 0.36f - lower) * blink;
    upper += std::max(0.0f, 1.0f - lower - upper) * blink;
    const float lowerArc = lerpf(lower * 1.3f, -0.42f, blink * clamp01(1.0f - 2.5f * f.lidLower));
    const float closing = clamp01((upper + lower - 0.8f) / 0.2f);
    const float irisR = erx * 0.66f;
    const float ixOff = f.lookX * erx * 0.32f, iyOff = f.lookY * ery * 0.28f + ery * 0.04f;
    const float pupilR = irisR * 0.52f * f.pupil;
    const Rgb white{0.98f, 0.98f, 0.97f};
    const Rgb ink{0.17f, 0.09f, 0.08f};  // outlines, lashes
    const Rgb irisOut{0.10f, 0.06f, 0.05f}, irisIn{0.42f, 0.25f, 0.13f}, irisGlow{0.95f, 0.62f, 0.28f};
    const Rgb pupilCol{0.03f, 0.02f, 0.03f};
    const Rgb brow = mix(fur * 0.35f, ink, 0.5f);

    // Brows.
    const float browY = eyeY - ery - S * 0.07f - f.browRaise * S * 0.05f;
    const float browHalf = S * 0.058f, browThick = S * 0.03f;

    // Mouth.
    const float mouthY = S * 0.175f;
    const bool talking = pose.expression == Expression::Talking;
    const float open = std::max(f.mouthOpen, talking ? clamp01(pose.mouthOpen) : 0.0f);
    const float roundness = talking ? lerpf(f.mouthRound, 1.0f - clamp01(pose.mouthWide), clamp01(open * 3.0f))
                                    : f.mouthRound;
    const float sm = std::clamp(f.smile, -1.0f, 1.0f);
    const float mw = S * (0.07f + 0.035f * (1.0f - roundness) + 0.02f * std::max(0.0f, sm)) *
                     (1.0f - 0.3f * roundness * clamp01(open * 2.0f));
    const float openH = S * 0.13f * open;
    const float teeth = talking ? clamp01(pose.mouthTeeth) : 0.0f;
    const float upperK = lerpf(0.3f, 0.5f, roundness) * (1.0f - 0.3f * std::max(0.0f, sm));
    const float lipLine = std::max(1.2f, S * 0.02f);
    const Rgb lip{0.32f, 0.10f, 0.13f};
    const Rgb mouthTop{0.30f, 0.07f, 0.11f}, mouthBottom{0.55f, 0.16f, 0.22f};
    const Rgb tongue{0.96f, 0.47f, 0.54f};
    const float smileCurve = sm * S * 0.04f;

    for (int y = 0; y < h; ++y) {
        const float py = y + 0.5f;
        // The fur is combed down and spreads a little on the way.
        const float fan = unit / (1.0f + 0.45f * (py - pcy) / ballR);
        for (int x = 0; x < w; ++x) {
            const float px = x + 0.5f;
            float edge = 1.0f;
            if (round) {
                const float dx = px - pcx, dy = py - pcy;
                const float r = std::sqrt(dx * dx + dy * dy);
                if (r > panelR) continue;  // off the round panel: stays black
                edge = clamp01(panelR - r + 0.5f);
            }

            // Fur, lit like a ball from the upper left, with a fine plush grain.
            Rgb c = fur;
            if (!flat) {
                const float nx = (px - pcx) / ballR, ny = (py - pcy) / ballR;
                const float nz = std::sqrt(std::max(0.0f, 1.0f - (nx * nx + ny * ny) * 0.85f));
                const float diffuse = std::max(0.0f, -0.42f * nx - 0.55f * ny + 0.72f * nz);
                const float strands = combed.at((px - pcx) * fan, (py - pcy) * unit) * 0.24f;
                const float rim = std::max(0.0f, 0.42f - nz) * 0.5f;  // light through the tips at the edge
                c = fur * (0.6f + 0.48f * diffuse + strands * (0.7f + 0.6f * diffuse) + rim);
            }

            // Face space: centred on the face, tilted with the head.
            const float dx = px - ox, dy = py - oy;
            const float fx = ct * dx + st * dy;
            const float fy = -st * dx + ct * dy;

            // Muzzle: a lighter patch around the nose and mouth.
            {
                const float d = ellipseDist(fx, fy - S * 0.15f, S * 0.2f, S * 0.13f);
                const float m = clamp01(0.5f - d / (S * 0.03f));
                if (m > 0) c = mix(c, mix(c, white, 0.35f), 0.6f * m);
            }
            // Cheeks.
            if (f.blush > 0.01f) {
                for (int side = -1; side <= 1; side += 2) {
                    const float cx = fx - side * S * 0.29f, cy = fy - S * 0.11f;
                    const float rr = S * 0.075f;
                    const float k = 1.0f - (cx * cx + cy * cy) / (rr * rr);
                    if (k > 0) c = mix(c, Rgb{1.0f, 0.42f, 0.48f}, std::min(1.0f, f.blush) * 0.55f * k * k);
                }
            }

            // Eyes.
            for (int side = -1; side <= 1; side += 2) {
                const float ex = fx - side * eyeSep, ey = fy - eyeY;
                if (std::fabs(ex) > erx + line + 2 || std::fabs(ey) > ery + line * 2 + 2) continue;
                const float u = ex / erx;
                const float outer = side * u;  // +1 at the outer corner
                const float d = ellipseDist(ex, ey, erx, ery);
                const float cOut = cover(d - line);
                if (cOut <= 0) continue;
                // Lids: the upper one follows the eyeball's curve and droops outward
                // with lidTilt; the lower one arcs up for a smiling eye.
                float yUp = -ery * 1.05f + 2.1f * ery * upper + f.lidTilt * ery * 0.45f * outer -
                                  ery * 0.06f * u * u * std::min(1.0f, upper * 3.0f);
                const float yLo = ery * 1.05f - 2.1f * ery * lower + lowerArc * ery * u * u;
                // Closing: the upper lid settles onto the lower one along its whole
                // width, so a closed eye is one soft curve.
                yUp = lerpf(yUp, yLo, closing);
                // The lids have some volume: lighter where they bulge, a crease at the socket.
                if (upper > 0.02f && ey < yUp && !flat) {
                    const float bulge = clamp01((ey + ery) / std::max(1.0f, yUp + ery));
                    c = mix(c, c * (0.80f + 0.30f * bulge), cOut * clamp01(upper * 4.0f));
                }
                const float vis = cOut * clamp01(0.5f + (ey - yUp)) * clamp01(0.5f + (yLo - ey));
                if (vis > 0) {
                    // Eyeball: a white ball shaded under the lid.
                    const float q = std::sqrt(std::min(1.0f, (ex * ex) / (erx * erx) + (ey * ey) / (ery * ery)));
                    Rgb e = white * (0.8f + 0.2f * std::sqrt(std::max(0.0f, 1.0f - q * q)));
                    e = e * (1.0f - 0.25f * std::exp(-std::max(0.0f, ey - yUp) / (0.2f * ery)));
                    // Iris: dark at the rim, warm glow at the bottom.
                    const float ix = ex - ixOff, iy = ey - iyOff;
                    const float di = std::sqrt(ix * ix + iy * iy);
                    if (di < irisR + 1) {
                        const float ti = std::min(1.0f, di / irisR);
                        Rgb ir = mix(irisIn, irisOut, std::pow(ti, 1.4f));
                        ir = mix(ir, irisGlow, 0.55f * clamp01(iy / irisR + 0.1f) * clamp01(1.0f - ti));
                        if (ti > 0.85f) ir = ir * 0.75f;
                        Rgb inIris = mix(ir, pupilCol, cover(di - pupilR));
                        // Catchlights: a round one and a small one, or stars when excited.
                        const float hx = ix + irisR * 0.33f, hy = iy + irisR * 0.36f;
                        const float bigLight = cover(std::sqrt(hx * hx + hy * hy) - irisR * 0.27f);
                        float star = 0.0f;
                        if (f.sparkle > 0.01f) {
                            const float rs = irisR * 0.55f * f.sparkle * (1.0f + 0.15f * std::sin(t / 150.0f));
                            const float a = std::sqrt(std::fabs(hx)) + std::sqrt(std::fabs(hy));
                            star = cover((a - std::sqrt(rs)) * std::sqrt(rs) * 1.5f);
                        }
                        const float sx = ix - irisR * 0.3f, sy = iy - irisR * 0.32f;
                        const float smallLight = cover(std::sqrt(sx * sx + sy * sy) - irisR * 0.11f);
                        const float light = std::max(std::max(bigLight * (1.0f - f.sparkle), star), smallLight);
                        inIris = mix(inIris, white, light);
                        e = mix(e, inIris, cover(di - irisR));
                    }
                    c = mix(c, mix(ink, e, cover(d)), vis);
                }
                // Lash lines along the lids (a closed eye is just this line).
                const float upW = clamp01(upper * 20.0f), loW = clamp01(lower * 10.0f);
                if (upW > 0) c = mix(c, ink, upW * cOut * cover(std::fabs(ey - yUp) - line * 0.75f));
                if (loW > 0) c = mix(c, ink, loW * cOut * cover(std::fabs(ey - yLo) - line * 0.5f));
            }

            // Brows: short soft strokes; one goes up when curious.
            for (int side = -1; side <= 1; side += 2) {
                const float bx = side * eyeSep * 1.02f;
                const float by = browY - (side < 0 ? f.browAsym * S * 0.07f : 0.0f);
                if (std::fabs(fx - bx) > browHalf + browThick + 2 || std::fabs(fy - by) > S * 0.08f) continue;
                const float tiltB = (f.browAngle + (side < 0 ? f.browAsym * 0.4f : 0.0f)) * S * 0.03f;
                const float d = segmentDist(fx, fy, bx - side * browHalf, by - tiltB, bx + side * browHalf, by + tiltB);
                const float k = cover(d - browThick / 2);
                if (k > 0) c = mix(c, brow, k);
            }

            // Nose: a small button with a shine.
            {
                const float nx = fx, ny = fy - S * 0.07f;
                if (std::fabs(nx) < S * 0.05f && std::fabs(ny) < S * 0.04f) {
                    c = mix(c, Rgb{0.30f, 0.15f, 0.18f}, cover(ellipseDist(nx, ny, S * 0.038f, S * 0.026f)));
                    const float hx = nx + S * 0.01f, hy = ny + S * 0.008f;
                    c = mix(c, white, 0.7f * cover(std::sqrt(hx * hx + hy * hy) - S * 0.007f));
                }
            }

            // Mouth: a lip line that opens into a mouth with a tongue (and teeth
            // on hissing sounds). Corners go up with the smile.
            {
                const float mx = fx, my = fy - mouthY;
                if (std::fabs(mx) < mw + lipLine * 2 + 2 && my > -S * 0.07f && my < openH + S * 0.07f) {
                    const float u = std::clamp(mx / mw, -1.0f, 1.0f);
                    const float mid = -smileCurve * (u * u - 0.35f);
                    // The lip line with round ends.
                    float dLine;
                    if (std::fabs(mx) <= mw) {
                        const float slope = -smileCurve * 2.0f * u / mw;
                        dLine = std::fabs(my - mid) / std::sqrt(1.0f + slope * slope);
                    } else {
                        const float ex = std::fabs(mx) - mw, ey = my - mid;
                        dLine = std::sqrt(ex * ex + ey * ey);
                    }
                    float k = cover(dLine - lipLine / 2);
                    float inside = 0.0f;
                    float yU = mid, yL = mid;
                    if (openH > 0.3f) {
                        const float hU = openH * std::sqrt(std::max(0.0f, 1.0f - u * u));
                        yU = mid - hU * upperK;
                        yL = mid + hU * (1.0f - upperK);
                        const float dIn = std::max({std::fabs(mx) - mw, yU - my, my - yL});
                        const float fade = clamp01(openH / 2.0f);
                        k = std::max(k, fade * cover(dIn - lipLine * (0.15f + 0.65f * std::sqrt(std::max(0.0f, 1.0f - u * u)))));
                        inside = fade * cover(dIn);
                    }
                    if (k > 0) c = mix(c, lip, k);
                    if (inside > 0) {
                        const float depth = clamp01((my - yU) / std::max(1.0f, yL - yU));
                        Rgb m = mix(mouthTop, mouthBottom, depth);
                        const float tx = mx, ty = my - (openH * (1.0f - upperK) - openH * 0.2f);
                        m = mix(m, tongue, cover(ellipseDist(tx, ty, mw * 0.6f, openH * 0.38f + 0.5f)));
                        if (teeth > 0.01f) {
                            const float th = teeth * std::min(openH * 0.45f, S * 0.035f);
                            m = mix(m, Rgb{0.97f, 0.95f, 0.92f}, clamp01(0.5f + (yU + th - my)));
                        }
                        c = mix(c, m, inside);
                    }
                }
            }

            // A sweat drop when the toy is too hot.
            if (f.sweat > 0.01f) {
                const float r = S * 0.035f;
                const float sx = fx - S * 0.36f, sy = fy + S * 0.25f;  // drop centre at (0.36, -0.25)
                if (std::fabs(sx) < r * 2 && sy > -r * 3.5f && sy < r * 2) {
                    float d;
                    if (sy >= 0) {
                        d = std::sqrt(sx * sx + sy * sy) - r;
                    } else {
                        const float tip = -r * 2.4f;
                        const float half = r * clamp01((sy - tip) / -tip);
                        d = sy < tip ? std::sqrt(sx * sx + (sy - tip) * (sy - tip)) : std::fabs(sx) - half;
                    }
                    Rgb drop{0.55f, 0.82f, 1.0f};
                    const float hx = sx + r * 0.35f, hy = sy + r * 0.2f;
                    drop = mix(drop, white, cover(std::sqrt(hx * hx + hy * hy) - r * 0.25f));
                    c = mix(c, drop, f.sweat * cover(d));
                }
            }

            // Mic muted: a small red dot under the mouth.
            if (pose.expression == Expression::Muted) {
                const float mx = fx, my = fy - S * 0.33f;
                c = mix(c, Rgb{0.86f, 0.16f, 0.16f}, cover(std::sqrt(mx * mx + my * my) - S * 0.035f));
            }

            fb[static_cast<size_t>(y) * w + x] = toRgb565(c * edge, x, y, !flat);
        }
    }
}

}  // namespace toy::core
