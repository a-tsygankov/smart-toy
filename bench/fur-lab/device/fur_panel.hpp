// Fur for a small round screen without a graphics chip.
//
// The coat is painted once, hair by hair, into a picture. A frame only bends
// that picture a little: every pixel looks up its colour against the push of
// the hair, with integer arithmetic. So the hair sways, shivers and shows a
// stroke like suede, for two reads a pixel.
//
// A finger combs for real: a few dozen hairs near it are painted again, lying
// along the stroke. Later the coat's own hairs are painted back, a few a frame.
//
// Memory: 3 bytes a pixel and 6 bytes a hair (PSRAM), plus 2 KB for the grids.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace furlab {

struct Coat {
    uint32_t root = 0xB8763A, tip = 0xFFD9A0;
    float length = 0.10f;   // of the screen's height
    float width = 0.011f;   // of the screen's height
    float lock = 0.6f;      // hairs gather in pointed locks, 0..1
    float curl = 0.0f;      // 0 straight .. 1 lamb
    float cover = 5.0f;     // hairs over each spot
};

class FurPanel {
public:
    static constexpr int kCell = 16;

    void build(int size, const Coat& coat) {
        coat_ = coat;
        n_ = size;
        cells_ = size / kCell + 2;
        colour_.assign(size * size, 0);
        height_.assign(size * size, 0);
        push_.assign(cells_ * cells_, {});
        comb_.assign(cells_ * cells_, {});
        std::vector<float> paint(size * size * 3);
        const Rgb root = rgb(coat.root), tip = rgb(coat.tip);
        const float S = float(size), c = S / 2, ball = c * .93f;
        for (int y = 0; y < size; ++y) for (int x = 0; x < size; ++x) {
            const float r = std::hypot(x + .5f - c, y + .5f - c);
            if (r > ball) continue;
            const float l = light((x - c) / c, (y - c) / c) * .45f;
            float* p = &paint[(y * size + x) * 3];
            p[0] = root.r * l; p[1] = root.g * l; p[2] = root.b * l;
        }
        hairs_.clear();
        const float area = coat.length * S * coat.width * S * .6f;
        const int count = int(3.14f * ball * ball * coat.cover / area);
        std::vector<std::pair<float, Hair>> order;
        for (int i = 0; i < count; ++i) {
            const float r = std::sqrt((i + .5f) / count) * ball, a = i * 2.39996323f + noise(i) * .3f;
            order.push_back({r / c + noise(i * 7 + 3) * .10f, {int16_t(std::cos(a) * r), int16_t(std::sin(a) * r), uint16_t(i)}});
        }
        // Outer hairs first: each hair lies over the roots of the next ones out.
        std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        for (const auto& h : order) { hairs_.push_back(h.second); hair(h.second, 0, 0, 0, &paint); }
        for (int i = 0; i < size * size; ++i) {
            const int x = i % size, y = i / size;
            static const float bayer[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
            const float q = (bayer[(y & 3) * 4 + (x & 3)] + .5f) / 16;
            const auto part = [&](float v, float top) { return uint16_t(std::clamp(int(std::min(1.f, v) * top + q), 0, int(top))); };
            colour_[i] = uint16_t(part(paint[i * 3], 31) << 11 | part(paint[i * 3 + 1], 63) << 5 | part(paint[i * 3 + 2], 31));
        }
        // A bend must not tear the picture, so the height map is smooth.
        std::vector<int> sum(size * size);
        for (int pass = 0; pass < 2; ++pass) for (int y = 0; y < size; ++y) for (int x = 0; x < size; ++x) {
            const int step = pass ? size : 1, at = pass ? y : x;
            int total = 0;
            for (int k = -4; k <= 4; ++k) total += pass ? sum[y * size + x + (std::clamp(at + k, 0, size - 1) - at) * step] / 9 : height_[y * size + std::clamp(at + k, 0, size - 1)];
            if (pass) height_[y * size + x] = uint8_t(total / 9); else sum[y * size + x] = total;
        }
    }

    // A finger moved over the coat: at (x, y) in pixels, by (dx, dy).
    void stroke(float x, float y, float dx, float dy) {
        const float len = std::hypot(dx, dy);
        if (len < .5f) return;
        const float reach = n_ * .15f, strong = n_ * .016f;
        for (int j = 0; j < cells_; ++j) for (int i = 0; i < cells_; ++i) {
            const float d = std::hypot(i * kCell - x, j * kCell - y) / reach;
            if (d >= 1) continue;
            const float w = (1 - d * d) * .6f;
            Push& p = comb_[j * cells_ + i];
            p.x += (dx / len * strong - p.x) * w;
            p.y += (dy / len * strong - p.y) * w;
        }
        // Comb: hairs near the finger again, along the stroke.
        for (int k = 0; k < 40; ++k) {
            const float a = random() * 6.2832f, r = std::sqrt(random()) * reach;
            const float hx = x + std::cos(a) * r - n_ / 2.f, hy = y + std::sin(a) * r - n_ / 2.f;
            if (std::hypot(hx, hy) > n_ * .46f) continue;
            const float d = r / reach;
            hair({int16_t(hx), int16_t(hy), uint16_t(random() * 65535)}, dx / len, dy / len, 1 - d * d * .8f, nullptr);
        }
        combed_ = 12;
    }

    // Once a frame. lean: the whole coat's push in pixels at the tips (the head
    // moved or the toy was tipped); wave: 0..1 a wave of raised hair; shiver 0..1.
    void step(float seconds, float dt, float leanX, float leanY, float wave, float shiver) {
        const float keep = std::exp(-dt / 5);
        // The coat's own hairs come back where it was combed, outer ones first.
        if (combed_ > 0 && (combed_ -= dt) < 8) {
            const int some = std::max(1, int(hairs_.size() * dt / 8));
            for (int k = 0; k < some; ++k) { hair(hairs_[next_], 0, 0, 0, nullptr); next_ = (next_ + 1) % hairs_.size(); }
        } else next_ = 0;
        for (int j = 0; j < cells_; ++j) for (int i = 0; i < cells_; ++i) {
            Push& c = comb_[j * cells_ + i];
            c.x *= keep; c.y *= keep;
            const float x = float(i * kCell) / n_ - .5f, y = float(j * kCell) / n_ - .5f;
            const float breeze = n_ * .004f * std::sin(seconds * 1.7f + x * 5 + y * 3);
            const float ring = std::sin(std::hypot(x, y) * 16 - seconds * 6), rise = wave * n_ * .016f * std::max(0.f, ring);
            const float r = std::max(.05f, std::hypot(x, y)), shake = shiver * n_ * .006f * std::sin(seconds * 70 + j * 2.1f + i * 1.3f);
            Push& p = push_[j * cells_ + i];
            p.x = c.x + leanX + breeze - x / r * rise + shake;
            p.y = c.y + leanY + breeze * .4f - y / r * rise;
        }
    }

    // One row of the coat in RGB565. Integer work only: this is the part that
    // runs for every pixel of every frame.
    void row(int y, uint16_t* out) const {
        const int j = y / kCell, fy = y % kCell, last = n_ - 1;
        const Push *a = &push_[j * cells_], *b = a + cells_;
        const uint8_t* h = &height_[y * n_];
        for (int i = 0; i * kCell < n_; ++i) {
            const auto at = [&](int k, bool vertical) {
                const float u = vertical ? a[k].y : a[k].x, v = vertical ? b[k].y : b[k].x;
                return int32_t((u + (v - u) * fy / kCell) * 256);
            };
            int32_t dx = at(i, false), dy = at(i, true);
            const int32_t sx = (at(i + 1, false) - dx) / kCell, sy = (at(i + 1, true) - dy) / kCell;
            const int end = std::min(n_, (i + 1) * kCell);
            for (int x = i * kCell; x < end; ++x, dx += sx, dy += sy) {
                const int k = h[x];
                const int qx = std::clamp(x - (dx * k >> 16), 0, last), qy = std::clamp(y - (dy * k >> 16), 0, last);
                const uint32_t c = colour_[qy * n_ + qx];
                // Suede: hair pushed up the slope turns its lit side to you.
                const int nap = std::clamp(32 - (dx + 2 * dy) * 110 / (n_ * 16), 28, 37);
                uint32_t s = ((c | c << 16) & 0x07E0F81F) * nap >> 5;
                if (nap > 32) s = bright(c, nap); else s &= 0x07E0F81F;
                out[x] = uint16_t(s | s >> 16);
            }
        }
    }
    int size() const { return n_; }

private:
    struct Rgb { float r, g, b; };
    struct Push { float x = 0, y = 0; };
    struct Hair { int16_t x, y; uint16_t id; };
    int n_ = 0, cells_ = 0;
    Coat coat_;
    std::vector<Hair> hairs_;
    size_t next_ = 0;
    float combed_ = 0;
    uint32_t seed_ = 1;
    std::vector<uint16_t> colour_;
    std::vector<uint8_t> height_;
    std::vector<Push> push_, comb_;

    static uint32_t bright(uint32_t c, int k) {
        const uint32_t r = std::min<uint32_t>(31, (c >> 11) * k >> 5), g = std::min<uint32_t>(63, (c >> 5 & 63) * k >> 5), b = std::min<uint32_t>(31, (c & 31) * k >> 5);
        return r << 11 | b | g << 21;
    }
    static Rgb rgb(uint32_t c) { return {(c >> 16) / 255.f, (c >> 8 & 255) / 255.f, (c & 255) / 255.f}; }
    static float noise(uint32_t i) { i = (i ^ 61) ^ (i >> 16); i *= 9; i ^= i >> 4; i *= 0x27d4eb2d; i ^= i >> 15; return float(i & 0xFFFF) / 65535.f; }
    static float light(float x, float y) {
        const float z = std::sqrt(std::max(0.f, 1 - (x * x + y * y) * .85f));
        return .50f + .62f * std::max(0.f, -.42f * x - .55f * y + .72f * z);
    }
    float random() { seed_ = seed_ * 1664525 + 1013904223; return float(seed_ >> 16) / 65536.f; }

    // One hair, root to tip. (alongX, alongY): the way a finger combs it, by share.
    // Into paint while the coat is made, straight into the picture afterwards.
    void hair(const Hair& h, float alongX, float alongY, float share, std::vector<float>* paint) {
        const Coat& coat = coat_;
        const float S = float(n_), c = S / 2, x = h.x, y = h.y;
        const uint32_t id = h.id;
        const Rgb root = rgb(coat.root), tip = rgb(coat.tip);
        // The coat parts at the nose and runs outwards and down.
        float dx = x / c, dy = y / c - .08f;
        const float d = std::max(.05f, std::hypot(dx, dy));
        dx /= d; dy = dy / d + .35f;
        const float swirl = .5f * std::sin(x / S * 9 + 1) * std::cos(y / S * 8) + (noise(id * 13) - .5f) * .35f;
        const float cs = std::cos(swirl), sn = std::sin(swirl), k = 1 / std::max(.1f, std::hypot(dx, dy));
        float ux = (dx * cs - dy * sn) * k, uy = (dx * sn + dy * cs) * k;
        if (share > 0) {
            const float a = (noise(id * 17) - .5f) * .5f;
            ux += ((alongX - alongY * a) - ux) * share; uy += ((alongY + alongX * a) - uy) * share;
            const float q = 1 / std::max(.2f, std::hypot(ux, uy));
            ux *= q; uy *= q;
        }
        const float L = coat.length * S * (.38f + .75f * std::min(1.f, d * 1.1f)) * (.75f + .5f * noise(id * 5 + 1));
        // Hairs of a lock lean to its middle.
        const float grid = coat.length * S * .55f, gx = std::floor(x / grid), gy = std::floor(y / grid);
        const uint32_t lockId = uint32_t(int(gx) * 7919 + int(gy) * 104729);
        const float mx = (gx + .2f + .6f * noise(lockId)) * grid - x, my = (gy + .2f + .6f * noise(lockId + 9)) * grid - y;
        const float tone = (.80f + .36f * noise(id * 3 + 2)) * (.9f + .2f * noise(lockId + 5));
        const float W = std::max(.8f, coat.width * S * .5f) * (.8f + .5f * noise(id * 11));
        const int steps = std::max(3, int(L * (paint ? 1.3f : .8f)));
        for (int s = 0; s <= steps; ++s) {
            const float u = float(s) / steps, v = u * u * coat.lock;
            float px = x + ux * L * u + mx * v, py = y + uy * L * u + my * v;
            if (coat.curl > 0) {
                const float a = u * 9 + noise(lockId) * 6.28f, q = coat.curl * L * .22f * u;
                px += std::cos(a) * q; py += std::sin(a) * q;
            }
            const float w = W * std::pow(1 - u, .6f) + .25f, shade = light(px / c, py / c) * tone * (.45f + .65f * u);
            const float m = u * u * (3 - 2 * u);
            dab(paint, px + c, py + c, w, {(root.r + (tip.r - root.r) * m) * shade, (root.g + (tip.g - root.g) * m) * shade, (root.b + (tip.b - root.b) * m) * shade}, uint8_t(40 + 215 * u));
        }
    }
    void dab(std::vector<float>* paint, float x, float y, float w, Rgb c, uint8_t h) {
        const int x0 = std::max(0, int(x - w - 1)), x1 = std::min(n_ - 1, int(x + w + 1)), y0 = std::max(0, int(y - w - 1)), y1 = std::min(n_ - 1, int(y + w + 1));
        for (int j = y0; j <= y1; ++j) for (int i = x0; i <= x1; ++i) {
            const float a = std::clamp(w - std::hypot(i + .5f - x, j + .5f - y) + .5f, 0.f, 1.f);
            if (a <= 0) continue;
            if (!paint) {
                const uint16_t old = colour_[j * n_ + i];
                const auto part = [&](int was, float want, int top) { return std::clamp(int(was + (want * top - was) * a + .5f), 0, top); };
                colour_[j * n_ + i] = uint16_t(part(old >> 11, c.r, 31) << 11 | part(old >> 5 & 63, c.g, 63) << 5 | part(old & 31, c.b, 31));
                continue;
            }
            float* p = &(*paint)[(j * n_ + i) * 3];
            p[0] += (c.r - p[0]) * a; p[1] += (c.g - p[1]) * a; p[2] += (c.b - p[2]) * a;
            if (a > .5f) height_[j * n_ + i] = h;
        }
    }
};

}  // namespace furlab
