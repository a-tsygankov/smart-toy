// Draws the plush face with a real coat: stills, a short film and timings.
#include <chrono>
#include <cstdio>
#include <string>
#include "fur_panel.hpp"
#include "toy/core/plush_face.hpp"

const uint16_t* furlabCoat = nullptr;
using namespace toy;
using Clock = std::chrono::steady_clock;
static double since(Clock::time_point t) { return std::chrono::duration<double, std::milli>(Clock::now() - t).count(); }

static void save(const std::string& path, const std::vector<uint16_t>& fb, int n) {
    FILE* f = fopen(path.c_str(), "wb");
    fprintf(f, "P6\n%d %d\n255\n", n, n);
    for (uint16_t v : fb) {
        const uint8_t p[3] = {uint8_t((v >> 11) * 255 / 31), uint8_t((v >> 5 & 63) * 255 / 63), uint8_t((v & 31) * 255 / 31)};
        fwrite(p, 1, 3, f);
    }
    fclose(f);
}

struct Screen {
    int n;
    furlab::FurPanel fur;
    core::PlushFaceRenderer face;
    std::vector<uint16_t> coat, fb;
    double furMs = 0, faceMs = 0;
    explicit Screen(int size) : n(size), coat(size * size), fb(size * size) {}
    void draw(const core::EyePose& pose) {
        auto t = Clock::now();
        for (int y = 0; y < n; ++y) fur.row(y, &coat[y * n]);
        furMs = since(t);
        furlabCoat = coat.data();
        hal::DisplayInfo info;
        info.width = info.height = uint16_t(n);
        t = Clock::now();
        face.draw(fb, info, pose);
        faceMs = since(t);
        furlabCoat = nullptr;
    }
};

int main(int argc, char** argv) {
    const std::string out = argc > 1 ? argv[1] : ".";
    using core::Mood;
    struct Look { const char* name; furlab::Coat coat; Mood mood; };
    const Look looks[] = {
        {"honey", {}, Mood::Happy},
        {"monster", {0x2E7F96, 0x9BE3D6, .13f, .013f, .8f, 0, 5}, Mood::Excited},
        {"lamb", {0xBFA486, 0xFFF6E6, .075f, .016f, .9f, 1, 6}, Mood::Caring},
        {"plush", {0xC4527F, 0xFFC1D6, .045f, .010f, .3f, 0, 5}, Mood::Curious},
    };
    for (int n : {466, 240}) for (const Look& l : looks) {
        Screen s(n);
        const auto t = Clock::now();
        s.fur.build(n, l.coat);
        const double built = since(t);
        core::EyePose pose;
        pose.mood = l.mood;
        pose.moodLevel = 1;
        s.face.setSmoothing(false);
        double fur = 0, face = 0;
        for (int i = 0; i < 20; ++i) {
            pose.nowMs = 1000 + i * 33;
            s.fur.step(i * .033f, .033f, 0, 0, 0, 0);
            s.draw(pose);
            fur += s.furMs / 20; face += s.faceMs / 20;
        }
        printf("%d px %-8s painted once in %.0f ms; a frame: coat %.2f ms, face %.2f ms\n", n, l.name, built, fur, face);
        save(out + "/" + l.name + std::to_string(n) + ".ppm", s.fb, n);
        // Stroked across the forehead and the cheek.
        for (int k = 0; k < 24; ++k) {
            const float u = k / 23.f;
            s.fur.stroke(n * (.2f + .6f * u), n * (.17f - .05f * std::sin(u * 3.1f)), 5, 0);
            s.fur.stroke(n * .84f, n * (.85f - .45f * u), 0, -5);
        }
        s.fur.step(1, .033f, 0, 0, 0, 0);
        s.draw(pose);
        save(out + "/" + l.name + std::to_string(n) + "-stroked.ppm", s.fb, n);
    }
    if (argc > 2) {  // frames of a film
        const int n = 466;
        Screen s(n);
        s.fur.build(n, looks[0].coat);
        float vx = 0, sway = 0;
        for (int i = 0; i < 250; ++i) {
            const float t = i / 25.f;
            core::EyePose pose;
            pose.nowMs = uint64_t(1000 + i * 40);
            pose.moodLevel = 1;
            pose.mood = t < 2 ? Mood::Neutral : t < 5.2f ? Mood::Caring : t < 7.6f ? Mood::Surprised : Mood::Happy;
            pose.blink = std::max(0.f, 1 - std::fabs(std::fmod(t, 3.1f) - 2.9f) * 9);
            if (t > 2 && t < 5) {
                const float u = std::fmod(t - 2, 1.5f) / 1.5f;
                s.fur.stroke(n * (.15f + .7f * u), n * (.16f - .05f * std::sin(u * 3.1f)), 5, 0);
                pose.lookX = u * 1.2f - .6f; pose.lookY = -.5f;
            }
            if (t < 2) { const float want = 14 * std::sin(t * 5); vx = want - sway; sway += vx * .3f; } else sway *= .9f;
            s.fur.step(t, .04f, sway, 0, t > 7.6f ? 1 : 0, t > 5.2f && t < 7.4f ? 1 : 0);
            s.draw(pose);
            char name[32];
            snprintf(name, sizeof name, "/film%04d.ppm", i);
            save(out + name, s.fb, n);
        }
    }
}
