// toy-fake-device: pretends to be the ESP32 front device, so toy-sim's device
// mode can be tried and tested without hardware.
//
//   toy-sim --device                       (window or --headless)
//   toy-fake-device --tone 300 --hold 1500 --turns 2 --out reply.wav
//
// It finds toy-sim by UDP discovery (or --host), says hello, and for each
// turn squeezes, streams a tone or a WAV file as its microphone, lets go,
// plays the reply in real time (speaker_status reports included) and writes
// what it heard to --out.
#include <chrono>
#include <cstdarg>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

#include "sim_support.hpp"
#include "toy/link/device_server.hpp"
#include "toy/link/fake_device.hpp"

using namespace toy;
using link::FakeDevice;
using link::steadyMs;

namespace {

struct Args {
    std::string host;
    uint16_t port = link::kDefaultPort;
    std::string token;
    std::string device = "fake-device";
    std::string wav;
    double toneHz = 300;
    uint32_t holdMs = 1500;
    int turns = 1;
    std::string out;
    uint32_t waitMs = 20000;        // for each reply
    uint32_t connectMs = 10000;     // keep trying to connect this long
    uint32_t stopAfterMs = 0;       // press stop this long into a reply (0 = never)
    int width = 240, height = 240;
    std::string shape = "round";
    bool quiet = false;
};

void usage() {
    std::printf(
        "Usage: toy-fake-device [options]\n"
        "  --host H           toy-sim's address (default: find it by UDP discovery)\n"
        "  --port N           its port (default 8765)\n"
        "  --token T          pairing token, if toy-sim asks for one\n"
        "  --name NAME        device name in hello (default fake-device)\n"
        "  --display WxH      panel size in hello (default 240x240)\n"
        "  --rect             rectangular panel (default round)\n"
        "  --wav FILE         microphone audio: a 16 kHz mono WAV\n"
        "  --tone HZ          microphone audio: a tone (default 300 Hz)\n"
        "  --hold MS          squeeze length per turn (default 1500)\n"
        "  --turns N          turns to take (default 1)\n"
        "  --out FILE.wav     write the toy's replies here\n"
        "  --wait MS          wait this long for each reply (default 20000)\n"
        "  --connect-wait MS  keep trying to connect this long (default 10000)\n"
        "  --stop-after MS    press stop this long into each reply\n"
        "  --quiet            print only the summary\n");
}

bool parse(int argc, char** argv, Args& a) {
    for (int i = 1; i < argc; ++i) {
        const std::string k = argv[i];
        auto val = [&](std::string& v) {
            if (i + 1 >= argc) return false;
            v = argv[++i];
            return true;
        };
        std::string v;
        if (k == "-h" || k == "--help") {
            usage();
            return false;
        } else if (k == "--quiet") {
            a.quiet = true;
        } else if (k == "--rect") {
            a.shape = "rect";
        } else if (!val(v)) {
            std::fprintf(stderr, "toy-fake-device: %s needs a value\n", k.c_str());
            return false;
        } else if (k == "--host") a.host = v;
        else if (k == "--port") a.port = static_cast<uint16_t>(std::atoi(v.c_str()));
        else if (k == "--token") a.token = v;
        else if (k == "--name") a.device = v;
        else if (k == "--wav") a.wav = v;
        else if (k == "--tone") a.toneHz = std::atof(v.c_str());
        else if (k == "--hold") a.holdMs = static_cast<uint32_t>(std::atoi(v.c_str()));
        else if (k == "--turns") a.turns = std::atoi(v.c_str());
        else if (k == "--out") a.out = v;
        else if (k == "--wait") a.waitMs = static_cast<uint32_t>(std::atoi(v.c_str()));
        else if (k == "--connect-wait") a.connectMs = static_cast<uint32_t>(std::atoi(v.c_str()));
        else if (k == "--stop-after") a.stopAfterMs = static_cast<uint32_t>(std::atoi(v.c_str()));
        else if (k == "--display") {
            if (std::sscanf(v.c_str(), "%dx%d", &a.width, &a.height) != 2) return false;
        } else {
            std::fprintf(stderr, "toy-fake-device: unknown option %s\n", k.c_str());
            return false;
        }
    }
    return true;
}

bool gQuiet = false;

#if defined(__GNUC__)
__attribute__((format(printf, 1, 2)))
#endif
void say(const char* fmt, ...) {
    if (gQuiet) return;
    std::printf("%7.2f s  ", static_cast<double>(steadyMs() % 1000000) / 1000.0);
    va_list ap;
    va_start(ap, fmt);
    std::vprintf(fmt, ap);
    va_end(ap);
    std::printf("\n");
    std::fflush(stdout);
}

void sleepMs(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

// Models the device's speaker: frames arrive, play out in real time.
struct Playback {
    bool open = false;
    uint64_t startMs = 0;
    uint64_t received = 0;  // samples in this stream
    uint64_t total = 0;     // all streams
    bool gotLast = false;
    uint64_t lastReportMs = 0;
    int streams = 0;
    uint64_t played(uint64_t now) const {
        const uint64_t e = now > startMs + 60 ? (now - startMs - 60) * 16 : 0;
        return std::min(e, received);
    }
    bool drained(uint64_t now) const { return !open || (gotLast && played(now) >= received); }
};

}  // namespace

int main(int argc, char** argv) {
    Args a;
    if (!parse(argc, argv, a)) return 2;
    gQuiet = a.quiet;

    std::vector<int16_t> mic;
    if (!a.wav.empty()) {
        std::string err;
        if (!sim::readWav(a.wav, link::kSampleRate, mic, err)) {
            std::fprintf(stderr, "toy-fake-device: %s\n", err.c_str());
            return 2;
        }
    }
    sim::WavWriter outWav;
    if (!a.out.empty() && !outWav.open(a.out, link::kSampleRate)) {
        std::fprintf(stderr, "toy-fake-device: cannot write %s\n", a.out.c_str());
        return 2;
    }

    if (a.host.empty()) {
        link::Discovered d;
        say("looking for toy-sim (UDP %u) ...", link::kDiscoveryPort);
        if (!link::discover(d, 5000, link::kDiscoveryPort, "127.0.0.1")) {
            std::fprintf(stderr, "toy-fake-device: no toy-sim answered; is it running with --device? (or give --host)\n");
            return 3;
        }
        a.host = d.host;
        a.port = d.port;
        say("found \"%s\" at %s:%u", d.name.c_str(), d.host.c_str(), d.port);
    }

    FakeDevice dev;
    link::DeviceHello hello;
    hello.device = a.device;
    hello.fw = "fake-0.1";
    hello.token = a.token;
    hello.width = a.width;
    hello.height = a.height;
    hello.shape = a.shape;
    hello.caps = {"speaker", "motor:ear"};
    std::string err;
    const uint64_t connectEnd = steadyMs() + a.connectMs;
    while (!dev.connect(a.host, a.port, hello, err)) {
        if (steadyMs() >= connectEnd || err.find("bad_token") != std::string::npos ||
            err.find("upgrade_required") != std::string::npos) {
            std::fprintf(stderr, "toy-fake-device: %s\n", err.c_str());
            return 3;
        }
        sleepMs(300);
    }
    say("connected to %s:%u, welcome from \"%s\"", a.host.c_str(), a.port, dev.welcome().getString("name").c_str());
    dev.sendStatus(87, false, 36.5, -52);

    Playback pb;
    std::string expression = "?";
    std::string expressions;  // the faces seen, in order
    int eyes = 0, scenes = 0, captions = 0, motors = 0, sysinfos = 0;
    bool closed = false;

    auto pump = [&](uint64_t now) {
        FakeDevice::Received r;
        while (dev.poll(r)) {
            if (r.kind == FakeDevice::Received::Kind::Closed) {
                closed = true;
                return;
            }
            if (r.kind == FakeDevice::Received::Kind::Audio) {
                if (!pb.open) continue;  // late frames after a stop
                pb.received += r.audio.pcm.size();
                pb.total += r.audio.pcm.size();
                outWav.write(r.audio.pcm.data(), r.audio.pcm.size());
                if (r.audio.flags & link::kFlagLast) pb.gotLast = true;
                continue;
            }
            const auto& j = r.json;
            if (r.type == "speaker") {
                const std::string op = j.getString("op");
                if (op == "start") {
                    pb.open = true;
                    pb.gotLast = false;
                    pb.startMs = now;
                    pb.received = 0;
                    ++pb.streams;
                    say("speaker start");
                } else if (op == "stop") {
                    pb.open = false;
                    say("speaker stop (flushed)");
                }
            } else if (r.type == "eye") {
                ++eyes;
                const std::string e = j.getString("expression");
                if (e != expression) {
                    expression = e;
                    expressions += (expressions.empty() ? "" : ">") + e;
                    say("eye %s mood %s %.1f style %s", e.c_str(), j.getString("mood").c_str(), j["mood_level"].num(),
                        j.getString("style").c_str());
                }
            } else if (r.type == "scene") {
                ++scenes;
                say("scene %s \"%s\"", j.getString("kind").c_str(), j.getString("text").c_str());
            } else if (r.type == "caption") {
                ++captions;
                if (!j.getString("text").empty()) say("caption \"%s\"", j.getString("text").c_str());
            } else if (r.type == "motor") {
                ++motors;
            } else if (r.type == "sysinfo") {
                ++sysinfos;
                std::string lines;
                for (const auto& l : j["lines"].items()) lines += " | " + l.str();
                say("sysinfo %s%s", j.getString("title").c_str(), lines.c_str());
            } else if (r.type == "mic") {
                say("mic %s", dev.micOn() ? "on" : "off");
            } else if (r.type == "volume") {
                say("volume %d%%", static_cast<int>(j["percent"].num()));
            }
        }
        // Report playback every 100 ms while playing, and once when drained.
        if (pb.open && now - pb.lastReportMs >= 100) {
            const uint64_t played = pb.played(now);
            dev.sendSpeakerStatus(static_cast<int>((pb.received - played) / 16), played / link::kFrameSamples, 0);
            pb.lastReportMs = now;
            if (pb.drained(now)) {
                pb.open = false;
                say("speaker drained: %.2f s heard", static_cast<double>(pb.received) / link::kSampleRate);
            }
        }
    };

    // Let the welcome screen pass.
    for (uint64_t until = steadyMs() + 600; steadyMs() < until && !closed;) {
        pump(steadyMs());
        sleepMs(5);
    }

    int failed = 0;
    size_t wavPos = 0;
    double phase = 0;
    for (int t = 1; t <= a.turns && !closed; ++t) {
        // Wait for the toy to be quiet (a greeting may be playing).
        for (uint64_t until = steadyMs() + a.waitMs; steadyMs() < until && !closed && pb.open;) {
            pump(steadyMs());
            sleepMs(5);
        }
        const uint64_t before = pb.total;
        const int streamsBefore = pb.streams;
        say("turn %d: squeeze", t);
        dev.sendInput("squeeze_down");
        const uint64_t start = steadyMs();
        uint64_t sentSamples = 0;
        bool first = true;
        while (steadyMs() - start < a.holdMs && !closed) {
            const uint64_t now = steadyMs();
            pump(now);
            // Stream 20 ms frames in real time while the laptop has the mic on.
            const uint64_t due = (now - start) * 16;
            while (dev.micOn() && sentSamples + link::kFrameSamples <= due) {
                int16_t frame[link::kFrameSamples];
                for (size_t i = 0; i < link::kFrameSamples; ++i) {
                    if (!mic.empty()) {
                        frame[i] = wavPos < mic.size() ? mic[wavPos++] : 0;
                    } else {
                        frame[i] = static_cast<int16_t>(9000 * std::sin(phase));
                        phase += 2 * 3.14159265358979 * a.toneHz / link::kSampleRate;
                    }
                }
                dev.sendMic(frame, link::kFrameSamples, first ? link::kFlagFirst : 0);
                first = false;
                sentSamples += link::kFrameSamples;
            }
            if (!dev.micOn()) sentSamples = due;  // nothing to send yet
            sleepMs(5);
        }
        dev.sendInput("squeeze_up");
        say("turn %d: let go", t);

        // The reply.
        bool stopped = false;
        uint64_t replyStart = 0;
        for (uint64_t until = steadyMs() + a.waitMs; steadyMs() < until && !closed;) {
            const uint64_t now = steadyMs();
            pump(now);
            if (pb.streams > streamsBefore && !replyStart) replyStart = now;
            if (replyStart && a.stopAfterMs && !stopped && now - replyStart >= a.stopAfterMs) {
                pb.open = false;  // a real device flushes at once
                dev.sendInput("stop");
                stopped = true;
                say("turn %d: stop pressed", t);
            }
            if (replyStart && !pb.open && now - replyStart > 300) break;
            sleepMs(5);
        }
        const double heard = static_cast<double>(pb.total - before) / link::kSampleRate;
        if (pb.total == before) ++failed;
        std::printf("fake-device: turn %d: sent %.2f s of mic audio, got %.2f s of speech%s\n", t,
                        static_cast<double>(sentSamples) / link::kSampleRate, heard, stopped ? " (stopped)" : "");
    }
    // Let the toy settle so the last faces arrive.
    for (uint64_t until = steadyMs() + 800; steadyMs() < until && !closed;) {
        pump(steadyMs());
        sleepMs(5);
    }
    std::printf("fake-device: summary turns=%d failed=%d speech=%.2f s eyes=%d scenes=%d captions=%d motors=%d sysinfo=%d faces=%s%s\n",
                a.turns, failed, static_cast<double>(pb.total) / link::kSampleRate, eyes, scenes, captions, motors,
                sysinfos, expressions.c_str(), closed ? " (link closed)" : "");
    dev.close();
    outWav.close();
    return failed == 0 && !closed ? 0 : 1;
}
