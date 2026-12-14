#include <cstdio>
#include <ctime>
#include <sstream>

#include "sim_app.hpp"

namespace toy::sim {

std::string statusLine(App& app, bool withEar) {
    const auto& s = app.core.status();
    const auto p = app.sim.power.status();
    std::ostringstream o;
    o << "mode=" << core::toString(s.mode) << " eyes=" << core::toString(s.expression)
      << " muted=" << (s.muted ? 1 : 0) << " shutter=" << (s.shutterClosed ? "closed" : "open")
      << " ear=";
    if (withEar) o << static_cast<int>(app.sim.motor.degrees() + 0.5f);
    o << (app.sim.motor.enabled() ? "" : "(off)")
      << " battery=" << static_cast<int>(p.batteryPercent) << " temp=" << p.temperatureC
      << " turns=" << s.turns;
    return o.str();
}

std::string profileLine(App& app) {
    if (!app.scenario) return "brain=parrot";
    const auto& p = app.scenario->profile();
    std::ostringstream o;
    o << "brain=intro step=" << brain::toString(app.scenario->step()) << " lang=" << brain::toString(p.lang)
      << " child=\"" << p.childName << "\" toy=\"" << p.toyName << "\" age=" << p.age << " colour=" << p.colourId
      << " animal=\"" << p.animal << "\" memories=" << p.memories.size() << " replies=" << app.core.status().replies
      << " scene=" << core::toString(app.core.status().scene.kind);
    return o.str();
}

std::string memoryReport(const brain::ChildProfile& p) {
    std::ostringstream o;
    auto field = [&o](const char* k, const std::string& v) { o << "  " << k << (v.empty() ? "-" : v) << "\n"; };
    o << "What the toy knows\n";
    field("child:        ", p.childName);
    field("toy's name:   ", p.toyName);
    field("age:          ", p.age ? std::to_string(p.age) : "");
    field("colour:       ", p.colourId);
    field("animal:       ", p.animal);
    field("language:     ", brain::toString(p.lang));
    field("introduced:   ", p.introduced ? "yes" : "no");
    size_t concerns = 0;
    for (const auto& m : p.memories) concerns += m.topic == "concern";
    o << "Remembered (" << p.memories.size() - concerns << ")\n";
    for (const auto& m : p.memories)
        if (m.topic != "concern") o << "  " << (m.day.empty() ? "?" : m.day) << "  " << m.topic << ": " << m.text << "\n";
    if (concerns) {
        o << "For a grown-up (" << concerns << ")\n";
        for (const auto& m : p.memories)
            if (m.topic == "concern") o << "  " << (m.day.empty() ? "?" : m.day) << "  \"" << m.text << "\"\n";
    }
    return o.str();
}

std::string todayString() {
    const std::time_t t = std::time(nullptr);
    std::tm tm{};
#if defined(_WIN32)
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char buf[16];
    std::strftime(buf, sizeof buf, "%Y-%m-%d", &tm);
    return buf;
}

void logSpeech(App& app, const char* who, const std::string& text) {
    std::printf("%6llu ms  %-5s %s\n", static_cast<unsigned long long>(app.sim.clock.nowMs()), who, text.c_str());
    std::fflush(stdout);
}

int runHeadless(App& app) {
    constexpr uint64_t kStepMs = 5;
    const Options& o = app.opt;
    // Without --duration: run to the script's end, let the toy finish talking,
    // then one more second (at most 10 virtual minutes).
    const bool untilQuiet = o.durationMs == 0;
    uint64_t end = untilQuiet ? 600000 : o.durationMs;
    uint64_t quietSince = 0;

    std::string last;
    std::vector<int16_t> out(app.opt.sampleRate * kStepMs / 1000 + 1);
    int errors = 0;
    bool running = true;
    while (running && app.sim.clock.nowMs() <= end) {
        const uint64_t now = app.sim.clock.nowMs();
        const core::Mode mode = app.core.status().mode;
        const bool idle = mode == core::Mode::Idle;
        if (untilQuiet) {
            const bool quiet = app.script.finished() && mode != core::Mode::Speaking && mode != core::Mode::Thinking &&
                               mode != core::Mode::Listening && now >= app.script.lastMs();
            if (!quiet) quietSince = 0;
            else if (quietSince == 0) quietSince = now;
            if (quiet && now - quietSince >= 1000) break;
        }
        for (const auto& ev : app.script.due(now, idle)) {
            std::string err;
            if (!applyCommand(app.sim, ev.command, ev.arg, err)) running = false;
            if (!err.empty()) {
                std::fprintf(stderr, "toy-sim: %llu ms: %s\n", static_cast<unsigned long long>(ev.atMs), err.c_str());
                ++errors;
            }
        }
        app.micSource.pump(app.sim.mic, now);
        app.core.tick();
        // The amplifier consumes samples in real time.
        const size_t n = app.sim.speaker.drain(out.data(), app.opt.sampleRate * kStepMs / 1000);
        app.speakerWav.write(out.data(), n);

        if (o.printStatus) {
            std::string key = statusLine(app, false);
            if (key != last) {
                std::printf("%6llu ms  %s\n", static_cast<unsigned long long>(now), statusLine(app).c_str());
                last = key;
            }
        }
        app.sim.clock.advance(kStepMs);
    }

    if (!o.screenshot.empty()) {
        if (!writePng(o.screenshot, app.sim.eyes.frame(), app.sim.eyes.frameWidth(), app.sim.eyes.frameHeight(),
                      app.sim.eyes.info().shape, app.sim.eyes.brightness())) {
            std::fprintf(stderr, "toy-sim: cannot write %s\n", o.screenshot.c_str());
            ++errors;
        }
    }
    const auto& s = app.core.status();
    std::printf("summary %s frames=%llu speaker_samples=%llu display=%dx%d %s\n", statusLine(app).c_str(),
                static_cast<unsigned long long>(app.sim.eyes.frames()),
                static_cast<unsigned long long>(app.sim.speaker.samplesPlayed()), app.sim.eyes.frameWidth(),
                app.sim.eyes.frameHeight(), profileLine(app).c_str());
    (void)s;
    return errors == 0 ? 0 : 1;
}

}  // namespace toy::sim
