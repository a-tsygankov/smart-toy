#include "toy/core/goggle_eye.hpp"

#include <algorithm>
#include <cmath>

#include "toy/core/text.hpp"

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
Rgb from565(uint16_t c) {
    return {((c >> 11) & 31) / 31.0f, ((c >> 5) & 63) / 63.0f, (c & 31) / 31.0f};
}
float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
float lerpf(float a, float b, float t) { return a + (b - a) * t; }
// Coverage of a pixel by a shape whose signed distance (pixels, negative
// inside) at the pixel centre is d: a one-pixel anti-aliased edge.
float cover(float d) { return clamp01(0.5f - d); }
float smooth(float t) {
    t = clamp01(t);
    return t * t * (3.0f - 2.0f * t);
}

// Signed distance (approximate, pixels) to an axis-aligned ellipse.
float ellipseDist(float dx, float dy, float rx, float ry) {
    const float u = dx / rx, v = dy / ry;
    const float gx = u / rx, gy = v / ry;
    const float g = std::sqrt(gx * gx + gy * gy);
    if (g < 1e-6f) return -std::min(rx, ry);
    return (u * u + v * v - 1.0f) / (2.0f * g);
}

// e^-u for u >= 0, cheap and smooth enough for shading (no libm call per pixel).
float fastExpNeg(float u) {
    if (u > 8.0f) return 0.0f;
    const float v = 1.0f + u * (1.0f / 16.0f);
    float e = v * v;
    e *= e;
    e *= e;
    e *= e;  // (1 + u/16)^16 ~ e^u
    return 1.0f / e;
}

uint32_t hash1(uint32_t n) {
    n = (n ^ 61u) ^ (n >> 16);
    n *= 9u;
    n ^= n >> 4;
    n *= 0x27d4eb2du;
    return n ^ (n >> 15);
}

// 4x4 ordered dither, so the soft shading does not band in RGB565.
constexpr float kBayer[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};

uint16_t toRgb565(Rgb c, int x, int y) {
    const float d = (kBayer[(y & 3) * 4 + (x & 3)] + 0.5f) / 16.0f;
    const int r = std::min(31, static_cast<int>(clamp01(c.r) * 31.0f + d));
    const int g = std::min(63, static_cast<int>(clamp01(c.g) * 63.0f + d));
    const int b = std::min(31, static_cast<int>(clamp01(c.b) * 31.0f + d));
    return static_cast<uint16_t>((r << 11) | (g << 5) | b);
}

uint16_t toRgb565(Rgb c) {
    const int r = static_cast<int>(clamp01(c.r) * 255.0f + 0.5f), g = static_cast<int>(clamp01(c.g) * 255.0f + 0.5f),
              b = static_cast<int>(clamp01(c.b) * 255.0f + 0.5f);
    return rgb565(static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(b));
}

GoggleEyeShape lerpShape(const GoggleEyeShape& a, const GoggleEyeShape& b, float t) {
    GoggleEyeShape s;
    s.lidUpper = lerpf(a.lidUpper, b.lidUpper, t);
    s.lidLower = lerpf(a.lidLower, b.lidLower, t);
    s.lowerCurve = lerpf(a.lowerCurve, b.lowerCurve, t);
    s.upperCurve = lerpf(a.upperCurve, b.upperCurve, t);
    s.slant = lerpf(a.slant, b.slant, t);
    s.iris = lerpf(a.iris, b.iris, t);
    s.pupil = lerpf(a.pupil, b.pupil, t);
    s.lookX = lerpf(a.lookX, b.lookX, t);
    s.lookY = lerpf(a.lookY, b.lookY, t);
    s.sparkle = lerpf(a.sparkle, b.sparkle, t);
    s.glow = lerpf(a.glow, b.glow, t);
    s.red = lerpf(a.red, b.red, t);
    s.grey = lerpf(a.grey, b.grey, t);
    s.tear = lerpf(a.tear, b.tear, t);
    s.bounce = lerpf(a.bounce, b.bounce, t);
    return s;
}

// The palette of the toy the display sits in (owner's photo, December 2026):
// a warm white ball, a mid-brown iris with a darker rim, a black pupil, a
// white catchlight, egg-yolk yellow lids with a dark lash line and a grey
// goggle ring.
constexpr uint32_t kSclera = 0xF7F4EE;
constexpr uint32_t kIris = 0x7A4428;
constexpr uint32_t kIrisRim = 0x3A1D10;
constexpr uint32_t kPupil = 0x0B0807;
constexpr uint32_t kLid = 0xF6D23A;
constexpr uint32_t kLash = 0x3A2A1C;
constexpr uint32_t kGoggle = 0xB9BBB8;
constexpr uint32_t kStrap = 0x1C1B1E;
constexpr uint32_t kPanelInk = 0xFFD58A;  // panel text: a warm glow inside the pupil

}  // namespace

const char* toString(FacePanel p) {
    switch (p) {
        case FacePanel::Face: return "face";
        case FacePanel::Info: return "info";
        case FacePanel::Text: return "text";
    }
    return "?";
}

bool parseFacePanel(const std::string& s, FacePanel& out) {
    if (s == "face" || s == "eye" || s == "off") out = FacePanel::Face;
    else if (s == "info") out = FacePanel::Info;
    else if (s == "text") out = FacePanel::Text;
    else return false;
    return true;
}

GoggleEyeShape goggleEyeMoodShape(Mood m) {
    GoggleEyeShape s;  // neutral: relaxed, the lower lid just over the iris bottom
    switch (m) {
        case Mood::Neutral: break;
        case Mood::Happy:
            // A smiling eye: the lower lid arches up into the iris.
            s.lidLower = 0.42f;
            s.lowerCurve = 1.0f;
            s.lidUpper = 0.06f;
            s.pupil = 1.12f;
            s.lookY = -0.1f;
            break;
        case Mood::Excited:
            s.lidUpper = -0.05f;
            s.lidLower = 0.12f;
            s.lowerCurve = 0.5f;
            s.iris = 1.06f;
            s.pupil = 1.35f;
            s.sparkle = 1.0f;
            s.bounce = 1.0f;
            s.lookY = -0.12f;
            break;
        case Mood::Sad:
            s.lidUpper = 0.34f;
            s.upperCurve = 2.4f;
            s.lidLower = 0.2f;
            s.pupil = 1.2f;
            s.lookY = 0.45f;
            s.tear = 1.0f;
            break;
        case Mood::Surprised:
            s.lidUpper = -0.12f;
            s.lidLower = 0.02f;
            s.iris = 0.88f;
            s.pupil = 0.6f;
            break;
        case Mood::Curious:
            s.lidUpper = 0.16f;
            s.slant = 0.55f;
            s.lidLower = 0.22f;
            s.pupil = 1.1f;
            s.lookX = 0.35f;
            s.lookY = -0.3f;
            break;
        case Mood::Sleepy:
            s.lidUpper = 0.56f;
            s.upperCurve = 0.6f;
            s.lidLower = 0.26f;
            s.pupil = 1.05f;
            s.lookY = 0.2f;
            break;
        case Mood::Caring:
            s.lidUpper = 0.2f;
            s.lidLower = 0.3f;
            s.lowerCurve = 0.7f;
            s.pupil = 1.3f;
            s.lookY = 0.05f;
            break;
    }
    return s;
}

GoggleEyeShape GoggleEyeRenderer::target(const EyePose& p) {
    GoggleEyeShape s = lerpShape(GoggleEyeShape{}, goggleEyeMoodShape(p.mood), clamp01(p.moodLevel));
    switch (p.expression) {
        case Expression::Neutral: break;
        case Expression::Talking: {
            // The pupil throbs and the iris rim glows with the toy's voice.
            const float lvl = clamp01(p.level);
            s.pupil += 0.3f * lvl;
            s.glow = std::max(s.glow, lvl);
            s.lidUpper = std::min(s.lidUpper, 0.08f);
            break;
        }
        case Expression::Listening: {
            // All attention: wide open, pupil big, and the rim glows with the child's voice.
            const float lvl = clamp01(p.hearLevel);
            s.lidUpper = std::min(s.lidUpper, 0.0f);
            s.lidLower = std::min(s.lidLower, 0.12f);
            s.pupil = std::max(s.pupil, 1.18f) + 0.3f * lvl;
            s.glow = std::max(s.glow, 0.25f + 0.75f * lvl);
            s.lookY = std::min(s.lookY, -0.05f);
            break;
        }
        case Expression::Thinking:
            // Looks up and to the side, a little squint from below.
            s.lookY = -0.6f;
            s.lookX = 0.32f;
            s.lidLower = std::max(s.lidLower, 0.26f);
            s.slant = -0.3f;
            s.pupil = 0.9f;
            break;
        case Expression::Muted:
            s.lidUpper = 0.48f;
            s.lidLower = 0.3f;
            s.grey = 1.0f;
            break;
        case Expression::Sleepy: s = goggleEyeMoodShape(Mood::Sleepy); s.lidUpper = 0.68f; break;
        case Expression::Hot:
            s.lidUpper = 0.42f;
            s.lidLower = 0.28f;
            s.red = 1.0f;
            s.pupil = 0.85f;
            break;
    }
    s.lookX = std::clamp(s.lookX + p.lookX, -1.0f, 1.0f);
    s.lookY = std::clamp(s.lookY + p.lookY, -1.0f, 1.0f);
    // A caption under the eye (shiftY < 0): look up and lift the lower lid to make room.
    if (p.shiftY < 0.0f) {
        s.lookY = std::clamp(s.lookY + p.shiftY * 2.5f, -1.0f, 1.0f);
        s.lidLower = std::max(s.lidLower, -p.shiftY * 2.2f);
    }
    return s;
}

void GoggleEyeRenderer::draw(std::vector<uint16_t>& fb, const hal::DisplayInfo& info, const EyePose& pose) {
    if (scale_ <= 1 || info.width < 2 * scale_ || info.height < 2 * scale_) {
        render(fb, info, pose);
        return;
    }
    // Draw at a fraction of the resolution and enlarge: for big panels on small chips.
    hal::DisplayInfo small = info;
    small.width = static_cast<uint16_t>((info.width + scale_ - 1) / scale_);
    small.height = static_cast<uint16_t>((info.height + scale_ - 1) / scale_);
    render(small_, small, pose);
    fb.resize(static_cast<size_t>(info.width) * info.height);
    for (int y = 0; y < info.height; ++y) {
        const uint16_t* src = &small_[static_cast<size_t>(y / scale_) * small.width];
        uint16_t* dst = &fb[static_cast<size_t>(y) * info.width];
        for (int x = 0; x < info.width; ++x) dst[x] = src[x / scale_];
    }
}

void GoggleEyeRenderer::render(std::vector<uint16_t>& fb, const hal::DisplayInfo& info, const EyePose& pose) {
    const uint64_t now = pose.nowMs;
    const float dt = started_ ? static_cast<float>(std::min<uint64_t>(now - lastMs_, 250)) : 0.0f;

    // Saccades: the gaze darts somewhere new every second or two, and often back.
    GoggleEyeShape want = target(pose);
    if (smooth_) {
        if (now >= nextSaccadeMs_) {
            const uint32_t h = hash1(++saccadeN_ * 2654435761u);
            const bool home = saccadeN_ % 3 == 0;
            const float calm = pose.expression == Expression::Listening ? 0.4f : 1.0f;
            sacX_ = home ? 0.0f : ((h & 255) / 255.0f - 0.5f) * 0.55f * calm;
            sacY_ = home ? 0.0f : (((h >> 8) & 255) / 255.0f - 0.5f) * 0.3f * calm;
            nextSaccadeMs_ = now + 500 + (h >> 16) % 1900;
        }
        const bool still = pose.panel != FacePanel::Face || pose.expression == Expression::Thinking ||
                           pose.expression == Expression::Sleepy || pose.expression == Expression::Hot;
        if (!still) {
            want.lookX = std::clamp(want.lookX + sacX_, -1.0f, 1.0f);
            want.lookY = std::clamp(want.lookY + sacY_, -1.0f, 1.0f);
        }
    }
    if (!smooth_ || !started_) cur_ = want;
    else cur_ = lerpShape(cur_, want, 1.0f - std::exp(-dt / 70.0f));

    // Panel: zoom into the pupil and back.
    const bool panelOn = pose.panel != FacePanel::Face;
    if (panelOn) {
        if (pose.panel != shownPanel_ || pose.panelLines != shownLines_ || pose.panelTitle != shownTitle_)
            panelSinceMs_ = now;
        shownPanel_ = pose.panel;
        shownTitle_ = pose.panelTitle;
        shownLines_ = pose.panelLines;
        shownGauge_ = pose.panelGauge;
    }
    const float zoomWant = panelOn ? 1.0f : 0.0f;
    if (!smooth_ || !started_) zoom_ = zoomWant;
    else zoom_ += (zoomWant - zoom_) * (1.0f - std::exp(-dt / 160.0f));
    if (std::fabs(zoom_ - zoomWant) < 0.002f) zoom_ = zoomWant;
    started_ = true;
    lastMs_ = now;

    const int w = info.width, h = info.height;
    fb.assign(static_cast<size_t>(w) * h, 0);
    if (w <= 0 || h <= 0) return;
    const GoggleEyeShape& f = cur_;
    const bool round = info.shape == hal::DisplayShape::Round;
    const float panelR = std::min(w, h) / 2.0f;
    // On the round panel the ball fills the display; the real goggle ring is around it.
    const float R = round ? panelR * 1.01f : panelR * 0.84f;
    const float ringR = panelR * 0.99f;
    const float z = smooth(zoom_);
    const float t = static_cast<float>(now % 1000000);
    const float hop = f.bounce * (1.0f - z) * std::fabs(std::sin(t / 140.0f)) * R * 0.035f;
    const float cx = w / 2.0f, cy = h / 2.0f;

    // Lids: open fully while a panel shows; the blink closes the upper lid onto the lower one.
    float U = lerpf(f.lidUpper, -0.35f, z);
    const float L = lerpf(f.lidLower, -0.35f, z);
    const float blink = clamp01(pose.blink) * (1.0f - z);
    U += std::max(0.0f, 1.04f - L - U) * blink;
    const float uc = f.upperCurve, lc = clamp01(f.lowerCurve), slant = f.slant;
    const float lowerK = (0.25f * lc - 0.18f * (1.0f - lc)) + 0.06f * blink;

    // Iris and pupil. Looking aside foreshortens the iris a little.
    const float ri = R * 0.41f * f.iris;
    const float rpBase = ri * std::min(0.78f, 0.44f * f.pupil);
    const float k = lerpf(1.0f, (R * 1.7f) / rpBase, z * z);  // the dive into the pupil
    const float icx = lerpf(cx + f.lookX * R * 0.36f, cx, z), icy = lerpf(cy - hop + f.lookY * R * 0.3f, cy, z);
    const float rxI = ri * k * (1.0f - 0.14f * f.lookX * f.lookX * (1.0f - z));
    const float ryI = ri * k * (1.0f - 0.14f * f.lookY * f.lookY * (1.0f - z));
    const float rpx = rxI * (rpBase / ri), rpy = ryI * (rpBase / ri);

    const Rgb sclera = fromHex(kSclera);
    const Rgb irisBase = pose.customIris ? from565(pose.iris) : fromHex(kIris);
    const Rgb irisRim = pose.customIris ? irisBase * 0.45f : fromHex(kIrisRim);
    const Rgb pupilCol = fromHex(kPupil);
    const Rgb lid = pose.customSkin ? fromHex(pose.skinRgb) : fromHex(kLid);
    const Rgb lash = fromHex(kLash);
    const Rgb glowCol{1.0f, 0.72f, 0.32f};
    const Rgb white{1.0f, 1.0f, 1.0f};
    const float lashW = std::max(1.2f, R * 0.028f);
    const float hlR = ri * 0.15f;
    const float hlX = icx - ri * 0.36f, hlY = icy - ri * 0.36f;
    const float sparkle = clamp01(f.sparkle) * (1.0f - z);
    const float twinkle = 0.85f + 0.15f * std::sin(t / 90.0f);
    const float gauge = shownGauge_;
    const float gaugeAlpha = clamp01((zoom_ - 0.55f) / 0.45f);

    // The tear: every 3.4 s one grows at the lid, lets go and rolls off the eye.
    const float tearT = std::fmod(t, 3400.0f) / 3400.0f;
    const float tearFall = clamp01((tearT - 0.4f) / 0.6f);
    const float tearX = cx + R * 0.2f;
    const float tearR = R * 0.085f * smooth(tearT / 0.4f);
    const float tearY = cy + R - 2.0f * R * L + R * 0.05f + tearFall * tearFall * R * 0.75f;
    const float tearA = f.tear * (1.0f - z);
    float tearD = 2.0f;

    // The lid edges depend on x only: work them out once per column.
    cols_.resize(static_cast<size_t>(w));
    for (int x = 0; x < w; ++x) {
        const float nx = (x + 0.5f - cx) / R;
        const float upperSlope = 0.44f * uc * nx + 0.3f * slant;
        const float lowerSlope = 2.0f * lowerK * nx;
        Column& col = cols_[static_cast<size_t>(x)];
        col.upperY = cy - hop - R + 2.0f * R * U + R * 0.22f * uc * nx * nx + slant * nx * R * 0.3f;
        col.upperInv = 1.0f / std::sqrt(1.0f + upperSlope * upperSlope);
        col.lowerY = cy - hop + R - 2.0f * R * L + R * lowerK * nx * nx;
        col.lowerInv = 1.0f / std::sqrt(1.0f + lowerSlope * lowerSlope);
    }
    const float invR = 1.0f / R, invR2 = invR * invR;
    const float shadowK = 1.0f / (R * 0.07f);
    const float rollC = R * 0.07f, rollK = 1.0f / (R * R * 0.004f);
    const float cullR2 = (panelR + 1.0f) * (panelR + 1.0f), innerR2 = (R - 1.0f) * (R - 1.0f);
    // Boxes around the iris and the catchlights: most pixels skip them.
    const float irisBoxX = rxI + 1.0f, irisBoxY = ryI + 1.0f;
    const float starS = hlR * 2.6f;
    const float hlBox = std::max(hlR, starS) + 1.0f;

    for (int y = 0; y < h; ++y) {
        const float py = y + 0.5f;
        const float dy = py - cy;
        for (int x = 0; x < w; ++x) {
            const float px = x + 0.5f;
            const float dx = px - cx;
            const float r2 = dx * dx + dy * dy;
            if (round && r2 > cullR2) continue;  // off the round glass

            // --- the ball: white, shaded like a sphere, lit from the top left
            const float rr2 = std::min(1.0f, r2 * invR2);
            Rgb c = sclera * (1.0f - 0.26f * rr2 * rr2 + 0.04f * (-(dx + dy) * invR));
            if (f.red > 0.0f) c = mix(c, Rgb{1.0f, 0.62f, 0.6f}, f.red * (0.25f + 0.5f * rr2));

            // --- iris
            const float ix = px - icx, iy = py - icy;
            const bool inIrisBox = std::fabs(ix) < irisBoxX && std::fabs(iy) < irisBoxY;
            const float dI = inIrisBox ? ellipseDist(ix, iy, rxI, ryI) : 2.0f;
            if (dI < 1.0f) {
                const float q = std::sqrt((ix / rxI) * (ix / rxI) + (iy / ryI) * (iy / ryI));  // 0 centre .. 1 rim
                const float a = std::atan2(iy, ix);
                const float fib = 0.5f + 0.5f * std::sin(a * 31.0f + 2.5f * std::sin(a * 7.0f + q * 6.0f));
                Rgb ic = irisBase * (0.86f + 0.2f * fib);
                const float qp = rpBase / ri;
                ic = mix(ic, irisBase * 1.35f, 0.5f * std::exp(-((q - qp - 0.07f) * (q - qp - 0.07f)) / 0.004f));
                ic = mix(ic, irisRim, smooth((q - 0.74f) / 0.24f));
                ic = ic * (1.0f - 0.15f * clamp01(-iy / ryI));  // a little darker under the lid
                // Light from the top left crosses the iris and gathers at the far side.
                const float across = clamp01((ix / rxI + iy / ryI) * 0.7071f);
                ic = mix(ic, irisBase * 1.9f, 0.55f * across * across * smooth((q - qp) / 0.2f) * smooth((0.96f - q) / 0.2f));
                if (f.glow > 0.0f) ic = mix(ic, glowCol, 0.6f * f.glow * smooth((q - 0.7f) / 0.28f));
                if (f.grey > 0.0f) {
                    const float l = 0.3f * ic.r + 0.55f * ic.g + 0.15f * ic.b;
                    ic = mix(ic, Rgb{l, l, l * 1.05f}, 0.75f * f.grey);
                }
                c = mix(c, ic, cover(dI));
            }
            // --- pupil
            const float dP = inIrisBox ? ellipseDist(ix, iy, rpx, rpy) : 2.0f;
            if (dP < 1.0f) {
                Rgb pc = pupilCol;
                // A faint blue sheen on the top of the pupil, for depth.
                pc = mix(pc, Rgb{0.12f, 0.14f, 0.2f}, 0.5f * clamp01(-iy / rpy) * (1.0f - z));
                c = mix(c, pc, cover(dP));
            }
            // --- the panel's gauge ring, inside the pupil
            if (gauge >= 0.0f && gaugeAlpha > 0.0f) {
                const float rIn = R * 0.83f, rOut = R * 0.9f;
                const float r = std::sqrt(r2);
                const float dRing = std::max(rIn - r, r - rOut);
                if (dRing < 1.0f) {
                    float ang = std::atan2(dx, -dy);  // clockwise from the top
                    if (ang < 0) ang += 6.2831853f;
                    const float frac = ang / 6.2831853f;
                    const Rgb fill = gauge > 0.5f ? Rgb{0.45f, 0.85f, 0.45f}
                                                  : (gauge > 0.2f ? Rgb{1.0f, 0.75f, 0.3f} : Rgb{1.0f, 0.35f, 0.3f});
                    const Rgb rc = frac <= gauge ? fill : Rgb{0.22f, 0.17f, 0.12f};
                    c = mix(c, rc, cover(dRing) * gaugeAlpha);
                }
            }
            // --- catchlights (or stars when excited)
            if (z < 1.0f && inIrisBox) {
                const float fade = 1.0f - z;
                const float hx = px - hlX, hy = py - hlY;
                if (sparkle > 0.01f && std::fabs(hx) < hlBox && std::fabs(hy) < hlBox) {
                    const float s = starS * twinkle;
                    const float u = std::fabs(hx) / s, v = std::fabs(hy) / s;
                    const float star = std::sqrt(u) + std::sqrt(v);  // a four-point star
                    c = mix(c, white, clamp01((1.0f - star) * s * 0.5f) * sparkle * fade);
                }
                if (std::fabs(hx) < hlBox && std::fabs(hy) < hlBox) {
                    const float dH = std::sqrt(hx * hx + hy * hy) - hlR;
                    c = mix(c, white, cover(dH) * fade * (1.0f - sparkle));
                }
                const float h2x = px - (icx + ri * 0.3f), h2y = py - (icy + ri * 0.32f);
                if (std::fabs(h2x) < hlBox && std::fabs(h2y) < hlBox) {
                    const float dH2 = std::sqrt(h2x * h2x + h2y * h2y) - hlR * 0.4f;
                    c = mix(c, white, 0.55f * cover(dH2) * fade);
                }
            }

            // --- a tear that wells up at the lower lid and rolls down
            if (tearA > 0.01f && std::fabs(px - tearX) < tearR * 1.6f && py > tearY - tearR * 3.2f && py < tearY + tearR * 1.4f) {
                const float tx = px - tearX, ty = py - tearY;
                tearD = ty >= 0.0f ? std::sqrt(tx * tx + ty * ty) - tearR
                                   : std::fabs(tx) - tearR * clamp01(1.0f + ty / (tearR * 2.6f));
            } else {
                tearD = 2.0f;
            }

            // --- lids
            const Column& col = cols_[static_cast<size_t>(x)];
            const float nx = dx * invR;
            const float dU = (py - col.upperY) * col.upperInv;  // >0 below the upper lid
            const float dL = (col.lowerY - py) * col.lowerInv;  // >0 above the lower lid
            // The upper lid casts a soft shadow onto the ball.
            if (dU > 0.0f) c = c * (1.0f - 0.22f * fastExpNeg(dU * shadowK));
            const float open = clamp01(dU + 0.5f) * clamp01(dL + 0.5f);
            if (open < 1.0f) {
                // Lit from above, with a soft roll near the edge.
                const float edge = std::min(std::fabs(dU), std::fabs(dL));
                const float roll = fastExpNeg((edge - rollC) * (edge - rollC) * rollK);
                // The ball pushes the lids out in the middle; a fold runs above the upper one.
                const float bulge = 0.10f * (1.0f - std::min(1.0f, rr2 * 1.3f));
                const float fold = dU < 0.0f ? (-dU - R * 0.30f) : 1e6f;
                const float crease = std::fabs(fold) < R * 0.12f ? fastExpNeg(fold * fold * rollK * 0.8f) : 0.0f;
                Rgb lc2 = lid * (0.82f + 0.1f * roll - 0.10f * (dy / R) + bulge - 0.13f * crease);
                c = mix(lc2, c, open);
            }
            // Lash lines on both lid edges, and the lower lid's second, fainter seam.
            c = mix(c, lash, clamp01(lashW * 0.5f + 0.5f - std::fabs(dU)));
            c = mix(c, lash, clamp01(lashW * 0.5f + 0.5f - std::fabs(dL)));
            c = mix(c, lid * 0.7f, 0.6f * clamp01(lashW * 0.3f + 0.5f - std::fabs(dL + R * 0.09f)) *
                                       (1.0f - blink));
            // A wet line along the lower lid when sad.
            if (f.tear > 0.0f) {
                const float wet = clamp01(1.2f - std::fabs(dL - lashW * 1.1f)) * f.tear * (1.0f - z);
                c = mix(c, Rgb{0.75f, 0.9f, 1.0f}, 0.7f * wet * (std::fabs(nx) < 0.45f ? 1.0f : 0.0f));
            }
            if (tearD < 1.0f) {
                // See-through, darker at its rim, with a light on the side the lamp is.
                Rgb drop = mix(c, Rgb{0.62f, 0.84f, 1.0f}, 0.62f);
                drop = drop * (0.78f + 0.3f * clamp01(-tearD / (tearR * 0.6f)));
                const float lx = px - (tearX - tearR * 0.35f), ly = py - (tearY - tearR * 0.25f);
                drop = mix(drop, white, cover(std::sqrt(lx * lx + ly * ly) - tearR * 0.26f));
                c = mix(c, drop, cover(tearD) * tearA);
            }

            // --- outside the ball: the goggle ring and the toy's yellow face (rectangular panels)
            if (r2 > innerR2) {
                const float r = std::sqrt(r2);
                Rgb out = lid * (0.9f - 0.1f * dy / panelR);
                if (std::fabs(dy) < panelR * 0.16f && r > ringR - 1.0f) out = fromHex(kStrap);
                const float dRing = std::max(R - r, r - ringR);
                if (dRing < 1.0f) {
                    // A grey band, rounded by light from the top left.
                    const float across = clamp01((r - R) / std::max(1.0f, ringR - R));
                    const float shade = 0.75f + 0.35f * std::sin(across * 3.14159f) - 0.12f * (dx + dy) / panelR;
                    out = mix(out, fromHex(kGoggle) * shade, cover(dRing));
                }
                c = mix(c, out, clamp01(r - R + 0.5f));
            }
            fb[static_cast<size_t>(y) * w + x] = toRgb565(c, x, y);
        }
    }

    if (zoom_ > 0.55f) drawPanel(fb, info, cx, cy, R, now);
}

void GoggleEyeRenderer::drawPanel(std::vector<uint16_t>& fb, const hal::DisplayInfo& info, float cx, float cy,
                                  float R, uint64_t nowMs) const {
    const float alpha = clamp01((zoom_ - 0.55f) / 0.45f);
    const int w = info.width, h = info.height;
    const Rgb bg = fromHex(kPupil);
    const Rgb ink = mix(bg, fromHex(kPanelInk), alpha);
    const Rgb dim = mix(bg, fromHex(kPanelInk) * 0.7f, alpha);
    const int maxW = static_cast<int>(R * 1.36f);
    const bool hasGauge = shownGauge_ >= 0.0f;
    const float windowH = R * (hasGauge ? 1.25f : 1.4f);

    // Lay out: a title, then the lines wrapped to fit. Short text in big letters.
    struct Line {
        std::string text;
        FontSize size;
        bool title;
    };
    std::vector<Line> lines;
    FontSize body = FontSize::Small;
    if (shownPanel_ == FacePanel::Text && shownTitle_.empty()) {
        std::vector<std::string> big;
        for (const auto& l : shownLines_)
            for (auto& part : wrapText(FontSize::Large, l, maxW)) big.push_back(part);
        if (!big.empty() && big.size() * lineHeight(FontSize::Large) <= windowH) body = FontSize::Large;
    }
    if (!shownTitle_.empty())
        for (auto& part : wrapText(FontSize::Small, shownTitle_, maxW)) lines.push_back({part, FontSize::Small, true});
    for (const auto& l : shownLines_)
        for (auto& part : wrapText(body, l, maxW)) lines.push_back({part, body, false});
    if (lines.empty()) return;

    // Fit as many lines as the window holds; if there are more, step through
    // them one line at a time after a pause, and start over.
    int total = 0;
    for (const auto& l : lines) total += lineHeight(l.size);
    size_t first = 0;
    if (total > windowH) {
        size_t fits = 0;
        int used = 0;
        for (size_t i = lines.size(); i-- > 0;) {
            if (used + lineHeight(lines[i].size) > windowH) break;
            used += lineHeight(lines[i].size);
            ++fits;
        }
        const size_t steps = lines.size() - fits;  // how far the window can move
        const uint64_t since = nowMs - panelSinceMs_;
        const uint64_t cycle = 2500 + steps * 1600 + 2500;
        const uint64_t into = since % cycle;
        first = into < 2500 ? 0 : std::min<size_t>(steps, static_cast<size_t>((into - 2500) / 1600) + 1);
    }
    std::vector<const Line*> shown;
    int height = 0;
    for (size_t i = first; i < lines.size(); ++i) {
        if (height + lineHeight(lines[i].size) > windowH) break;
        height += lineHeight(lines[i].size);
        shown.push_back(&lines[i]);
    }
    int y = static_cast<int>(cy - height / 2.0f);
    for (const Line* l : shown) {
        const int tw = textWidth(l->size, l->text);
        drawText(fb, w, h, static_cast<int>(cx - tw / 2.0f), y, l->size, l->text, toRgb565(l->title ? dim : ink));
        y += lineHeight(l->size);
    }
}

}  // namespace toy::core
