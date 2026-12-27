// The desktop simulator's layered fur, drawn for real. With a folder as the
// argument it also saves the pictures there (PPM). The pictures are small: a
// Mac without a graphics chip needs seconds for each.
#define SDL_MAIN_HANDLED  // this main is the real one, on Windows too
#include <SDL.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>

#include "../backends/sim/src/sim_fur.hpp"

using namespace companion3d;
using toy::sim::FurPace;
using toy::sim::FurRenderer;

static void check(bool ok, const char* why) {
    if (!ok) {
        std::fprintf(stderr, "%s\n", why);
        std::exit(1);
    }
}

int main(int argc, char** argv) {
    SDL_SetMainReady();
    {
        FurPace fast, slow, hopeless;
        for (int i = 0; i < 600; ++i) check(!fast.drawn(8), "a fast PC keeps the fur");
        check(fast.step() == 0 && fast.layers() == 1 && fast.pixels() == 1, "a fast PC keeps every layer");
        for (int i = 0; i < 600; ++i) check(!slow.drawn(35), "a slow PC still draws the fur");
        check(slow.layers() < .5f && slow.pixels() < .5f, "a slow PC draws less");
        for (int i = 0; i < 2000; ++i) slow.drawn(5);
        check(slow.step() == 0, "the detail comes back when the chip is free again");
        bool gone = false;
        for (int i = 0; i < 600 && !gone; ++i) gone = hopeless.drawn(200);
        check(gone, "a hopeless PC gives up");
    }
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        std::printf("skipped: no screen (%s)\n", SDL_GetError());
        return 77;
    }
    SDL_setenv("TOY_SIM_SOFTWARE_GL", "1", 1);
    std::string why;
    auto fur = FurRenderer::create(why);
    if (!fur) {
        std::printf("skipped: %s\n", why.c_str());
        SDL_Quit();
        return 77;
    }
    std::printf("%s\n", fur->chip().c_str());
    TrumboRig rig;
    CoatHand hand;
    std::vector<std::vector<uint8_t>> seen;
    auto picture = [&](const char* name, State s, int size) {
        s.rotation = .3f;
        const std::vector<uint8_t>* p = nullptr;
        const auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < 2; ++i) {
            s.time = 11.6f + i * .05f;
            rig.pose(s);
            p = fur->draw(rig, hand, s, {size, 1.5f, 1.f}, .05f);
            check(p && p->size() == size_t(size) * size * 4, "a picture");
        }
        std::printf("%s: %.0f ms a picture\n", name, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / 2);
        // The ground in a corner, his cream belly in the middle, his feet below: the right way up.
        auto at = [&](float x, float y) { return p->data() + (int(y * size) * size + int(x * size)) * 4; };
        check(at(.03f, .03f)[0] > 200 && at(.03f, .03f)[2] > 160, "the ground");
        check(s.material == 4 || at(.5f, .72f)[0] > at(.5f, .72f)[2] + 10, "a cream belly");
        seen.push_back(*p);
        if (argc > 1)
            if (FILE* f = std::fopen((std::string(argv[1]) + "/" + name + ".ppm").c_str(), "wb")) {
                std::fprintf(f, "P6 %d %d 255\n", size, size);
                for (size_t i = 0; i < p->size(); i += 4) std::fwrite(p->data() + i, 1, 3, f);
                std::fclose(f);
            }
    };
    State s;
    for (const auto& [name, material] : {std::pair<const char*, int>{"plush", 0}, {"long", 1}, {"velvet", 4}, {"short", 6}}) {
        s = {};
        s.material = material;
        picture(name, s, 240);
    }
    s.material = 1;
    // Single hairs move under a hand: that needs a bigger picture.
    picture("combed", s, 480);
    // A stroke over the belly combs the hair there.
    const auto from = hand.pick(rig, .5f, .66f, {.3f}), to = hand.pick(rig, .5f, .76f, {.3f});
    check(from && to, "the belly is under the mouse");
    check(hand.stroke(rig, from->at, to->at), "a stroke");
    picture("stroked", s, 480);
    s.mood = 1;
    s.emotion = 4;
    picture("surprised", s, 320);
    const auto changed = [&](size_t a, size_t b) {
        size_t n = 0;
        for (size_t k = 0; k < seen[a].size(); k += 4) n += std::abs(int(seen[a][k]) - int(seen[b][k])) > 16;
        std::printf("%zu points differ\n", n);
        return n;
    };
    for (size_t i = 1; i < 4; ++i) check(changed(i, i - 1) > 1500, "every coat looks different");
    check(changed(5, 4) > 1500, "a stroke shows");
    s.material = 2;
    check(!fur->draw(rig, hand, s, {}, .05f), "smooth skin has no coat");
    fur.reset();
    SDL_Quit();
    return 0;
}
