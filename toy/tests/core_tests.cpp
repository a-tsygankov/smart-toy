// Tests of the toy core against the simulator backend, with a virtual clock.
#include <algorithm>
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
    explicit MoodBrain(core::Mood m, core::SceneKind scene = core::SceneKind::Eyes) : mood_(m), scene_(scene) {}
    const char* name() const override { return "mood"; }
    void begin() override { ready_ = true; }
    using core::BrainLink::turn;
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
        out.scene.kind = scene_;
        out.scene.text = "Masha";
        out.scene.number = 5;
        return true;
    }

private:
    core::Mood mood_;
    core::SceneKind scene_;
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


// ------------------------------------------------------------- character
// The character (character.hpp): taps, long presses, shakes, idle bits, drives.

void testTapGiggles() {
    Rig r;
    r.run(100);
    r.press(hal::InputKind::SqueezeDown);  // the round screen sends the touch first
    r.run(100);
    r.press(hal::InputKind::SqueezeUp);
    r.press(hal::InputKind::Tap);
    r.run(60);
    CHECK(r.core.status().turns == 0);  // the short squeeze was no turn
    CHECK(r.core.status().mode == core::Mode::Speaking);
    CHECK(r.core.status().giggling);
    CHECK(r.core.status().bit == core::Bit::Giggle);
    CHECK(r.core.status().faceMood == core::Mood::Happy);
    CHECK(r.core.status().faceMoodLevel == 1.0f);
    const uint64_t before = r.played;
    r.run(1500);
    CHECK(r.played > before + 3000);  // the giggle was heard
    CHECK(r.core.status().mode == core::Mode::Idle);
    CHECK(!r.core.status().giggling);
    CHECK(r.core.status().taps == 1);
    CHECK(r.core.status().drives.joy > 0.05f);
}

void testManyTapsMakeItDizzy() {
    Rig r;
    r.run(100);
    for (int i = 0; i < 4; ++i) {
        r.press(hal::InputKind::Tap);
        r.run(300);
    }
    CHECK(r.core.status().bit == core::Bit::Giggle);
    r.press(hal::InputKind::Tap);  // the fifth in a row
    r.run(400);
    CHECK(r.core.status().bit == core::Bit::Dizzy);
    CHECK(r.core.status().hasLook);
    CHECK(r.core.status().faceMood == core::Mood::Surprised);
    r.run(2500);
    CHECK(r.core.status().bit == core::Bit::None);
    // A shake makes it dizzy too, a pick-up startles it.
    r.press(hal::InputKind::Shake);
    r.run(50);
    CHECK(r.core.status().bit == core::Bit::Dizzy);
    r.run(2500);
    r.press(hal::InputKind::PickedUp);
    r.run(50);
    CHECK(r.core.status().bit == core::Bit::Startle);
}

void testLongPressShowsStatus() {
    core::CoreConfig cfg;
    cfg.face = core::FaceStyle::Eye;
    {
        // Held without a word: the status page, not a turn.
        Rig r({240, 240, hal::DisplayShape::Round}, cfg);
        r.mic = sim::MicSource(sim::MicMode::Silence, 16000, 0.0f);
        r.run(100);
        r.press(hal::InputKind::SqueezeDown);
        r.run(950);
        r.press(hal::InputKind::LongPress);
        r.run(300);
        CHECK(r.core.status().mode == core::Mode::Listening);
        r.press(hal::InputKind::SqueezeUp);
        r.run(100);
        CHECK(r.core.status().turns == 0);
        CHECK(r.core.status().panel == core::FacePanel::Info);
        CHECK(r.core.status().mode == core::Mode::Idle);
        r.run(cfg.statusPageMs + 500);
        CHECK(r.core.status().panel == core::FacePanel::Face);  // times out
    }
    {
        // Held while talking: a normal turn (the tone is loud).
        Rig r({240, 240, hal::DisplayShape::Round}, cfg);
        r.run(100);
        r.press(hal::InputKind::SqueezeDown);
        r.run(950);
        r.press(hal::InputKind::LongPress);
        r.run(300);
        r.press(hal::InputKind::SqueezeUp);
        r.run(100);
        CHECK(r.core.status().turns == 1);
        CHECK(r.core.status().panel == core::FacePanel::Face);
    }
    {
        // Muted, the squeeze does not listen: the long press shows the page at once.
        Rig r({240, 240, hal::DisplayShape::Round}, cfg);
        r.press(hal::InputKind::MuteOn);
        r.run(100);
        r.press(hal::InputKind::LongPress);
        r.run(50);
        CHECK(r.core.status().panel == core::FacePanel::Info);
    }
}

void testIdleLife() {
    core::CoreConfig cfg;
    cfg.dimAfterMs = 600000;  // stay awake for this test
    Rig r({240, 240, hal::DisplayShape::Round}, cfg);
    int seen[core::kBitCount] = {};
    core::Bit last = core::Bit::None;
    for (int i = 0; i < 1200; ++i) {  // two minutes alone
        r.run(100);
        const core::Bit b = r.core.status().bit;
        if (b != last && b != core::Bit::None) ++seen[static_cast<int>(b)];
        last = b;
    }
    int bits = 0, kinds = 0;
    for (int n : seen) {
        bits += n;
        kinds += n > 0;
    }
    CHECK(bits >= 7);   // one every 7 to 16 s
    CHECK(kinds >= 2);  // not the same thing every time
    CHECK(r.core.status().drives.boredom == 1.0f);
    CHECK(r.core.status().drives.energy < 1.0f);
    CHECK(r.core.status().turns == 0);  // bits never start a turn
    // Calm: no bits at all.
    Rig calm({240, 240, hal::DisplayShape::Round}, cfg);
    calm.core.setLively(false);
    bool any = false;
    for (int i = 0; i < 300; ++i) {
        calm.run(100);
        any = any || calm.core.status().bit != core::Bit::None;
    }
    CHECK(!any);
    CHECK(calm.core.status().faceMoodLevel == 0.0f);
}

void testCharacterDrives() {
    core::CharacterConfig cfg;
    cfg.awakeMinutes = 1.0f;  // tire quickly
    cfg.restMinutes = 0.5f;
    core::Character c(cfg);
    core::Situation idle;
    idle.idle = true;
    uint64_t t = 0;
    for (; t < 50000; t += 100) c.update(t, idle);
    CHECK(c.drives().energy < 0.2f);
    CHECK(c.sleepy());
    CHECK(c.blinkMs() > 250);  // slow, heavy blinks
    c.play(core::Bit::None, t);
    core::CharacterLook l = c.look(t);
    CHECK(l.mood == core::Mood::Sleepy && l.moodLevel > 0.5f);
    // A tired toy yawns.
    int yawns = 0;
    for (int i = 0; i < 200; ++i) {
        t += 100;
        c.update(t, idle);
        if (c.bit() == core::Bit::Yawn) ++yawns;
    }
    CHECK(yawns > 0);
    // Dozing rests it.
    core::Situation dozing = idle;
    dozing.dimmed = true;
    for (uint64_t end = t + 40000; t < end; t += 100) c.update(t, dozing);
    CHECK(c.drives().energy > 0.9f);
    CHECK(!c.sleepy());

    // Replies move joy; the idle face follows.
    core::Character h;
    h.update(0, idle);
    h.replied(core::Mood::Happy, 0);
    h.replied(core::Mood::Happy, 0);
    h.update(100, idle);
    l = h.look(100);
    CHECK(l.mood == core::Mood::Happy && l.moodLevel > 0.15f);
    h.replied(core::Mood::Sad, 100);
    h.replied(core::Mood::Sad, 100);
    h.replied(core::Mood::Sad, 100);
    h.update(200, idle);
    CHECK(h.look(200).mood == core::Mood::Sad);
    CHECK(h.drives().joy < 0.0f);

    // Waiting for an answer: an expectant look at the child.
    core::Character w;
    core::Situation waiting = idle;
    waiting.awaitingAnswer = true;
    w.update(0, waiting);
    l = w.look(0);
    CHECK(l.mood == core::Mood::Curious && l.hasLook && l.lookX == 0.0f);

    // Held but silent: "go on?" after a moment; the child's voice resets it.
    core::Character g;
    core::Situation listening;
    listening.listening = true;
    g.update(0, listening);
    g.update(1000, listening);
    CHECK(g.look(1000).moodLevel == 0.0f);
    g.update(2000, listening);
    CHECK(g.look(2000).mood == core::Mood::Curious);
    listening.hearLevel = 0.6f;
    g.update(2100, listening);
    CHECK(g.look(2100).moodLevel == 0.0f);

    // Names round-trip.
    for (int i = 0; i < core::kBitCount; ++i) {
        core::Bit b;
        CHECK(core::parseBit(core::toString(static_cast<core::Bit>(i)), b) && b == static_cast<core::Bit>(i));
    }
}

void testGiggleSound() {
    std::vector<int16_t> a, b, c;
    core::synthGiggle(a, 16000, 7);
    core::synthGiggle(b, 16000, 7);
    core::synthGiggle(c, 16000, 8, 1.2f);
    CHECK(a == b);  // deterministic
    CHECK(a != c);
    CHECK(a.size() > 16000 * 3 / 10 && a.size() < 16000);  // about half a second
    int peak = 0;
    for (int16_t s : a) peak = std::max(peak, std::abs(static_cast<int>(s)));
    CHECK(peak > 3000 && peak < 32001);
}

// ------------------------------------------------- singing together (ADR 0009)
std::vector<int16_t> tone(float hz, uint32_t ms, float amp = 6000.0f, float glideOctaves = 0.0f) {
    const uint32_t n = 16 * ms;
    std::vector<int16_t> out(n);
    double phase = 0.0;
    for (uint32_t i = 0; i < n; ++i) {
        const double f = hz * std::pow(2.0, glideOctaves * i / n);
        phase += 2.0 * 3.14159265358979 * f / 16000.0;
        // A few harmonics, like a voice.
        out[i] = static_cast<int16_t>(amp * (0.7 * std::sin(phase) + 0.2 * std::sin(2 * phase) + 0.1 * std::sin(3 * phase)));
    }
    return out;
}

void testVoiceDetector() {
    core::VoiceDetector d(16000);
    const std::vector<int16_t> quiet(16 * 600, 0);
    d.feed(quiet.data(), quiet.size());
    CHECK(!d.started());
    CHECK(d.kind() == core::VoiceKind::Silent);
    CHECK(d.quietMs() >= 580);

    // Held notes: sung.
    d.reset();
    for (float hz : {262.0f, 294.0f, 330.0f}) {
        const auto n = tone(hz, 300);
        d.feed(n.data(), n.size());
    }
    CHECK(d.started());
    CHECK(d.kind() == core::VoiceKind::Sang);
    CHECK(std::fabs(d.lastHz() - 330.0f) < 10.0f);
    CHECK(d.quietMs() == 0);
    d.feed(quiet.data(), 16 * 300);
    CHECK(d.quietMs() >= 280);

    // A voice that keeps gliding, like speech: heard, but not sung.
    d.reset();
    for (int i = 0; i < 3; ++i) {
        const auto g = tone(180.0f, 300, 6000.0f, i % 2 ? -1.0f : 1.0f);
        d.feed(g.data(), g.size());
    }
    CHECK(d.started());
    CHECK(d.kind() == core::VoiceKind::Spoke);

    // Noise is not a voice, however loud.
    d.reset();
    std::vector<int16_t> noise(16 * 800);
    uint32_t x = 12345;
    for (auto& v : noise) {
        x = x * 1664525u + 1013904223u;
        v = static_cast<int16_t>(static_cast<int32_t>(x >> 16) - 32768) / 4;
    }
    d.feed(noise.data(), noise.size());
    CHECK(!d.started());

    // The toy's own last note still ringing at the start is ignored.
    d.reset();
    const auto ring = tone(440.0f, 100);
    d.feed(ring.data(), ring.size());
    CHECK(!d.started());
}

// A brain whose every reply is a song line with a gap: listen hands-free.
class GapBrain : public core::BrainLink {
public:
    const char* name() const override { return "gap"; }
    void begin() override { ready_ = true; }
    void turn(const std::vector<int16_t>&, uint32_t) override { ++turns; }
    void turn(const std::vector<int16_t>& pcm, uint32_t rate, const core::TurnInfo& info) override {
        turn(pcm, rate);
        last = info;
    }
    void noAnswer() override { ++silences; }
    void stopped() override {}
    bool poll(core::BrainReply& out) override {
        if (!ready_) return false;
        ready_ = false;
        out.pcm = tone(330.0f, 500);
        out.expectAnswer = true;
        out.answerTimeoutMs = 6000;
        out.handsFree = handsFree;
        out.handsFreeStartMs = 1500;
        out.song = {{100, 500, 120.0f}};  // spoken lead-in, then two beats a second
        return true;
    }
    void again() { ready_ = true; }
    bool handsFree = true;
    int turns = 0;
    int silences = 0;
    core::TurnInfo last;

private:
    bool ready_ = false;
};

struct GapRig {
    sim::SimBoard sim{Rig::makeCfg({240, 240, hal::DisplayShape::Round})};
    GapBrain brain;
    core::ToyCore core;
    std::vector<int16_t> child;  // what the child does once the mic opens
    size_t childPos = 0;
    uint64_t micOpenedAt = 0;

    explicit GapRig(core::CoreConfig cfg = {}) : core(sim.board(), cfg, &brain) { core.begin(); }
    void run(uint64_t ms) {
        int16_t buf[128];
        for (uint64_t t = 0; t < ms; t += 5) {
            if (sim.mic.started()) {
                if (!micOpenedAt) micOpenedAt = sim.clock.nowMs();
                int16_t in[80] = {};
                for (int i = 0; i < 80 && childPos < child.size(); ++i) in[i] = child[childPos++];
                sim.mic.feed(in, 80);
            }
            core.tick();
            sim.speaker.drain(buf, 80);
            sim.clock.advance(5);
        }
    }
};

void testHandsFreeSilence() {
    GapRig r;
    r.run(450);
    CHECK(r.core.status().mode == core::Mode::Speaking);
    CHECK(r.core.status().songBeat > 0.4f && r.core.status().songBeat < 0.9f);
    CHECK(!r.sim.mic.started());  // half duplex: never while the toy sings
    r.run(200);                   // the line ends: the mic opens by itself
    CHECK(r.core.status().mode == core::Mode::Listening);
    CHECK(r.core.status().handsFree);
    CHECK(r.core.status().songBeat > 0.8f && r.core.status().songBeat < 1.4f);  // the beat goes on in the gap
    CHECK(r.sim.mic.started());
    const uint64_t opened = r.micOpenedAt;
    // Nobody sings: the brain hears so after handsFreeStartMs, not after 6 s.
    for (int i = 0; i < 400 && r.brain.silences == 0; ++i) r.run(5);
    CHECK(r.brain.silences == 1);
    CHECK(r.brain.turns == 0);
    const uint64_t waited = r.sim.clock.nowMs() - opened;
    CHECK(waited >= 1500 && waited <= 1600);
    CHECK(!r.sim.mic.started());
    CHECK(r.core.status().handsFreeWindows == 1 && r.core.status().handsFreeSilent == 1);
}

void testHandsFreeSinging() {
    GapRig r;
    // The child comes in after 400 ms, sings 900 ms, then stops.
    r.child.assign(16 * 400, 0);
    for (float hz : {294.0f, 330.0f, 262.0f}) {
        const auto n = tone(hz, 300);
        r.child.insert(r.child.end(), n.begin(), n.end());
    }
    r.run(650);
    CHECK(r.core.status().handsFree);
    CHECK(r.core.status().hearLevel < 0.05f);
    r.run(600);
    CHECK(r.core.status().hearLevel > 0.3f);  // the character sees how loud the child is
    r.run(1600);  // 400 ms quiet, sings 900 ms, then 700 ms of quiet ends the turn
    CHECK(r.core.status().hearLevel == 0.0f);
    CHECK(r.brain.turns == 1);
    CHECK(r.brain.silences == 0);
    CHECK(r.brain.last.handsFree);
    CHECK(r.brain.last.sang);
    CHECK(r.brain.last.voiceMs >= 600);
    CHECK(r.core.status().heard == core::VoiceKind::Sang);
    CHECK(r.core.status().mode == core::Mode::Thinking);
    CHECK(!r.core.status().awaitingAnswer);
    CHECK(!r.sim.mic.started());
}

void testHandsFreeSqueezeAndOff() {
    {
        // A squeeze in the window keeps listening; the release ends the turn.
        GapRig r;
        r.run(650);
        CHECK(r.core.status().handsFree);
        r.sim.press(hal::InputKind::SqueezeDown);
        r.run(2500);  // longer than handsFreeStartMs: no "nobody answered" while held
        CHECK(r.brain.silences == 0);
        CHECK(r.core.status().mode == core::Mode::Listening && !r.core.status().handsFree);
        r.sim.press(hal::InputKind::SqueezeUp);
        r.run(20);
        CHECK(r.brain.turns == 1 && !r.brain.last.handsFree);
    }
    {
        // Stop in the window closes the mic at once.
        GapRig r;
        r.run(650);
        r.sim.press(hal::InputKind::StopPressed);
        r.run(20);
        CHECK(!r.sim.mic.started() && !r.core.status().handsFree);
        r.run(3000);
        CHECK(r.brain.silences == 0 && r.brain.turns == 0);
    }
    {
        // A core told not to listen hands-free waits for a squeeze as before.
        core::CoreConfig cfg;
        cfg.handsFree = false;
        GapRig r(cfg);
        r.run(3000);
        CHECK(!r.sim.mic.started());
        CHECK(r.core.status().mode == core::Mode::Idle && r.core.status().awaitingAnswer);
        CHECK(r.brain.silences == 0);
        r.run(4000);  // the reply's 6 s answer wait
        CHECK(r.brain.silences == 1);
    }
    {
        // A reply that does not ask for it: no hands-free window.
        GapRig r;
        r.brain.handsFree = false;
        r.run(3000);
        CHECK(!r.sim.mic.started() && r.core.status().handsFreeWindows == 0);
    }
}

// A brain that answers hello with one song sung together (ADR 0009 step 2):
// 600 ms of talk, then 4 s of the toy's voice on its own track over a soft tune.
class TogetherBrain : public core::BrainLink {
public:
    const char* name() const override { return "together"; }
    void begin() override { ready_ = true; }
    using core::BrainLink::turn;
    void turn(const std::vector<int16_t>&, uint32_t) override {}
    void noAnswer() override {}
    void stopped() override {}
    void together(const core::TogetherReport& r) override {
        report = r;
        ++reports;
    }
    bool poll(core::BrainReply& out) override {
        if (!ready_) return false;
        ready_ = false;
        out.pcm = tone(180.0f, 600, 6000.0f, 0.5f);  // "Let's sing together!"
        const auto tune = tone(165.0f, 4200, 1500.0f);
        out.pcm.insert(out.pcm.end(), tune.begin(), tune.end());
        out.vocal.assign(out.pcm.size(), 0);
        const uint32_t noteMs = 400;
        for (uint32_t k = 0; k < 10; ++k) {
            const uint32_t start = 16 * (700 + k * noteMs), end = start + 16 * noteMs;
            const auto n = tone(k % 2 ? 330.0f : 294.0f, noteMs, 5000.0f);
            for (uint32_t i = 0; i < n.size() && start + i < out.vocal.size(); ++i) out.vocal[start + i] = n[i];
            out.sung.push_back({start, end, k % 4 == 0});
        }
        out.beatMs = noteMs;
        return true;
    }
    core::TogetherReport report;
    int reports = 0;

private:
    bool ready_ = false;
};

struct TogetherRig {
    sim::SimBoard sim{Rig::makeCfg({240, 240, hal::DisplayShape::Round})};
    TogetherBrain brain;
    core::ToyCore core;
    float echo = 0.5f;          // the toy's sound comes back at -6 dB
    bool micWorks = true;       // false: the backend hears nothing while it plays
    uint64_t childFrom = 0, childTo = 0;  // when the child sings (ms since start)
    std::vector<int16_t> delay = std::vector<int16_t>(16 * 40, 0);  // 40 ms echo path
    size_t delayPos = 0;
    double childPhase = 0.0;
    float minGainWhileChild = 1.0f;
    float maxGainNoChild = 0.0f;

    explicit TogetherRig(core::CoreConfig cfg = {}) : core(sim.board(), cfg, &brain) { core.begin(); }
    void run(uint64_t ms) {
        int16_t out[80];
        for (uint64_t t = 0; t < ms; t += 5) {
            const uint64_t now = sim.clock.nowMs();
            const size_t got = sim.speaker.drain(out, 80);
            int16_t in[80];
            for (size_t i = 0; i < 80; ++i) {
                const int16_t played = i < got ? out[i] : 0;
                const int16_t back = delay[delayPos];
                delay[delayPos] = played;
                delayPos = (delayPos + 1) % delay.size();
                float v = back * echo;
                if (now >= childFrom && now < childTo) {
                    childPhase += 2.0 * 3.14159265358979 * 392.0 / 16000.0;
                    v += 16000.0f * static_cast<float>(0.7 * std::sin(childPhase) + 0.2 * std::sin(2 * childPhase));
                }
                in[i] = static_cast<int16_t>(std::clamp(v, -32768.0f, 32767.0f));
            }
            if (sim.mic.started() && micWorks) sim.mic.feed(in, 80);
            core.tick();
            const auto& st = core.status();
            if (st.together && now > 1500) {
                if (now >= childFrom + 400 && now < childTo) minGainWhileChild = std::min(minGainWhileChild, st.voiceGain);
                if (childTo == 0) maxGainNoChild = std::max(maxGainNoChild, st.voiceGain);
            }
            sim.clock.advance(5);
        }
    }
};

void testTogetherOwnEchoNeverDucks() {
    TogetherRig r;
    r.run(300);
    CHECK(r.core.status().together && r.core.status().togetherListening);
    CHECK(r.core.status().mode == core::Mode::Speaking);
    CHECK(r.sim.mic.started());  // listening while it sings
    r.run(6000);
    CHECK(r.brain.reports == 1);
    CHECK(r.brain.report.listened && r.brain.report.finished);
    CHECK(r.brain.report.echoMeasured);
    CHECK(r.brain.report.echoDb > -10.0f && r.brain.report.echoDb < -2.0f);  // about -6 dB
    CHECK(r.brain.report.ducks == 0);  // its own voice coming back is not a child
    CHECK(r.brain.report.childSangMs == 0);
    CHECK(!r.sim.mic.started());
    CHECK(!r.core.status().together && r.core.status().togetherSongs == 1);
}

void testTogetherDucksAndRejoins() {
    TogetherRig r;
    r.childFrom = 1500;  // sings over the toy's notes 1.5 s .. 3.3 s, then stops
    r.childTo = 3300;
    r.run(6500);
    CHECK(r.brain.reports == 1);
    const core::TogetherReport& rep = r.brain.report;
    CHECK(rep.listened);
    CHECK(rep.ducks >= 1);
    CHECK(rep.joins >= 1);
    CHECK(rep.childSangMs >= 1200 && rep.childSangMs <= 2100);
    std::printf("    together: echo %.1f dB, child %u ms, down %u, back in %u, min gain %.2f\n", rep.echoDb, rep.childSangMs,
                rep.ducks, rep.joins, r.minGainWhileChild);
    CHECK(r.minGainWhileChild <= 0.25f);  // turned down while the child sang
    CHECK(r.core.status().voiceGain == 1.0f);
}

void testTogetherFallbacks() {
    {
        // A backend that hears nothing while it plays: the toy sings alone, at full voice.
        TogetherRig r;
        r.micWorks = false;
        r.run(1500);
        CHECK(r.core.status().together && !r.core.status().togetherListening);
        CHECK(!r.sim.mic.started());
        r.run(5000);
        CHECK(r.brain.reports == 1 && !r.brain.report.listened && r.brain.report.finished);
        CHECK(r.brain.report.ducks == 0);
    }
    {
        // Told not to listen: the voice is mixed in at once, the mic stays closed.
        core::CoreConfig cfg;
        cfg.together = false;
        TogetherRig r(cfg);
        r.run(2000);
        CHECK(!r.core.status().together && !r.sim.mic.started());
        CHECK(r.brain.reports == 0);
    }
    {
        // Stop in the middle: the mic closes at once and the brain hears it was cut short.
        TogetherRig r;
        r.run(2000);
        r.sim.press(hal::InputKind::StopPressed);
        r.run(20);
        CHECK(!r.sim.mic.started() && !r.core.status().together);
        CHECK(r.brain.reports == 1 && !r.brain.report.finished);
    }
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

// A calm face is redrawn less often when asked to (it saves the simulator's
// CPU); anything that moves keeps the full rate.
void testCalmFaceIsDrawnLess() {
    core::CoreConfig cfg;
    cfg.character.lively = false;
    Rig full({240, 240, hal::DisplayShape::Round}, cfg);
    cfg.calmFrameIntervalMs = 66;
    Rig calm({240, 240, hal::DisplayShape::Round}, cfg);
    const auto drawn = [](Rig& r, uint64_t ms) {
        const uint64_t before = r.core.status().framesDrawn;
        r.run(ms);
        return r.core.status().framesDrawn - before;
    };
    drawn(full, 900);  // the first mood fades
    drawn(calm, 900);
    // Before the first blink (2.5 s): nothing but a slow glance.
    const uint64_t a = drawn(full, 1500), b = drawn(calm, 1500);
    CHECK(a >= 40);
    CHECK(b >= 18 && b <= 25);
    // A squeeze is on the face at once, and listening is drawn at the full rate.
    calm.press(hal::InputKind::SqueezeDown);
    calm.run(40);
    CHECK(calm.core.status().expression == core::Expression::Listening);
    CHECK(drawn(calm, 1000) >= 26);
}

// A run nobody watches draws one frame in some, and the toy lives the same life.
void testFewerPicturesSameToy() {
    core::CoreConfig cfg;
    Rig all({240, 240, hal::DisplayShape::Round}, cfg);
    cfg.pictureEvery = 6;
    Rig few({240, 240, hal::DisplayShape::Round}, cfg);
    const auto same = [&] {
        const auto &a = all.core.status(), &b = few.core.status();
        return a.mode == b.mode && a.expression == b.expression && a.faceMood == b.faceMood && a.bit == b.bit &&
               a.lookX == b.lookX && a.mouthOpen == b.mouthOpen && a.drives.energy == b.drives.energy;
    };
    const auto run = [&](int ms) {
        for (int t = 0; t < ms; t += 100) {
            all.run(100);
            few.run(100);
            CHECK(same());
        }
    };
    run(3000);
    for (Rig* r : {&all, &few}) r->press(hal::InputKind::SqueezeDown);
    run(800);
    for (Rig* r : {&all, &few}) r->press(hal::InputKind::SqueezeUp);
    run(4000);
    const uint64_t a = all.core.status().framesDrawn, b = few.core.status().framesDrawn;
    CHECK(b >= a / 6 && b <= a / 6 + 1);
}

// Someone else draws the toy: no pictures, but its state goes on.
void testHiddenFaceIsNotDrawn() {
    Rig r({240, 240, hal::DisplayShape::Round}, core::CoreConfig{});
    r.run(500);
    r.core.setFaceShown(false);
    const uint64_t before = r.core.status().framesDrawn;
    r.press(hal::InputKind::SqueezeDown);
    r.run(500);
    CHECK(r.core.status().framesDrawn == before);
    CHECK(r.core.status().expression == core::Expression::Listening);
    r.core.setFaceShown(true);
    r.run(500);
    CHECK(r.core.status().framesDrawn - before >= 13);
}

// The blink starts on time and is drawn at the full rate.
void testCalmFaceStillBlinks() {
    core::CoreConfig cfg;
    cfg.character.lively = false;
    cfg.calmFrameIntervalMs = 200;  // longer than a blink: it would be missed
    Rig r({240, 240, hal::DisplayShape::Round}, cfg);
    r.run(2490);
    const uint64_t before = r.core.status().framesDrawn;
    r.run(150);
    CHECK(r.core.status().framesDrawn - before >= 4);
}

// The last reply's word stays on the panel and does not move; candles flicker.
void testCalmFaceUnderAScene() {
    const auto drawn = [](core::SceneKind scene) {
        sim::SimBoard sim(Rig::makeCfg({240, 240, hal::DisplayShape::Round}));
        MoodBrain brain(core::Mood::Neutral, scene);
        core::CoreConfig cfg;
        cfg.character.lively = false;
        cfg.calmFrameIntervalMs = 66;
        core::ToyCore core(sim.board(), cfg, &brain);
        int16_t buf[128];
        const auto run = [&](int ms) {
            for (int t = 0; t < ms; t += 5) {
                core.tick();
                sim.speaker.drain(buf, 80);
                sim.clock.advance(5);
            }
        };
        run(7000);  // said, and its mood gone
        CHECK(core.status().mode == core::Mode::Idle);
        CHECK(core.status().scene.kind == scene);
        const uint64_t before = core.status().framesDrawn;
        run(5000);
        return core.status().framesDrawn - before;
    };
    CHECK(drawn(core::SceneKind::Caption) < 95);
    CHECK(drawn(core::SceneKind::Number) > 135);
}

int main() {
    struct {
        const char* name;
        void (*fn)();
    } tests[] = {
        {"turn is captured and played back", testTurnIsCapturedAndPlayedBack},
        {"a calm face is drawn less", testCalmFaceIsDrawnLess},
        {"a hidden face is not drawn", testHiddenFaceIsNotDrawn},
        {"a calm face still blinks", testCalmFaceStillBlinks},
        {"fewer pictures, the same toy", testFewerPicturesSameToy},
        {"a calm face under a scene", testCalmFaceUnderAScene},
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
        {"a tap giggles", testTapGiggles},
        {"many taps or a shake make it dizzy", testManyTapsMakeItDizzy},
        {"a silent long press shows the status page", testLongPressShowsStatus},
        {"idle life: bits, boredom, calm", testIdleLife},
        {"character drives and looks", testCharacterDrives},
        {"giggle sound", testGiggleSound},
        {"voice detector: sung, spoken, silent", testVoiceDetector},
        {"hands-free gap: nobody sings", testHandsFreeSilence},
        {"hands-free gap: the child sings", testHandsFreeSinging},
        {"hands-free gap: squeeze, stop, off", testHandsFreeSqueezeAndOff},
        {"together: its own echo never ducks it", testTogetherOwnEchoNeverDucks},
        {"together: ducks for the child, rejoins after", testTogetherDucksAndRejoins},
        {"together: no mic, off, stop", testTogetherFallbacks},
    };
    for (const auto& t : tests) {
        const int before = failures;
        t.fn();
        std::printf("%s %s\n", failures == before ? "ok  " : "FAIL", t.name);
    }
    std::printf("%d failure(s)\n", failures);
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
