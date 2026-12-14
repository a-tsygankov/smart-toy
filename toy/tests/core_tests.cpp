// Tests of the toy core against the simulator backend, with a virtual clock.
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "sim_board.hpp"
#include "sim_support.hpp"
#include "toy/core/toy_core.hpp"

using namespace toy;

namespace {

int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::fprintf(stderr, "  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                          \
        }                                                                        \
    } while (0)

struct Rig {
    sim::SimBoard sim;
    sim::MicSource mic;
    core::ToyCore core;
    uint64_t played = 0;

    explicit Rig(hal::DisplayInfo display = {240, 240, hal::DisplayShape::Round}, core::CoreConfig cfg = {})
        : sim(makeCfg(display)), mic(sim::MicMode::Tone, 16000, 440.0f), core(sim.board(), cfg) {
        core.begin();
    }

    static sim::SimConfig makeCfg(hal::DisplayInfo d) {
        sim::SimConfig c;
        c.display = d;
        c.virtualTime = true;
        c.storageDir = "";
        return c;
    }

    void run(uint64_t ms) {
        int16_t buf[128];
        for (uint64_t t = 0; t < ms; t += 5) {
            mic.pump(sim.mic, sim.clock.nowMs());
            core.tick();
            played += sim.speaker.drain(buf, 80);
            sim.clock.advance(5);
        }
    }
    void press(hal::InputKind k) { sim.press(k); }
};

void testTurnIsCapturedAndPlayedBack() {
    Rig r;
    r.press(hal::InputKind::SqueezeDown);
    r.run(50);
    CHECK(r.core.status().mode == core::Mode::Listening);
    CHECK(r.sim.mic.started());
    CHECK(r.core.status().expression == core::Expression::Listening);
    r.run(950);
    r.press(hal::InputKind::SqueezeUp);
    r.run(20);
    CHECK(r.core.status().mode == core::Mode::Speaking);
    CHECK(!r.sim.mic.started());  // half duplex
    const uint32_t captured = r.core.status().capturedSamples;
    CHECK(captured > 15000 && captured < 17000);
    r.run(1500);
    CHECK(r.core.status().mode == core::Mode::Idle);
    CHECK(r.core.status().turns == 1);
    CHECK(r.played == captured);
}

void testShortSqueezeIsIgnored() {
    Rig r;
    r.press(hal::InputKind::SqueezeDown);
    r.run(100);
    r.press(hal::InputKind::SqueezeUp);
    r.run(100);
    CHECK(r.core.status().mode == core::Mode::Idle);
    CHECK(r.core.status().turns == 0);
    CHECK(r.played == 0);
}

void testStopSilencesAtOnce() {
    Rig r;
    r.press(hal::InputKind::SqueezeDown);
    r.run(1000);
    r.press(hal::InputKind::SqueezeUp);
    r.run(200);
    CHECK(r.core.status().mode == core::Mode::Speaking);
    r.press(hal::InputKind::StopPressed);
    r.run(5);
    CHECK(r.core.status().mode == core::Mode::Idle);
    CHECK(r.sim.speaker.pending() == 0);
    CHECK(!r.sim.speaker.started());
    CHECK(!r.sim.motor.enabled());
    const uint64_t before = r.played;
    r.run(500);
    CHECK(r.played == before);
}

void testSqueezeInterruptsSpeech() {
    Rig r;
    r.press(hal::InputKind::SqueezeDown);
    r.run(1000);
    r.press(hal::InputKind::SqueezeUp);
    r.run(200);
    r.press(hal::InputKind::SqueezeDown);
    r.run(20);
    CHECK(r.core.status().mode == core::Mode::Listening);
    CHECK(!r.sim.speaker.started());
}

void testMuteDropsCaptureAndBlocksListening() {
    Rig r;
    r.press(hal::InputKind::SqueezeDown);
    r.run(500);
    r.press(hal::InputKind::MuteOn);
    r.run(10);
    CHECK(r.core.status().mode == core::Mode::Idle);
    CHECK(r.core.status().capturedSamples == 0);
    CHECK(!r.sim.mic.started());
    r.press(hal::InputKind::SqueezeUp);
    r.press(hal::InputKind::SqueezeDown);
    r.run(100);
    CHECK(r.core.status().mode == core::Mode::Idle);
    CHECK(r.core.status().expression == core::Expression::Muted);
    CHECK(r.sim.mic.startCount() == 1);
}

void testHeatAndBatteryRest() {
    Rig r;
    r.sim.power.state().temperatureC = 55.0f;
    r.run(50);
    CHECK(r.core.status().mode == core::Mode::Resting);
    CHECK(r.core.status().expression == core::Expression::Hot);
    CHECK(r.sim.eyes.brightness() == 10);
    r.press(hal::InputKind::SqueezeDown);
    r.run(50);
    CHECK(r.core.status().mode == core::Mode::Resting);  // no capture while hot
    r.sim.power.state().temperatureC = 47.0f;
    r.run(50);
    CHECK(r.core.status().mode == core::Mode::Resting);  // hysteresis
    r.sim.power.state().temperatureC = 40.0f;
    r.run(50);
    CHECK(r.core.status().mode == core::Mode::Idle);
    CHECK(r.sim.eyes.brightness() == 100);

    r.sim.power.state().batteryPercent = 3;
    r.run(50);
    CHECK(r.core.status().mode == core::Mode::Resting);
    CHECK(r.core.status().expression == core::Expression::Sleepy);
    r.sim.power.state().charging = true;
    r.run(50);
    CHECK(r.core.status().mode == core::Mode::Idle);
}

void testTurnCounterPersists() {
    Rig r;
    r.press(hal::InputKind::SqueezeDown);
    r.run(600);
    r.press(hal::InputKind::SqueezeUp);
    r.run(1500);
    CHECK(r.core.status().turns == 1);
    core::ToyCore again(r.sim.board());  // same storage, as after a reset
    again.begin();
    CHECK(again.status().turns == 1);
}

void testCaptureLimit() {
    core::CoreConfig cfg;
    cfg.maxCaptureMs = 2000;
    Rig r({240, 240, hal::DisplayShape::Round}, cfg);
    r.press(hal::InputKind::SqueezeDown);
    r.run(2600);
    CHECK(r.core.status().mode == core::Mode::Speaking);
    CHECK(r.core.status().capturedSamples == 32000);
}

void testDimsWhenIdle() {
    core::CoreConfig cfg;
    cfg.dimAfterMs = 1000;
    Rig r({240, 240, hal::DisplayShape::Round}, cfg);
    r.run(1100);
    CHECK(r.sim.eyes.brightness() == cfg.dimPercent);
    r.press(hal::InputKind::SqueezeDown);
    r.run(10);
    CHECK(r.sim.eyes.brightness() == 100);
}

void testDisplaysOfAnyShape() {
    const hal::DisplayInfo displays[] = {
        {240, 240, hal::DisplayShape::Round},
        {466, 466, hal::DisplayShape::Round},
        {240, 320, hal::DisplayShape::Rectangle},
        {480, 320, hal::DisplayShape::Rectangle},
        {64, 32, hal::DisplayShape::Rectangle},
    };
    for (const auto& d : displays) {
        Rig r(d);
        r.run(100);
        CHECK(r.sim.eyes.frameWidth() == d.width);
        CHECK(r.sim.eyes.frameHeight() == d.height);
        size_t lit = 0, litOutside = 0;
        const auto& f = r.sim.eyes.frame();
        for (int y = 0; y < d.height; ++y)
            for (int x = 0; x < d.width; ++x)
                if (f[static_cast<size_t>(y) * d.width + x]) {
                    ++lit;
                    if (!sim::insidePanel(x, y, d.width, d.height, d.shape)) ++litOutside;
                }
        CHECK(lit > static_cast<size_t>(d.width) * d.height / 50);  // eyes are visible
        CHECK(litOutside == 0);                                      // nothing drawn off a round panel
    }
    // Changing the panel at run time re-lays out the next frame.
    Rig r;
    r.sim.eyes.setInfo({320, 240, hal::DisplayShape::Rectangle});
    r.run(100);
    CHECK(r.sim.eyes.frameWidth() == 320);
}

void testScriptParsing() {
    const std::string path = "core_tests_script.txt";
    {
        std::ofstream f(path);
        f << "# comment\n100 squeeze 400\n50 temp 60\n\n900 shape rect\n";
    }
    sim::Script s;
    std::string err;
    CHECK(s.load(path, err));
    auto first = s.due(100);
    CHECK(first.size() == 2);
    CHECK(first.size() == 2 && first[0].command == "temp" && first[1].command == "squeeze_down");
    auto rest = s.due(1000);
    CHECK(rest.size() == 2 && rest[0].command == "squeeze_up" && rest[0].atMs == 500);
    std::remove(path.c_str());
}

}  // namespace

int main() {
    struct {
        const char* name;
        void (*fn)();
    } tests[] = {
        {"turn is captured and played back", testTurnIsCapturedAndPlayedBack},
        {"short squeeze is ignored", testShortSqueezeIsIgnored},
        {"stop silences at once", testStopSilencesAtOnce},
        {"squeeze interrupts speech", testSqueezeInterruptsSpeech},
        {"mute drops capture and blocks listening", testMuteDropsCaptureAndBlocksListening},
        {"heat and low battery make the toy rest", testHeatAndBatteryRest},
        {"turn counter persists", testTurnCounterPersists},
        {"capture limit ends the turn", testCaptureLimit},
        {"eyes dim when idle", testDimsWhenIdle},
        {"displays of any size and shape", testDisplaysOfAnyShape},
        {"script parsing", testScriptParsing},
    };
    for (const auto& t : tests) {
        const int before = failures;
        t.fn();
        std::printf("%s %s\n", failures == before ? "ok  " : "FAIL", t.name);
    }
    std::printf("%d failure(s)\n", failures);
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
