// Tests of the toy core against the simulator backend, with a virtual clock.
#include <cmath>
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
    // The classic face too.
    for (const auto& d : displays) {
        core::CoreConfig cfg;
        cfg.face = core::FaceStyle::Classic;
        Rig r(d, cfg);
        r.run(100);
        CHECK(r.sim.eyes.frameWidth() == d.width);
    }
    // Changing the panel at run time re-lays out the next frame.
    Rig r;
    r.sim.eyes.setInfo({320, 240, hal::DisplayShape::Rectangle});
    r.run(100);
    CHECK(r.sim.eyes.frameWidth() == 320);
}

// A brain that answers hello with one line in a given mood.
class MoodBrain : public core::BrainLink {
public:
    explicit MoodBrain(core::Mood m) : mood_(m) {}
    const char* name() const override { return "mood"; }
    void begin() override { ready_ = true; }
    void turn(const std::vector<int16_t>&, uint32_t) override {}
    void noAnswer() override {}
    void stopped() override {}
    bool poll(core::BrainReply& out) override {
        if (!ready_) return false;
        ready_ = false;
        out.pcm.assign(8000, 0);  // half a second
        for (size_t i = 0; i < out.pcm.size(); ++i) out.pcm[i] = static_cast<int16_t>((i % 40 < 20) ? 8000 : -8000);
        out.caption = "Hooray!";
        out.mood = mood_;
        return true;
    }

private:
    core::Mood mood_;
    bool ready_ = false;
};

void testReplyMoodShowsOnTheFace() {
    sim::SimBoard sim(Rig::makeCfg({240, 240, hal::DisplayShape::Round}));
    MoodBrain brain(core::Mood::Excited);
    core::CoreConfig cfg;
    core::ToyCore c(sim.board(), cfg, &brain);
    c.begin();
    int16_t buf[128];
    auto run = [&](uint64_t ms) {
        for (uint64_t t = 0; t < ms; t += 5) {
            c.tick();
            sim.speaker.drain(buf, 80);
            sim.clock.advance(5);
        }
    };
    run(100);
    CHECK(c.status().mode == core::Mode::Speaking);
    CHECK(c.status().mood == core::Mood::Excited);
    CHECK(c.status().moodLevel == 1.0f);
    run(1000);  // the line is over; the feeling stays a little
    CHECK(c.status().mode == core::Mode::Idle);
    CHECK(c.status().moodLevel == 1.0f);
    run(cfg.moodLingerMs + 1000);  // then relaxes
    CHECK(c.status().moodLevel == 0.0f);
}

void testPlushFaceMoodsDiffer() {
    const hal::DisplayInfo d{240, 240, hal::DisplayShape::Round};
    core::Mood m;
    CHECK(core::parseMood("caring", m) && m == core::Mood::Caring);
    CHECK(!core::parseMood("angry", m));
    std::vector<std::vector<uint16_t>> frames;
    for (int i = 0; i < core::kMoodCount; ++i) {
        core::PlushFaceRenderer r;
        r.setSmoothing(false);
        core::EyePose p;
        p.mood = static_cast<core::Mood>(i);
        p.moodLevel = 1.0f;
        std::vector<uint16_t> fb;
        r.draw(fb, d, p);
        CHECK(fb.size() == 240u * 240u);
        for (const auto& f : frames) CHECK(f != fb);  // every mood looks different
        frames.push_back(std::move(fb));
    }
    // Smoothing eases towards a new mood instead of jumping to it.
    core::PlushFaceRenderer r;
    core::EyePose p;
    std::vector<uint16_t> fb;
    r.draw(fb, d, p);
    p.mood = core::Mood::Sad;
    p.moodLevel = 1.0f;
    p.nowMs = 33;
    r.draw(fb, d, p);
    const float want = core::moodShape(core::Mood::Sad).browAngle;
    CHECK(r.current().browAngle > 0.0f && r.current().browAngle < want);
    for (int i = 2; i < 40; ++i) {
        p.nowMs = 33u * i;
        r.draw(fb, d, p);
    }
    CHECK(std::fabs(r.current().browAngle - want) < 0.01f);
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

// The goggle eye: draws on any panel, moods change it, blinks close it, and
// the info and text panels show inside the pupil and go away on a squeeze.
void testGoggleEye() {
    using core::EyePose;
    const hal::DisplayInfo round{240, 240, hal::DisplayShape::Round};
    auto px = [](const std::vector<uint16_t>& fb, int x, int y) { return fb[static_cast<size_t>(y) * 240 + x]; };
    auto red = [](uint16_t c) { return (c >> 11) & 31; };
    auto blue = [](uint16_t c) { return c & 31; };
    core::GoggleEyeRenderer r;
    r.setSmoothing(false);
    std::vector<uint16_t> open, closed, happy, info;
    EyePose p;
    r.draw(open, round, p);
    CHECK(open.size() == 240u * 240u);
    // The pupil is dark in the middle; the white of the eye is light beside it.
    CHECK(red(px(open, 120, 120)) < 4);
    CHECK(red(px(open, 30, 110)) > 24 && blue(px(open, 30, 110)) > 22);
    p.blink = 1.0f;
    r.draw(closed, round, p);
    // Closed: the middle is the yellow lid (red and green high, blue low).
    CHECK(red(px(closed, 120, 120)) > 24 && blue(px(closed, 120, 120)) < 14);
    p = EyePose{};
    p.mood = core::Mood::Happy;
    p.moodLevel = 1.0f;
    r.draw(happy, round, p);
    size_t diff = 0;
    for (size_t i = 0; i < open.size(); ++i) diff += open[i] != happy[i];
    CHECK(diff > open.size() / 20);
    // Every mood draws something different from neutral.
    for (int m = 1; m < core::kMoodCount; ++m) {
        EyePose q;
        q.mood = static_cast<core::Mood>(m);
        q.moodLevel = 1.0f;
        std::vector<uint16_t> fb;
        r.draw(fb, round, q);
        size_t d = 0;
        for (size_t i = 0; i < fb.size(); ++i) d += fb[i] != open[i];
        CHECK(d > fb.size() / 50);
    }
    // Info panel: dark inside the pupil with light text in the middle rows.
    p = EyePose{};
    p.panel = core::FacePanel::Info;
    p.panelTitle = "status";
    p.panelLines = {"battery 80%", "wifi ok"};
    p.panelGauge = 0.8f;
    r.draw(info, round, p);
    CHECK(red(px(info, 60, 60)) < 6);
    size_t lit = 0;
    for (int y = 90; y < 150; ++y)
        for (int x = 50; x < 190; ++x) lit += red(px(info, x, y)) > 20;
    CHECK(lit > 200);
    // Half resolution looks the same, only coarser.
    core::GoggleEyeRenderer half;
    half.setSmoothing(false);
    half.setScale(2);
    std::vector<uint16_t> coarse;
    half.draw(coarse, {466, 466, hal::DisplayShape::Round}, EyePose{});
    CHECK(coarse.size() == 466u * 466u);
    CHECK(red(coarse[233u * 466u + 233u]) < 4);

    // Through the core: the eye face, a text panel, and a squeeze brings the eye back.
    core::CoreConfig cfg;
    cfg.face = core::FaceStyle::Eye;
    Rig rig(round, cfg);
    rig.run(100);
    CHECK(rig.core.status().face == core::FaceStyle::Eye);
    rig.core.showText("Hello!", 0);
    rig.run(1500);
    CHECK(rig.core.status().panel == core::FacePanel::Text);
    CHECK(red(rig.sim.eyes.frame()[60u * 240u + 60u]) < 6);  // inside the pupil
    rig.core.showPage("from the laptop", {"one", "two"}, 500);
    rig.run(1000);
    CHECK(rig.core.status().panel == core::FacePanel::Face);  // timed out
    rig.core.showPanel(core::FacePanel::Info);
    rig.run(100);
    rig.press(hal::InputKind::SqueezeDown);
    rig.run(400);
    CHECK(rig.core.status().mode == core::Mode::Listening);
    CHECK(rig.core.status().panel == core::FacePanel::Face);
    rig.press(hal::InputKind::SqueezeUp);
    rig.run(100);
    core::FaceStyle fs;
    CHECK(core::parseFaceStyle("minion", fs) && fs == core::FaceStyle::Eye);
}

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
        {"reply mood shows on the face", testReplyMoodShowsOnTheFace},
        {"plush face moods differ", testPlushFaceMoodsDiffer},
        {"goggle eye", testGoggleEye},
    };
    for (const auto& t : tests) {
        const int before = failures;
        t.fn();
        std::printf("%s %s\n", failures == before ? "ok  " : "FAIL", t.name);
    }
    std::printf("%d failure(s)\n", failures);
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
