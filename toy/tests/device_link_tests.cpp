// Tests of the front link (docs/protocols/front-link-v1.md): the WebSocket
// codec, the audio header, hello checks, discovery, and a whole squeeze turn
// between toy-sim's device pump and the fake device over loopback, in real time.
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

#include "sim_board.hpp"
#include "sim_device.hpp"
#include "sim_link_sim.hpp"
#include "toy/core/toy_core.hpp"
#include "toy/link/device_server.hpp"
#include "toy/link/fake_device.hpp"
#include "toy/link/websocket.hpp"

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

void sleepMs(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

void testHandshakeKey() {
    // RFC 6455 section 1.3.
    CHECK(link::ws::acceptKey("dGhlIHNhbXBsZSBub25jZQ==") == "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=");
    const auto d = link::ws::sha1("abc");
    CHECK(link::ws::base64(d.data(), d.size()) == "qZk+NkcGgWq6PiVxeFDCbJzQ2J0=");
}

void testFrameRoundTrip() {
    for (size_t len : {0u, 5u, 125u, 126u, 300u, 65535u, 70000u}) {
        std::vector<uint8_t> payload(len);
        for (size_t i = 0; i < len; ++i) payload[i] = static_cast<uint8_t>(i * 7);
        for (bool mask : {false, true}) {
            const auto f = link::ws::encodeFrame(link::ws::Opcode::Binary, payload.data(), payload.size(), mask);
            link::ws::Reader r;
            link::ws::Message m;
            // Feed in two pieces: the reader must wait for the rest.
            r.feed(f.data(), f.size() / 2);
            const bool early = r.next(m);
            CHECK(!early || len == 0);
            if (!early) {
                r.feed(f.data() + f.size() / 2, f.size() - f.size() / 2);
                CHECK(r.next(m));
            }
            CHECK(m.op == link::ws::Opcode::Binary);
            CHECK(m.data == payload);
        }
    }
    // A fragmented text message.
    const std::string a = "hel", b = "lo";
    auto f1 = link::ws::encodeFrame(link::ws::Opcode::Text, reinterpret_cast<const uint8_t*>(a.data()), a.size(), true);
    f1[0] &= 0x7F;  // not final
    auto f2 = link::ws::encodeFrame(link::ws::Opcode::Continuation, reinterpret_cast<const uint8_t*>(b.data()), b.size(), true);
    link::ws::Reader r;
    r.feed(f1.data(), f1.size());
    r.feed(f2.data(), f2.size());
    link::ws::Message m;
    CHECK(r.next(m));
    CHECK(m.op == link::ws::Opcode::Text && m.text() == "hello");
}

void testAudioHeader() {
    link::AudioFrame f;
    f.flags = link::kFlagFirst;
    f.seq = 0xBEEF;
    f.pcm = {0, 1, -1, 32767, -32768};
    const auto bytes = link::encodeAudio(f);
    CHECK(bytes.size() == 4 + 10);
    CHECK(bytes[0] == 1 && bytes[1] == 1 && bytes[2] == 0xEF && bytes[3] == 0xBE);
    CHECK(bytes[6] == 1 && bytes[7] == 0);  // little-endian sample 1
    link::AudioFrame g;
    CHECK(link::decodeAudio(bytes.data(), bytes.size(), g));
    CHECK(g.seq == 0xBEEF && g.flags == link::kFlagFirst && g.pcm == f.pcm);
    CHECK(!link::decodeAudio(bytes.data(), 3, g));
}

void testHelloParsing() {
    link::DeviceHello h;
    std::string err;
    CHECK(link::parseHello(
        R"({"type":"hello","proto":1,"role":"front","device":"front-3a9f","fw":"0.1.0","board":"x",)"
        R"("display":{"w":466,"h":466,"shape":"round","styles":["eye"]},)"
        R"("audio":{"rate":16000,"format":"pcm16le","frame_ms":20,"full_duplex":true},"caps":["touch","motor:ear"]})",
        h, err));
    CHECK(h.proto == 1 && h.device == "front-3a9f" && h.width == 466 && h.fullDuplex && h.has("motor:ear"));
    CHECK(!link::parseHello(R"({"type":"hello","proto":1,"audio":{"format":"opus"}})", h, err));
    CHECK(!link::parseHello(R"({"type":"status"})", h, err));
}

link::DeviceServerConfig testServer(uint16_t discoveryPort = 0) {
    link::DeviceServerConfig c;
    c.port = 0;
    c.loopbackOnly = true;
    c.discovery = discoveryPort != 0;
    c.discoveryPort = discoveryPort;
    c.name = "test-laptop";
    return c;
}

// Pumps the server until it has nothing, returning the events.
std::vector<link::DeviceEvent> drain(link::DeviceServer& s, int forMs) {
    std::vector<link::DeviceEvent> out;
    for (int t = 0; t < forMs; t += 5) {
        link::DeviceEvent ev;
        while (s.poll(ev)) out.push_back(ev);
        sleepMs(5);
    }
    return out;
}

void testHelloChecks() {
    link::DeviceServer server;
    auto cfg = testServer();
    cfg.token = "secret";
    std::string err;
    CHECK(server.start(cfg, err));
    std::thread pumper([&] { drain(server, 1500); });

    link::FakeDevice dev;
    link::DeviceHello hello;
    CHECK(!dev.connect("127.0.0.1", server.port(), hello, err));
    CHECK(err.find("bad_token") != std::string::npos);
    hello.token = "secret";
    hello.proto = 2;
    CHECK(!dev.connect("127.0.0.1", server.port(), hello, err));
    CHECK(err.find("upgrade_required") != std::string::npos);
    hello.proto = 1;
    CHECK(dev.connect("127.0.0.1", server.port(), hello, err));
    CHECK(dev.welcome().getString("name") == "test-laptop");
    CHECK(dev.welcome()["rate"].num() == 16000);
    pumper.join();
    CHECK(server.connected());
    dev.close();
    auto evs = drain(server, 200);
    bool gone = false;
    for (const auto& e : evs) gone |= e.kind == link::DeviceEvent::Kind::Disconnected;
    CHECK(gone);
    CHECK(!server.connected());
}

void testDiscovery() {
    link::DeviceServer server;
    std::string err;
    const uint16_t port = 47899;  // not the real one: a toy-sim may be running
    if (!server.start(testServer(port), err)) {
        std::fprintf(stderr, "  (skipped: %s)\n", err.c_str());
        return;
    }
    link::Discovered d;
    const bool found = link::discover(d, 3000, port, "127.0.0.1");
    CHECK(found);
    CHECK(d.port == server.port() && d.name == "test-laptop" && d.path == "/v1/device");
}

// A whole turn: the fake device squeezes and streams a tone; the core (parrot
// mode, no brain) captures it from the device's mic and plays it back through
// the device's speaker, and the eyes follow.
void testTurnOverTheLink() {
    sim::SimConfig sc;
    sc.virtualTime = false;
    sim::SimBoard board(sc);
    core::ToyCore core(board.board());
    core.begin();
    std::vector<std::string> log;
    sim::DevicePump pump(board, core, [&](const std::string& l) { log.push_back(l); });
    sim::DevicePumpConfig pc;
    pc.server = testServer();
    std::string err;
    CHECK(pump.start(pc, err));

    link::FakeDevice dev;
    link::DeviceHello hello;
    hello.width = 466;
    hello.height = 466;
    std::thread connector([&] { CHECK(dev.connect("127.0.0.1", pump.port(), hello, err)); });
    for (int i = 0; i < 300 && !pump.active(); ++i) {
        core.tick();
        pump.tick();
        sleepMs(5);
    }
    connector.join();
    CHECK(pump.active());
    CHECK(board.eyes.info().width == 466);  // the preview follows the device's panel

    std::vector<std::string> types;
    std::string faces;
    uint64_t heard = 0;
    bool sawFirst = false, sawLast = false, sysinfo = false;
    auto step = [&] {
        core.tick();
        pump.tick();
        link::FakeDevice::Received r;
        while (dev.poll(r)) {
            if (r.kind == link::FakeDevice::Received::Kind::Audio) {
                heard += r.audio.pcm.size();
                sawFirst |= (r.audio.flags & link::kFlagFirst) != 0;
                sawLast |= (r.audio.flags & link::kFlagLast) != 0;
            } else if (r.kind == link::FakeDevice::Received::Kind::Message) {
                types.push_back(r.type);
                if (r.type == "eye") {
                    const std::string e = r.json.getString("expression");
                    if (faces.size() < e.size() || faces.compare(faces.size() - e.size(), e.size(), e) != 0)
                        faces += (faces.empty() ? "" : ">") + e;
                    CHECK(r.json.getString("style") == "eye");
                }
                sysinfo |= r.type == "sysinfo";
            }
        }
        sleepMs(5);
    };
    for (int i = 0; i < 40; ++i) step();
    dev.sendStatus(42, true, 39.5, -61);
    dev.sendInput("squeeze_down");
    const auto t0 = std::chrono::steady_clock::now();
    uint64_t sent = 0;
    double phase = 0;
    while (std::chrono::steady_clock::now() - t0 < std::chrono::milliseconds(1000)) {
        step();
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
        while (dev.micOn() && sent + link::kFrameSamples <= static_cast<uint64_t>(ms) * 16) {
            int16_t f[link::kFrameSamples];
            for (auto& s : f) {
                s = static_cast<int16_t>(8000 * std::sin(phase));
                phase += 0.12;
            }
            dev.sendMic(f, link::kFrameSamples);
            sent += link::kFrameSamples;
        }
    }
    dev.sendInput("squeeze_up");
    for (int i = 0; i < 600 && !(sawLast && core.status().mode == core::Mode::Idle); ++i) step();
    for (int i = 0; i < 20; ++i) step();

    CHECK(board.power.status().batteryPercent == 42 && board.power.status().charging);
    CHECK(pump.rssi() == -61);
    CHECK(sysinfo);
    CHECK(sent > 12000);
    CHECK(pump.micSamples() >= sent - 2 * link::kFrameSamples);
    CHECK(core.status().turns == 1);
    // Parrot: everything captured comes back through the device's speaker.
    CHECK(heard >= core.status().capturedSamples * 9 / 10);
    CHECK(sawFirst && sawLast);
    CHECK(core.status().mode == core::Mode::Idle);
    CHECK(faces.find("listening") != std::string::npos);
    CHECK(faces.find("talking") != std::string::npos);
    bool micOn = false, speakerStart = false;
    for (const auto& t : types) {
        micOn |= t == "mic";
        speakerStart |= t == "speaker";
    }
    CHECK(micOn && speakerStart);
    if (failures) std::fprintf(stderr, "  faces %s heard %llu captured %u\n", faces.c_str(),
                               static_cast<unsigned long long>(heard), core.status().capturedSamples);

    // Disconnecting puts the laptop's panel back.
    dev.close();
    for (int i = 0; i < 60 && pump.active(); ++i) step();
    CHECK(!pump.active());
    CHECK(board.eyes.info().width == 240);
}

// --laptop-speaker with a device linked: the PC plays each part after the
// device has, so when the device is done the PC still has the end of the line
// queued. The toy must stay Speaking until the PC has played it too; else its
// end-of-line stop flushes the PC's queue (the last words cut off) and the mic
// reopens while the PC is still talking (the toy hears itself).
// --laptop-speaker turns, three ways: the PC queue holds the line; the menu
// turns it off mid-line (the line ends without the PC); the menu turns it on
// in a run started without it (the PC gets the voice).
// NoPlayer: --laptop-speaker but the PC has no audio output (no SDL playback
// device, or headless): nothing ever takes the PC's copy, so it must not hold
// the line open (the toy would stay Speaking for ever and never listen).
enum class LaptopCase { HoldsLine, OffMidLine, OnLive, NoPlayer };

void laptopTurn(LaptopCase c) {
    sim::SimConfig sc;
    sc.virtualTime = false;
    sim::SimBoard board(sc);
    core::ToyCore core(board.board());
    core.begin();
    sim::DevicePump pump(board, core, [](const std::string&) {});
    sim::DevicePumpConfig pc;
    pc.server = testServer();
    pc.laptopSpeaker = c != LaptopCase::OnLive;
    std::string err;
    CHECK(pump.start(pc, err));
    if (c == LaptopCase::OnLive) pump.setLaptopSpeaker(true);
    if (c != LaptopCase::NoPlayer) pump.setPcPlayer(true);

    link::FakeDevice dev;
    link::DeviceHello hello;
    std::thread connector([&] { CHECK(dev.connect("127.0.0.1", pump.port(), hello, err)); });
    for (int i = 0; i < 300 && !pump.active(); ++i) {
        core.tick();
        pump.tick();
        sleepMs(5);
    }
    connector.join();
    CHECK(pump.active());

    uint64_t heard = 0, taken = 0;
    size_t macQueue = 0;  // what the PC "still has queued"
    auto step = [&] {
        core.tick();
        pump.setLaptopQueued(macQueue);
        pump.tick();
        int16_t buf[512];
        size_t n;
        if (c != LaptopCase::NoPlayer)
            while ((n = pump.takeLaptopAudio(buf, 512)) > 0) taken += n;
        link::FakeDevice::Received r;
        while (dev.poll(r))
            if (r.kind == link::FakeDevice::Received::Kind::Audio) heard += r.audio.pcm.size();
        sleepMs(5);
    };
    for (int i = 0; i < 20; ++i) step();
    dev.sendInput("squeeze_down");
    const auto t0 = std::chrono::steady_clock::now();
    uint64_t sent = 0;
    double phase = 0;
    while (std::chrono::steady_clock::now() - t0 < std::chrono::milliseconds(600)) {
        step();
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
        while (dev.micOn() && sent + link::kFrameSamples <= static_cast<uint64_t>(ms) * 16) {
            int16_t f[link::kFrameSamples];
            for (auto& v : f) {
                v = static_cast<int16_t>(8000 * std::sin(phase));
                phase += 0.12;
            }
            dev.sendMic(f, link::kFrameSamples);
            sent += link::kFrameSamples;
        }
    }
    dev.sendInput("squeeze_up");
    // Wait until the parrot reply has started, then pretend the PC lags behind.
    for (int i = 0; i < 400 && core.status().mode != core::Mode::Speaking; ++i) step();
    CHECK(core.status().mode == core::Mode::Speaking);
    if (c == LaptopCase::NoPlayer) {
        // No PC player: the line ends once the device has played it.
        for (int i = 0; i < 1500 && core.status().mode == core::Mode::Speaking; ++i) step();
        CHECK(core.status().mode == core::Mode::Idle);
        dev.close();
        return;
    }
    macQueue = 8000;  // half a second still to play on the PC
    if (c == LaptopCase::OffMidLine) {
        // Off: the PC's queue no longer counts (the window flushes it), so the
        // line ends when the device has played it, although 8000 stay "queued".
        pump.setLaptopSpeaker(false);
        CHECK(!pump.laptopSpeaker());
        for (int i = 0; i < 1500 && core.status().mode == core::Mode::Speaking; ++i) step();
        CHECK(core.status().mode == core::Mode::Idle);
        dev.close();
        return;
    }
    // Until the device has played everything (all of it released to the PC)...
    for (int i = 0; i < 800 && !(heard > 0 && taken >= heard); ++i) step();
    CHECK(heard > 0 && taken >= heard);
    // ...and well after: the PC still holds audio, so the line is not over.
    for (int i = 0; i < 60; ++i) step();
    CHECK(core.status().mode == core::Mode::Speaking);
    // The PC finishes: now the line ends.
    macQueue = 0;
    for (int i = 0; i < 100 && core.status().mode == core::Mode::Speaking; ++i) step();
    CHECK(core.status().mode == core::Mode::Idle);
    if (c == LaptopCase::OnLive) CHECK(taken > 0);
    dev.close();
}

void testLaptopQueueHoldsTheLine() { laptopTurn(LaptopCase::HoldsLine); }
void testLaptopSpeakerOffMidLine() { laptopTurn(LaptopCase::OffMidLine); }
void testLaptopSpeakerOnLive() { laptopTurn(LaptopCase::OnLive); }
void testLaptopSpeakerNoPlayer() { laptopTurn(LaptopCase::NoPlayer); }

}  // namespace

// The simulated link for --laptop-speaker (sim_link_sim.hpp).
std::vector<int16_t> ramp(int16_t from, size_t n) {
    std::vector<int16_t> v(n);
    for (size_t i = 0; i < n; ++i) v[i] = static_cast<int16_t>(from + static_cast<int16_t>(i % 1000));
    return v;
}

void testLinkSimDelay() {
    sim::LinkSimConfig c;
    c.latencyMs = 50;
    c.jitterMs = 0;
    c.stallsPerMin = 0;
    sim::LinkSim l(c);
    l.start(1000);
    for (int i = 0; i < 10; ++i) {
        const auto f = ramp(static_cast<int16_t>(i), 320);
        l.send(1000, f.data(), f.size());
    }
    l.finish(1000);
    CHECK(l.pending(1000) == 3200);
    int16_t out[4000];
    CHECK(l.read(1049, out, 320) == 0);  // still on the way
    CHECK(l.read(1050, out, 320) == 320);
    CHECK(out[0] == 0 && out[319] == 319);
    size_t total = 320;
    for (uint64_t t = 1070; total < 3200; t += 20) total += l.read(t, out, 320);
    CHECK(total == 3200);
    CHECK(l.read(1500, out, 320) == 0);
    CHECK(l.idle(1500));
    CHECK(l.stats().streams == 1);
    CHECK(l.stats().lastFirstSoundMs == 50);
    CHECK(l.stats().lastUnderruns == 0);
    const std::string r = l.takeReport();
    CHECK(r.find("reply 0.2 s") != std::string::npos);
    CHECK(r.find("first sound after 50 ms") != std::string::npos);
    CHECK(l.takeReport().empty());
}

void testLinkSimUnderrun() {
    sim::LinkSimConfig c;
    c.latencyMs = 10;
    c.jitterMs = 0;
    c.stallsPerMin = 0;
    c.prebufferMs = 60;
    sim::LinkSim l(c);
    const auto f = ramp(0, 320);
    l.start(0);
    for (int i = 0; i < 4; ++i) l.send(0, f.data(), f.size());  // 80 ms, then the sender is late
    int16_t out[320];
    uint64_t t = 10;
    size_t got = 0;
    for (; t <= 200; t += 20) got += l.read(t, out, 320);
    CHECK(got == 1280);
    CHECK(l.stats().underruns == 0);  // dry, but it may just be the end
    // More audio: that was a gap. The device waits for the prebuffer again, then plays on.
    for (int i = 0; i < 2; ++i) l.send(t, f.data(), f.size());
    CHECK(l.read(t + 10, out, 320) == 0);  // 40 ms < 60 ms prebuffer
    CHECK(l.stats().underruns == 1);
    for (int i = 0; i < 2; ++i) l.send(t, f.data(), f.size());
    l.finish(t);
    size_t rest = 0;
    for (uint64_t u = t + 10; u < t + 200; u += 20) rest += l.read(u, out, 320);
    CHECK(rest == 1280);
    CHECK(l.stats().lastUnderruns == 1);
    CHECK(l.takeReport().find("underruns 1") != std::string::npos);
}

void testLinkSimStopArrivesLate() {
    sim::LinkSimConfig c;
    c.latencyMs = 30;
    c.jitterMs = 0;
    c.stallsPerMin = 0;
    sim::LinkSim l(c);
    const auto f = ramp(0, 320);
    l.start(0);
    for (int i = 0; i < 50; ++i) l.send(0, f.data(), f.size());  // 1 s
    int16_t out[320];
    CHECK(l.read(30, out, 320) == 320);
    l.stop(100);
    CHECK(l.read(120, out, 320) == 320);  // the stop is still on the way: the device talks on
    CHECK(l.read(130, out, 320) == 0);
    CHECK(l.pending(130) == 0);
    CHECK(l.takeReport().find("(stopped)") != std::string::npos);

    // Dry just before the stop arrives is the toy being interrupted, not a gap.
    sim::LinkSim d(c);
    d.start(0);
    for (int i = 0; i < 4; ++i) d.send(0, f.data(), f.size());
    for (uint64_t u = 30; u <= 130; u += 20) d.read(u, out, 320);
    d.stop(110);
    d.read(150, out, 320);
    CHECK(d.stats().underruns == 0);
    CHECK(d.takeReport().find("underruns 0") != std::string::npos);
}

void testLinkSimStallsKeepOrder() {
    sim::LinkSimConfig c;
    c.latencyMs = 20;
    c.jitterMs = 15;
    c.stallsPerMin = 600;  // ten a second: plenty in a few seconds
    c.seed = 7;
    sim::LinkSim l(c);
    l.start(0);
    int16_t next = 0, expect = 0;
    bool ordered = true;
    int16_t out[320];
    // Real-time pacing, no lead: a stall longer than the prebuffer runs the buffer dry.
    for (uint64_t t = 0; t < 5000; t += 20) {
        std::vector<int16_t> fr(320);
        for (auto& s : fr) s = next++;
        l.send(t, fr.data(), fr.size());
        const size_t n = l.read(t, out, 320);
        for (size_t i = 0; i < n; ++i) ordered = ordered && out[i] == expect++;
    }
    CHECK(ordered);
    CHECK(l.stats().stalls > 0);
    CHECK(l.stats().underruns > 0);
}

void testBeaconStatus() {
    toy::link::SimStatus st;
    st.os = "macos";
    st.state = "speaking";
    st.device = "front-4b00";
    st.toy = "Киса";
    st.lang = "ru";
    st.uptimeS = 7;
    brain::json::Value v;
    CHECK(brain::json::parse(toy::link::beaconJson("Mac", "192.168.1.30", 8765, &st), v));
    CHECK(v.getString("type") == "smarttoy.sim" && v.getString("os") == "macos" && v.getString("state") == "speaking");
    CHECK(v["busy"].isBool() && v["busy"].boolean() && v.getString("device") == "front-4b00");
    CHECK(v.getString("toy") == "Киса" && v["uptime_s"].num() == 7);
    // Without a status: the plain v1 beacon (older devices see no change).
    CHECK(brain::json::parse(toy::link::beaconJson("PC", "10.0.0.2", 8765), v) && v.getString("os").empty());
    CHECK(std::string(toy::link::hostOs()).size() > 0);
}

// A linked board sets its codec to the toy's volume, so the samples it gets
// must not be scaled by that volume as well (it was heard twice: 70% of 70%).
void testSpeakerVolumeAppliedOnce() {
    sim::SimSpeaker spk(16000, 1024);
    CHECK(spk.start());
    spk.setVolume(50);
    const int16_t in[4] = {10000, -10000, 2000, -2000};
    CHECK(spk.write(in, 4) == 4);
    int16_t out[4] = {};
    CHECK(spk.drain(out, 2) == 2);  // the PC speaker: volume applied
    CHECK(out[0] == 5000 && out[1] == -5000);
    CHECK(spk.drain(out, 2, false) == 2);  // a board: as written
    CHECK(out[0] == 2000 && out[1] == -2000);
}

int main() {
    testBeaconStatus();
    struct {
        const char* name;
        void (*fn)();
    } tests[] = {
        {"handshake key and sha1", testHandshakeKey},
        {"frame round trip", testFrameRoundTrip},
        {"audio header", testAudioHeader},
        {"hello parsing", testHelloParsing},
        {"hello checks (token, version)", testHelloChecks},
        {"discovery", testDiscovery},
        {"turn over the link", testTurnOverTheLink},
        {"a board gets the voice unscaled (volume once)", testSpeakerVolumeAppliedOnce},
        {"laptop speaker: the PC queue holds the line", testLaptopQueueHoldsTheLine},
        {"laptop speaker: off mid-line ends the line", testLaptopSpeakerOffMidLine},
        {"laptop speaker: on while running", testLaptopSpeakerOnLive},
        {"laptop speaker: no PC audio output", testLaptopSpeakerNoPlayer},
        {"simulated link: delay", testLinkSimDelay},
        {"simulated link: underrun and prebuffer", testLinkSimUnderrun},
        {"simulated link: stop arrives late", testLinkSimStopArrivesLate},
        {"simulated link: stalls keep order", testLinkSimStallsKeepOrder},
    };
    for (const auto& t : tests) {
        const int before = failures;
        t.fn();
        std::printf("%s %s\n", failures == before ? "ok  " : "FAIL", t.name);
    }
    return failures ? 1 : 0;
}
