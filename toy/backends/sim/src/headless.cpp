#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <ctime>
#include <cstring>
#include <sstream>

#include "sim_app.hpp"
#include "sim_perf.hpp"
#include "sim_page.hpp"
#include "toy/bridge/diagnostics.hpp"
#include "toy/brain/json.hpp"
#include "toy/link/device_protocol.hpp"

namespace toy::sim {

void setOpenTalk(App& app, bool on) {
    app.openTalk = on && app.canOpenTalk && app.link;
    if (app.link) app.link->setOpenTalk(app.openTalk);
    app.core.setDuplex(app.openTalk);
    if (app.scenario) app.scenario->setHandsFreeTalk(app.openTalk);  // no "squeeze my paw"
}

std::string statusLine(App& app, bool withEar) {
    const auto& s = app.core.status();
    const auto p = app.sim.power.status();
    std::ostringstream o;
    o << "mode=" << core::toString(s.mode) << " eyes=" << core::toString(s.expression)
      << " mood=" << core::toString(s.mood)
      << " muted=" << (s.muted ? 1 : 0) << " shutter=" << (s.shutterClosed ? "closed" : "open")
      << " ear=";
    if (withEar) o << static_cast<int>(app.sim.motor.degrees() + 0.5f);
    o << (app.sim.motor.enabled() ? "" : "(off)")
      << " battery=" << static_cast<int>(p.batteryPercent) << " temp=" << p.temperatureC
      << " turns=" << s.turns << " face=" << core::toString(s.face) << " panel=" << core::toString(s.panel)
      << " bit=" << core::toString(s.bit) << " energy=" << static_cast<int>(s.drives.energy * 100.0f + 0.5f);
    return o.str();
}

std::string profileLine(App& app) {
    if (!app.scenario) return "brain=parrot";
    const auto& p = app.scenario->profile();
    std::ostringstream o;
    o << "brain=intro step=" << brain::toString(app.scenario->step()) << " lang=" << brain::toString(p.lang)
      << " child=\"" << p.childName << "\" toy=\"" << p.toyName << "\" age=" << p.age << " colour=" << p.colourId
      << " animal=\"" << p.animal << "\" memories=" << p.memories.size() << " replies=" << app.core.status().replies
      << " scene=" << core::toString(app.core.status().scene.kind) << " band=" << brain::toString(app.scenario->band())
      << " marks=" << (app.feedback ? app.feedback->notes().size() : 0);
    return o.str();
}

std::string memoryNote(const brain::Memory& m) {
    if (m.past) return "  [no longer true]";
    if (m.world != brain::World::Real) return std::string("  [") + brain::toString(m.world) + "]";
    return m.kept ? "  [kept by a grown-up]" : "";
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
    for (const auto& f : brain::aboutFields()) {
        std::string v;
        for (const auto& a : p.about)
            if (a.id == f.id) v += (v.empty() ? "" : ", ") + a.text + (a.kept ? " (set by a grown-up)" : "");
        if (!v.empty()) o << "  " << f.what << ": " << v << "\n";
    }
    for (const auto& g : p.games) o << "  played " << g.id << ": " << g.times << ", last on " << (g.day.empty() ? "?" : g.day) << "\n";
    size_t concerns = 0;
    for (const auto& m : p.memories) concerns += m.topic == "concern";
    o << "Remembered (" << p.memories.size() - concerns << ")\n";
    for (const auto& m : p.memories)
        if (m.topic != "concern")
            o << "  " << (m.day.empty() ? "?" : m.day) << "  " << m.topic << ": " << m.text << memoryNote(m) << "\n";
    if (concerns) {
        o << "For a grown-up (" << concerns << ")\n";
        for (const auto& m : p.memories)
            if (m.topic == "concern") o << "  " << (m.day.empty() ? "?" : m.day) << "  \"" << m.text << "\"\n";
    }
    return o.str();
}

std::string feedbackReport(const brain::FeedbackBook& book) {
    std::ostringstream o;
    o << "Marked by a grown-up (" << book.notes().size() << ")\n";
    for (auto it = book.notes().rbegin(); it != book.notes().rend(); ++it) {
        const auto& n = *it;
        o << "  " << (n.day.empty() ? "?" : n.day) << "  " << brain::describe(n.reason)
          << (n.child.empty() ? " (family)" : " (" + n.child + ")") << (n.active ? "" : " [off]") << "  band "
          << (n.band.empty() ? "?" : n.band) << "  " << n.source << "\n";
        o << "      said: \"" << n.line << "\"\n";
        if (!n.note.empty()) o << "      note: " << n.note << "\n";
        if (!n.better.empty()) o << "      better: \"" << n.better << "\"\n";
    }
    return o.str();
}

const char* simBuildSha() {
#ifdef TOY_SIM_GIT_SHA
    return TOY_SIM_GIT_SHA;
#else
    return "";
#endif
}

void saveFeedback(App& app) {
    if (app.feedback && app.feedbackStore) app.feedbackStore->save(app.feedback->serialize());
}

namespace {
// Fills in what every row of the D1 comments table carries besides the
// grown-up's words: the context the daily analysis reads (the same fields a web
// reviewer's has, where the native simulator knows them). head: more fields of
// the state, about: what it is about (both without braces).
void addContext(App& app, CloudMark& m, uint32_t saidId, const std::string& head, const std::string& about,
                const std::string& page) {
    namespace json = brain::json;
#ifdef TOY_SIM_GIT_SHA
    m.build = TOY_SIM_GIT_SHA;
#endif
    const bool latest = saidId && app.link && app.link->lastSaidId() == saidId;
    auto flag = [](bool v) { return std::string(v ? "true" : "false"); };
    const Options& o = app.opt;
    char level[16];
    std::snprintf(level, sizeof level, "%.3f", static_cast<double>(app.micLevel));
    const std::string settings =
        "{\"voice\":" + json::quote(app.voice ? app.voice->name() : "none") +
        ",\"pitch\":" + std::to_string(app.voices ? app.voices->pitch() : 0) +
        ",\"stt\":" + json::quote(o.stt) + ",\"mic\":" + std::to_string(static_cast<int>(o.mic)) +
        ",\"handsFree\":" + flag(o.handsFree) + ",\"openTalk\":" + flag(app.openTalk) + ",\"calm\":" + flag(o.calm) +
        ",\"llm\":" + json::quote(o.llm) + ",\"llmOrder\":" + json::quote(o.llmOrder) +
        ",\"llmLocal\":" + json::quote(o.llmLocal) + ",\"sampleRate\":" + std::to_string(o.sampleRate) +
        ",\"laptopSpeaker\":" + flag(o.deviceLaptopSpeaker) + "}";
    const std::string health =
        "{\"llm\":" + (app.chain ? app.chain->healthJson() : std::string("{\"state\":\"none\",\"providers\":[]}")) +
        ",\"llmSwitchedOn\":" + flag(app.llm && app.llmOn) +
        ",\"hearing\":{\"engine\":" + json::quote(app.hearing ? app.hearing : "") + ",\"micOpen\":" + flag(app.micOpen) +
        ",\"level\":" + level + "},\"speaker\":{\"open\":" + flag(app.speakerOpen) + "},\"device\":" +
        flag(app.deviceActive()) + ",\"cloud\":" + json::quote(app.cloudMarks ? app.cloudMarks->status() : "off") +
        ",\"toy\":" + bridge::coreJson(app.core.status(), app.sim.power.status(), app.sim.eyes.info()) + "}";
    m.state = "{\"origin\":\"toy-sim (native)\",\"os\":" + json::quote(link::hostOs()) + head +
              ",\"hearing\":" + json::quote(app.hearing ? app.hearing : "") +
              ",\"llm\":" + flag(app.llm && app.llmOn) + ",\"device\":" + flag(app.deviceActive()) +
              ",\"status\":" + json::quote(statusLine(app, false)) + ",\"settings\":" + settings +
              (app.scenario ? ",\"profile\":" + bridge::profileJson(app.scenario->profile(),
                                                                     brain::toString(app.scenario->band()))
                            : "") +
              ",\"health\":" + health + (app.link ? ",\"turns\":" + app.link->turnsJson() : "") +
              (page.empty() ? "" : ",\"page\":" + page) + ",\"about\":{\"line\":" + std::to_string(saidId) + about +
              ",\"latest\":" + flag(latest) + "}}";
    if (app.trail) m.log = app.trail->json(saidId);
    if (app.chain) m.llm = app.chain->traceJson();
}

// A picture the page took: a JPEG data URL small enough for the table, else "".
std::string picture(const std::string& url) {
    static const std::string head = "data:image/jpeg;base64,";
    if (url.size() > 300 * 1024 || url.compare(0, head.size(), head) != 0) return "";
    const bool clean = std::all_of(url.begin() + static_cast<std::ptrdiff_t>(head.size()), url.end(), [](char c) {
        return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '+' || c == '/' || c == '=';
    });
    return clean ? url : "";
}

void addPictures(CloudMark& m, const MarkRequest& r) {
    m.shotThen = picture(r.shotThen);
    m.shotNow = picture(r.shotNow);
    m.shotWindow = picture(r.shotWindow);
}

CloudMark cloudMarkFor(App& app, const brain::FeedbackNote& note, const MarkRequest& r) {
    namespace json = brain::json;
    CloudMark m;
    m.category = brain::toString(note.reason);
    m.text = note.note;
    m.better = note.better;
    m.line = note.line;
    m.source = note.source;
    addPictures(m, r);
    addContext(app, m, r.saidId,
               ",\"markedOn\":" + json::quote(note.day) + ",\"child\":" + json::quote(note.child) + ",\"scope\":" +
                   json::quote(note.child.empty() ? "family" : "child") + ",\"lang\":" +
                   json::quote(brain::toString(note.lang)) + ",\"band\":" + json::quote(note.band),
               ",\"band\":" + json::quote(note.band) + ",\"source\":" + json::quote(note.source), r.page);
    return m;
}
}  // namespace

bool sendComment(App& app, const std::string& kind, const MarkRequest& r, std::string& message) {
    namespace json = brain::json;
    if (!app.cloudMarks) {
        message = "this toy-sim does not send comments (--cloud-marks off)";
        return false;
    }
    if (r.note.empty() && kind != "mark") {
        message = "the comment is empty";
        return false;
    }
    CloudMark m;
    m.kind = kind;
    m.category = r.category;
    m.text = r.note;
    m.better = r.better;
    m.line = r.line;
    m.source = r.source;
    addPictures(m, r);
    addContext(app, m, r.saidId,
               app.scenario ? std::string(",\"lang\":") + json::quote(brain::toString(app.scenario->lang())) + ",\"band\":" +
                                  json::quote(brain::toString(app.scenario->band()))
                            : "",
               ",\"kind\":" + json::quote(kind) + ",\"source\":" + json::quote(r.source), r.page);
    app.cloudMarks->submit(std::move(m));
    message = "saved; it goes to the feedback database";
    return true;
}

bool markSaid(App& app, uint32_t id, const std::string& spec, std::string& message) {
    if (!app.feedback || !app.link || !app.scenario) {
        message = "no brain to mark";
        return false;
    }
    std::string parts[3];
    size_t at = 0;
    for (int i = 0; i < 3; ++i) {
        const size_t bar = i < 2 ? spec.find('|', at) : std::string::npos;
        parts[i] = spec.substr(at, bar == std::string::npos ? std::string::npos : bar - at);
        while (!parts[i].empty() && parts[i].front() == ' ') parts[i].erase(0, 1);
        while (!parts[i].empty() && parts[i].back() == ' ') parts[i].pop_back();
        if (bar == std::string::npos) break;
        at = bar + 1;
    }
    MarkRequest r;
    r.saidId = id;
    r.category = parts[0];
    r.note = parts[1];
    r.better = parts[2];
    return markLine(app, r, message);
}

bool markLine(App& app, const MarkRequest& r, std::string& message) {
    if (!app.feedback || !app.link || !app.scenario) {
        message = "no brain to mark";
        return false;
    }
    brain::MarkReason reason;
    if (!brain::parseMarkReason(r.category, reason)) {
        message = "unknown reason \"" + r.category +
                  "\" (too_hard, too_easy, scary, rude, not_funny, wrong_for_age, wrong_fact, other)";
        return false;
    }
    // The line's own child and band, as when it was said (the web page does the same).
    const bridge::SaidRecord* rec = r.saidId ? app.link->said(r.saidId) : nullptr;
    if (!rec) {
        message = r.saidId ? "that line is too old to mark" : "the toy has not said anything yet";
        return false;
    }
    const auto note = app.feedback->mark(rec->said, reason, rec->child, r.note, r.better, rec->band, todayString());
    if (!note) {
        message = "the toy has not said anything yet";
        return false;
    }
    saveFeedback(app);
    if (app.conversation) app.conversation->setMark(r.saidId, reason);
    if (app.cloudMarks) app.cloudMarks->submit(cloudMarkFor(app, *note, r));
    message = std::string("marked ") + brain::describe(reason) +
              (note->child.empty() ? " for the family" : " for " + note->child) + ": \"" + note->line + "\" [" +
              note->source + "]";
    return true;
}

bool markLast(App& app, const std::string& spec, std::string& message) {
    return markSaid(app, app.link ? app.link->lastSaidId() : 0, spec, message);
}

std::string stateLine(const std::string& file, const std::string& now) {
    bridge::ToyState s;
    std::string problem;
    brain::json::Value v;
    if (!bridge::readState(file, s, problem)) return problem;
    brain::json::parse(bridge::describeState(s, now), v);
    const auto n = [&v](const char* k) { return std::to_string(static_cast<long>(v[k].num())); };
    return v.getString("child", "?") + " and " + v.getString("toy", "?") + ", " + n("facts") + " facts, " + n("about") + " answers about the child, " +
           n("games") + " games played, " + n("marks") + " marks";
}

std::string todayString() { return localTimeString().substr(0, 10); }

std::string localTimeString() {
    const std::time_t t = std::time(nullptr);
    std::tm tm{};
#if defined(_WIN32)
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char buf[24];
    std::strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M", &tm);
    return buf;
}

void logSpeech(App& app, const char* who, const std::string& text) {
    if (app.conversation) {
        const bool toy = std::strcmp(who, "toy") == 0;
        const bridge::SaidRecord* rec = toy && app.link && !app.link->saidHistory().empty()
                                            ? &app.link->saidHistory().back()
                                            : nullptr;
        app.conversation->add(who, text, rec ? rec->said.source : "", rec ? rec->id : 0);
        if (app.trail) app.trail->add(who, text, rec ? rec->said.source : "", rec ? rec->id : 0);
        if (app.pageLog) app.pageLog->add(who, text, rec ? rec->said.source : "", rec ? rec->id : 0);
        if (rec) app.conversation->trim(app.link->saidHistory().front().id);
    }
    std::printf("%6llu ms  %-5s %s\n", static_cast<unsigned long long>(app.sim.clock.nowMs()), who, text.c_str());
    std::fflush(stdout);
}

int runHeadless(App& app) {
    constexpr uint64_t kStepMs = 5;
    const Options& o = app.opt;
    app.micSource.setEcho(o.echoDb);
    // Headless takes the PC's copy at once (into the speaker WAV): a player that never lags.
    if (app.device) app.device->setPcPlayer(true);
    // Without --duration: run to the script's end, let the toy finish talking,
    // then one more second (at most 10 virtual minutes).
    // Device mode runs until --duration (or forever): the device drives it.
    const bool untilQuiet = o.durationMs == 0 && !app.device;
    uint64_t end = o.durationMs == 0 ? 600000 : o.durationMs;
    if (app.device && o.durationMs == 0) end = UINT64_MAX;
    uint64_t quietSince = 0;

    std::string last;
    std::vector<int16_t> out(app.opt.sampleRate * kStepMs / 1000 + 1);
    uint64_t modelAtMs = 0;  // --laptop-speaker link model: played up to here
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
        for (const auto& ev : app.script.due(now, idle, mode == core::Mode::Speaking, mode == core::Mode::Listening && !app.core.status().lineCut)) {
            std::string err;
            if (ev.command == "mark") {
                std::string msg;
                if (markLast(app, ev.arg, msg))
                    std::printf("%6llu ms  mark  %s\n", static_cast<unsigned long long>(now), msg.c_str());
                else err = msg;
            } else if (ev.command == "mark_line") {
                // "<n> <reason>[|…]": the toy's line n before the last.
                std::string msg;
                const size_t sp = ev.arg.find(' ');
                const uint32_t back = static_cast<uint32_t>(std::strtoul(ev.arg.c_str(), nullptr, 10));
                const uint32_t last = app.link ? app.link->lastSaidId() : 0;
                const uint32_t id = last > back ? last - back : 0;
                if (!id && last) err = "that line is too old to mark";  // before the run's first line
                else if (markSaid(app, id, sp == std::string::npos ? "" : ev.arg.substr(sp + 1), msg))
                    std::printf("%6llu ms  mark  %s\n", static_cast<unsigned long long>(now), msg.c_str());
                else err = msg;
            } else if (ev.command == "band") {
                if (!app.scenario || !app.scenario->setBandOverride(ev.arg == "auto" ? "" : ev.arg))
                    err = "bad band " + ev.arg;
            } else if (ev.command == "face") {
                core::FaceStyle fs;
                if (core::parseFaceStyle(ev.arg, fs)) app.core.setFaceStyle(fs);
                else err = "bad face " + ev.arg;
            } else if (ev.command == "panel") {
                core::FacePanel fp;
                if (core::parseFacePanel(ev.arg, fp)) app.core.showPanel(fp);
                else err = "bad panel " + ev.arg;
            } else if (ev.command == "voice") {
                // The child makes a sound for that many ms, over the toy or not (ADR 0011).
                app.micSource.say(MicSource::syllables(static_cast<uint32_t>(std::atoi(ev.arg.c_str())), o.sampleRate));
            } else if (ev.command == "voice_wav") {
                std::vector<int16_t> voice;
                if (readWav(ev.arg, o.sampleRate, voice, err)) app.micSource.say(std::move(voice));
            } else if (ev.command == "text") {
                app.core.showText(ev.arg);
            } else if (!applyCommand(app.sim, ev.command, ev.arg, err)) {
                running = false;
            }
            if (!err.empty()) {
                std::fprintf(stderr, "toy-sim: %llu ms: %s\n", static_cast<unsigned long long>(ev.atMs), err.c_str());
                ++errors;
            }
        }
        if (!app.deviceActive()) app.micSource.pump(app.sim.mic, now);
        app.core.setTalkAhead(app.farSpeaker() ? 480 : 120);
        app.core.tick();
        if (app.device) app.device->tick();
        // The amplifier consumes samples in real time (the device's does, when one is attached).
        if (app.deviceActive() && app.device->laptopSpeaker()) {
            // --laptop-speaker: what the device has played by now, as the PC would play it.
            // Take all that is due: a slow loop turn must not fall behind the device.
            size_t n;
            while ((n = app.device->takeLaptopAudio(out.data(), out.size())) > 0) app.speakerWav.write(out.data(), n);
        } else if (!app.deviceActive()) {
            if (app.device && app.device->simulatedLink()) {
                // --laptop-speaker with no device linked: the link model's speaker
                // plays in real time, however long this loop turn took.
                if (!modelAtMs) modelAtMs = now;
                size_t due = static_cast<size_t>((now - modelAtMs) * app.opt.sampleRate / 1000);
                modelAtMs = now;
                while (due > 0) {
                    const size_t n = app.device->playLaptop(out.data(), std::min(due, out.size()));
                    app.speakerWav.write(out.data(), n);
                    if (n == 0) break;
                    due -= n;
                }
            } else {
                const size_t n = app.sim.speaker.drain(out.data(), app.opt.sampleRate * kStepMs / 1000);
                app.speakerWav.write(out.data(), n);
                app.micSource.played(out.data(), n);
            }
        }

        if (o.printStatus) {
            std::string key = statusLine(app, false);
            if (key != last) {
                std::printf("%6llu ms  %s\n", static_cast<unsigned long long>(now), statusLine(app).c_str());
                last = key;
            }
        }
        if (app.perf) app.perf->tick();
        if (app.sim.clock.isVirtual()) app.sim.clock.advance(kStepMs);
        else std::this_thread::sleep_for(std::chrono::milliseconds(kStepMs));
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
    if (app.device)
        std::printf("device_summary %s mic_samples=%llu speaker_samples_sent=%llu connections=%u laptop_samples=%llu\n",
                    app.device->summary().c_str(), static_cast<unsigned long long>(app.device->micSamples()),
                    static_cast<unsigned long long>(app.device->speakerSamples()), app.device->stats().connections,
                    static_cast<unsigned long long>(app.device->laptopSamples()));
    return errors == 0 ? 0 : 1;
}

}  // namespace toy::sim
