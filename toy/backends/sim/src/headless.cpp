#include <cstdio>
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

int runHeadless(App& app) {
    constexpr uint64_t kStepMs = 5;
    const Options& o = app.opt;
    uint64_t end = o.durationMs;
    if (end == 0) end = app.script.lastMs() + 1000;

    std::string last;
    std::vector<int16_t> out(app.opt.sampleRate * kStepMs / 1000 + 1);
    int errors = 0;
    bool running = true;
    while (running && app.sim.clock.nowMs() <= end) {
        const uint64_t now = app.sim.clock.nowMs();
        for (const auto& ev : app.script.due(now)) {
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
    std::printf("summary %s frames=%llu speaker_samples=%llu display=%dx%d\n", statusLine(app).c_str(),
                static_cast<unsigned long long>(app.sim.eyes.frames()),
                static_cast<unsigned long long>(app.sim.speaker.samplesPlayed()), app.sim.eyes.frameWidth(),
                app.sim.eyes.frameHeight());
    (void)s;
    return errors == 0 ? 0 : 1;
}

}  // namespace toy::sim
