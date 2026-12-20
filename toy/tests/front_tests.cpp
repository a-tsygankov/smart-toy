// Tests of the ESP32 front end's portable logic (toy/front): the speaker
// playout buffer, Improv Wi-Fi serial, touch gestures, the front link v1
// session and the screen. Runs on the laptop; the firmware compiles the same
// sources.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "toy/brain/json.hpp"
#include "toy/front/discovery.hpp"
#include "toy/front/front_screen.hpp"
#include "toy/front/front_session.hpp"
#include "toy/front/gestures.hpp"
#include "toy/front/improv.hpp"
#include "toy/front/playout.hpp"

using namespace toy;
using namespace toy::front;
namespace json = toy::brain::json;

namespace {

int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::fprintf(stderr, "  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                          \
        }                                                                        \
    } while (0)

std::vector<int16_t> tone(size_t n, float amp = 8000.0f) {
    std::vector<int16_t> v(n);
    for (size_t i = 0; i < n; ++i) v[i] = static_cast<int16_t>(amp * std::sin(i * 2.0 * 3.14159265 * 440.0 / 16000.0));
    return v;
}

std::vector<uint8_t> speakerFrame(uint8_t flags, uint16_t seq, size_t samples) {
    std::vector<uint8_t> f(4 + samples * 2);
    AudioHeader h;
    h.flags = flags;
    h.seq = seq;
    writeHeader(h, f.data());
    auto pcm = tone(samples);
    for (size_t i = 0; i < samples; ++i) {
        f[4 + 2 * i] = static_cast<uint8_t>(static_cast<uint16_t>(pcm[i]) & 0xFF);
        f[5 + 2 * i] = static_cast<uint8_t>(static_cast<uint16_t>(pcm[i]) >> 8);
    }
    return f;
}

std::vector<json::Value> drain(FrontSession& s) {
    std::vector<json::Value> v;
    std::string t;
    while (s.nextText(t)) {
        json::Value m;
        CHECK(json::parse(t, m));
        v.push_back(m);
    }
    return v;
}

int count(const std::vector<json::Value>& v, const std::string& type) {
    int n = 0;
    for (const auto& m : v) n += m.getString("type") == type;
    return n;
}

// ------------------------------------------------------------------ Playout
void testPlayoutPrebufferAndDrain() {
    Playout p(16000, 60, 2000);
    p.start();
    auto a = tone(320);
    int16_t out[320];
    p.push(a.data(), 320, false);  // 20 ms < 60 ms prebuffer
    CHECK(p.pull(out, 320) == 0);  // still silent
    CHECK(out[10] == 0);
    p.push(a.data(), 320, false);
    p.push(a.data(), 320, false);  // 60 ms: starts
    CHECK(p.stats().playing);
    CHECK(p.pull(out, 320) == 320);
    CHECK(p.level() > 0.1f);
    p.push(a.data(), 160, true);  // short last frame
    CHECK(p.pull(out, 320) == 320);
    CHECK(p.pull(out, 320) == 320);
    CHECK(p.pull(out, 320) == 160);  // the last frame, then silence
    const auto s = p.stats();
    CHECK(!s.active);
    CHECK(s.underruns == 0);
    CHECK(s.queuedMs == 0);
    CHECK(s.playedFrames == 3);  // 1040 samples = 3 whole 20 ms frames
}

void testPlayoutUnderrunAndShortReply() {
    Playout p(16000, 60, 2000);
    auto a = tone(320);
    int16_t out[320];
    // A reply shorter than the prebuffer starts on its last frame.
    p.start();
    p.push(a.data(), 320, true);
    CHECK(p.pull(out, 320) == 320);
    CHECK(!p.stats().active);
    // Running dry before the last frame counts an underrun and re-buffers.
    p.start();
    for (int i = 0; i < 3; ++i) p.push(a.data(), 320, false);
    for (int i = 0; i < 3; ++i) p.pull(out, 320);
    CHECK(p.stats().underruns == 1);
    CHECK(p.stats().active);
    p.push(a.data(), 320, false);
    CHECK(p.pull(out, 320) == 0);  // waiting for the prebuffer again
}

void testPlayoutFlushAndOverflow() {
    Playout p(16000, 60, 100);  // 1600 samples
    auto a = tone(1000);
    p.start();
    CHECK(p.push(a.data(), 1000, false) == 1000);
    CHECK(p.push(a.data(), 1000, false) == 600);
    CHECK(p.stats().dropped == 400);
    p.flush();
    int16_t out[64];
    CHECK(p.pull(out, 64) == 0);
    CHECK(!p.stats().active);
    CHECK(p.level() == 0.0f);
}

// ------------------------------------------------------------------ Improv
void testImprovWifiSettings() {
    improv::Parser parser;
    improv::Request req;
    std::vector<uint8_t> bytes = {'l', 'o', 'g', '\n', 'I', 'M'};  // log text and a false start first
    auto f = improv::rpcRequest(improv::Command::WifiSettings, {"Home Net", "pa55 word"});
    bytes.insert(bytes.end(), f.begin(), f.end());
    int got = 0;
    for (uint8_t b : bytes) {
        const auto r = parser.feed(b, req);
        CHECK(r != improv::Parser::Result::BadFrame);
        if (r == improv::Parser::Result::Request) ++got;
    }
    CHECK(got == 1);
    CHECK(req.command == improv::Command::WifiSettings);
    CHECK(req.ssid == "Home Net");
    CHECK(req.password == "pa55 word");
}

void testImprovBadChecksumAndFrames() {
    improv::Parser parser;
    improv::Request req;
    auto f = improv::rpcRequest(improv::Command::GetInfo, {});
    f.back() ^= 0x5A;
    improv::Parser::Result last = improv::Parser::Result::Pending;
    for (uint8_t b : f) last = parser.feed(b, req);
    CHECK(last == improv::Parser::Result::BadFrame);
    // A good one right after still parses.
    f = improv::rpcRequest(improv::Command::GetState, {});
    for (uint8_t b : f) last = parser.feed(b, req);
    CHECK(last == improv::Parser::Result::Request);
    CHECK(req.command == improv::Command::GetState);

    // Known bytes from the spec's framing: state "provisioned".
    const auto s = improv::stateFrame(improv::State::Provisioned);
    const std::vector<uint8_t> want = {'I', 'M', 'P', 'R', 'O', 'V', 1, 1, 1, 4,
                                       static_cast<uint8_t>(('I' + 'M' + 'P' + 'R' + 'O' + 'V' + 1 + 1 + 1 + 4) & 0xFF)};
    CHECK(s == want);
    const auto r = improv::rpcResult(improv::Command::GetInfo, {"toy-front", "0.1.0", "ESP32-S3", "front-3a9f"});
    CHECK(r[7] == 4 && r[9] == 3);
    CHECK(r[10] == r[8] - 2);
    CHECK(r[11] == 9 && r[12] == 't');
}

// ------------------------------------------------------------------ Gestures
void testGestures() {
    Gestures g;
    std::vector<Input> ev;
    g.touch(true, 1000, ev);
    g.touch(false, 1100, ev);  // tap
    CHECK(ev.size() == 3 && ev[0] == Input::SqueezeDown && ev[1] == Input::SqueezeUp && ev[2] == Input::Tap);
    ev.clear();
    g.touch(true, 1300, ev);
    g.touch(false, 1380, ev);  // second tap within 400 ms: stop
    CHECK(ev.size() == 3 && ev[2] == Input::Stop);
    ev.clear();
    g.touch(true, 5000, ev);
    g.touch(true, 5500, ev);
    g.touch(true, 5950, ev);  // long press while held
    g.touch(true, 6500, ev);  // only once
    g.touch(false, 7000, ev);
    CHECK(ev.size() == 3 && ev[1] == Input::LongPress && ev[2] == Input::SqueezeUp);
}

// ------------------------------------------------------------------ Session
FrontConfig config() {
    FrontConfig c;
    c.device = "front-3a9f";
    c.token = "00112233445566778899aabbccddeeff";
    c.styles = {"eye", "plush", "classic"};
    return c;
}

void testHelloAndWelcome() {
    Playout p;
    FrontSession s(config(), p);
    CHECK(!s.linked());
    s.connected(100);
    auto out = drain(s);
    CHECK(out.size() == 1);
    const json::Value& h = out[0];
    CHECK(h.getString("type") == "hello");
    CHECK(h["proto"].num() == 1);
    CHECK(h.getString("role") == "front");
    CHECK(h.getString("device") == "front-3a9f");
    CHECK(h.getString("token") == "00112233445566778899aabbccddeeff");
    CHECK(h["display"]["w"].num() == 466 && h["display"].getString("shape") == "round");
    CHECK(h["display"]["styles"].items().size() == 3 && h["display"]["styles"].at(0).str() == "eye");
    CHECK(h["audio"]["rate"].num() == 16000 && h["audio"].getString("format") == "pcm16le");
    CHECK(h["audio"]["frame_ms"].num() == 20 && h["audio"]["full_duplex"].boolean());
    CHECK(!s.welcomed());
    s.receiveText(R"({"type":"welcome","proto":1,"session":"s-0001","rate":16000,"name":"test-laptop","extra":1})", 120);
    CHECK(s.welcomed());
    CHECK(s.laptopName() == "test-laptop");
}

void testPingStatusAndErrors() {
    Playout p;
    FrontSession s(config(), p);
    s.connected(0);
    drain(s);
    s.receiveText(R"({"type":"ping","t":1000})", 4021);
    auto out = drain(s);
    CHECK(out.size() == 1 && out[0].getString("type") == "pong");
    CHECK(out[0]["t"].num() == 1000 && out[0]["dt"].num() == 4021);

    Readings r;
    r.battery = 82;
    r.tempC = 38.5f;
    r.rssi = -58;
    r.heapKb = 143;
    r.psramKb = 5120;
    s.tick(5000, r);
    out = drain(s);
    CHECK(count(out, "status") == 1);
    CHECK(out[0]["battery"].num() == 82 && out[0]["temp_c"].num() == 38.5 && out[0]["rssi"].num() == -58);
    s.tick(6000, r);
    CHECK(drain(s).empty());  // nothing changed, not due
    r.charging = true;
    s.tick(6100, r);
    CHECK(count(drain(s), "status") == 1);  // a change is reported at once
    s.tick(11200, r);
    CHECK(count(drain(s), "status") == 1);  // every 5 s

    s.receiveText("not json", 0);
    s.receiveText(R"({"no":"type"})", 0);
    s.receiveText(R"({"type":"from_the_future","x":1})", 0);  // ignored, not bad
    CHECK(s.badMessages() == 2);
    s.receiveText(R"({"type":"error","code":"busy"})", 0);
    CHECK(s.lastError() == "busy" && s.retryHintMs() == 8000);
}

void testSqueezeTurnAndMic() {
    Playout p;
    FrontSession s(config(), p);
    s.connected(0);
    s.receiveText(R"({"type":"welcome","proto":1})", 0);
    drain(s);
    auto pcm = tone(320);
    CHECK(s.micFrame(pcm.data(), 320).empty());  // mic off: nothing to send

    s.input(Input::SqueezeDown, 5000);
    auto out = drain(s);
    CHECK(out.size() == 1 && out[0].getString("kind") == "squeeze_down" && out[0]["t"].num() == 5000);
    s.receiveText(R"({"type":"mic","on":true})", 5050);
    CHECK(s.micWanted());
    auto f0 = s.micFrame(pcm.data(), 320);
    auto f1 = s.micFrame(pcm.data(), 320);
    CHECK(f0.size() == 644 && f1.size() == 644);
    AudioHeader h0, h1;
    CHECK(readHeader(f0.data(), f0.size(), h0) && readHeader(f1.data(), f1.size(), h1));
    CHECK(h0.kind == 1 && h0.flags == kFlagFirst && h0.seq == 0);
    CHECK(h1.flags == 0 && h1.seq == 1);
    CHECK(static_cast<int16_t>(f0[4 + 2 * 5] | (f0[5 + 2 * 5] << 8)) == pcm[5]);  // little-endian payload

    // Local mute wins over the laptop's mic on.
    s.input(Input::MuteOn, 5100);
    CHECK(!s.micWanted());
    CHECK(s.micFrame(pcm.data(), 320).empty());
    s.input(Input::MuteOff, 5200);
    CHECK(s.micWanted());
    s.receiveText(R"({"type":"mic","on":false})", 6200);
    CHECK(!s.micWanted());
    s.receiveText(R"({"type":"mic","on":true})", 7000);
    auto f2 = s.micFrame(pcm.data(), 320);
    AudioHeader h2;
    CHECK(readHeader(f2.data(), f2.size(), h2) && h2.flags == kFlagFirst);  // first again after mic on
}

void testSpeakerStreamAndStatus() {
    Playout p;
    FrontSession s(config(), p);
    s.connected(0);
    s.receiveText(R"({"type":"welcome","proto":1})", 0);
    Readings r;
    s.tick(0, r);
    drain(s);

    s.receiveText(R"({"type":"speaker","op":"start"})", 1000);
    auto f0 = speakerFrame(kFlagFirst, 0, 320);
    auto f1 = speakerFrame(0, 1, 320);
    auto f2 = speakerFrame(kFlagLast, 2, 160);
    s.receiveBinary(f0.data(), f0.size(), 1000);
    s.receiveBinary(f1.data(), f1.size(), 1000);
    s.receiveBinary(f2.data(), f2.size(), 1000);
    CHECK(p.stats().playing);  // the last frame started it under the prebuffer
    int16_t out[320];
    p.pull(out, 320);
    s.tick(1100, r);
    auto st = drain(s);
    CHECK(count(st, "speaker_status") == 1);
    CHECK(st.back()["queued_ms"].num() == 30 && st.back()["played_frames"].num() == 1);
    p.pull(out, 320);
    p.pull(out, 320);
    s.tick(1150, r);  // drained: one final report even before 100 ms
    st = drain(s);
    CHECK(count(st, "speaker_status") == 1 && st.back()["queued_ms"].num() == 0);
    s.tick(1400, r);
    CHECK(count(drain(s), "speaker_status") == 0);  // quiet when idle

    // A stop input flushes at once, before anything is sent.
    s.receiveText(R"({"type":"speaker","op":"start"})", 2000);
    for (uint16_t i = 0; i < 10; ++i) {
        auto f = speakerFrame(i == 0 ? kFlagFirst : 0, i, 320);
        s.receiveBinary(f.data(), f.size(), 2000);
    }
    CHECK(p.stats().queuedMs == 200);
    s.input(Input::Stop, 2050);
    CHECK(p.stats().queuedMs == 0 && !p.stats().active);
    MotorCommand mc;
    CHECK(s.nextMotor(mc) && mc.off && mc.id == "*");
    CHECK(count(drain(s), "input") == 1);

    // Laptop speaker stop flushes too; unknown audio kinds are ignored.
    auto f = speakerFrame(kFlagFirst, 0, 320);
    s.receiveBinary(f.data(), f.size(), 3000);
    s.receiveText(R"({"type":"speaker","op":"stop"})", 3010);
    CHECK(p.stats().queuedMs == 0);
    f[0] = 2;
    s.receiveBinary(f.data(), f.size(), 3020);
    CHECK(p.stats().queuedMs == 0);
}

void testFaceMessages() {
    Playout p;
    FrontSession s(config(), p);
    s.connected(0);
    s.receiveText(R"({"type":"welcome","proto":1})", 0);
    s.receiveText(R"({"type":"eye","style":"classic","expression":"listening","mood":"happy","mood_level":0.8,)"
                  R"("look":{"x":0.2,"y":-0.1},"accent":"#ffcc00","dim":false,"muted":false,"brightness":80})",
                  10);
    const FaceState& f = s.face();
    CHECK(f.style == "classic");
    CHECK(f.expression == core::Expression::Listening);
    CHECK(f.mood == core::Mood::Happy && std::fabs(f.moodLevel - 0.8f) < 1e-6f);
    CHECK(f.hasLook && std::fabs(f.lookX - 0.2f) < 1e-6f);
    CHECK(f.hasAccent && f.accentRgb == 0xFFCC00);
    CHECK(f.brightness == 80);
    // Fields left out keep their value; null clears.
    s.receiveText(R"({"type":"eye","expression":"thinking","look":null,"accent":null})", 20);
    CHECK(f.expression == core::Expression::Thinking && f.style == "classic" && f.mood == core::Mood::Happy);
    CHECK(!f.hasLook && !f.hasAccent);
    s.receiveText(R"({"type":"eye","style":"no-such-style","mood_level":7})", 30);
    CHECK(f.style == "eye" && f.moodLevel == 1.0f);  // unknown: the default
    s.receiveText(R"({"type":"eye","style":"minion"})", 31);
    CHECK(f.style == "eye");  // the first draft's name
    s.receiveText(R"({"type":"eye","style":"classic"})", 32);

    s.receiveText(R"({"type":"scene","kind":"number","text":"Маша","number":4,"rgb":"#3366ff"})", 40);
    CHECK(f.scene.kind == core::SceneKind::Number && f.scene.number == 4 && f.scene.text == "Маша");
    CHECK(f.scene.rgb == 0x3366FF);
    s.receiveText(R"({"type":"caption","text":"Привет, Маша!"})", 50);
    CHECK(f.caption == "Привет, Маша!");
    s.receiveText(R"({"type":"sysinfo","title":"Laptop link","lines":["a","b","c"],"ms":5000})", 60);
    CHECK(f.pageShown && f.pageLines.size() == 3 && f.pageUntilMs == 5060);
    s.tick(5100, Readings{});
    CHECK(!f.pageShown);
    s.receiveText(R"({"type":"text","text":"Hello"})", 5200);
    CHECK(f.pageShown && f.pageUntilMs == 0);
    s.receiveText(R"({"type":"eye","expression":"neutral"})", 5300);
    CHECK(!f.pageShown);  // "until the next eye/scene"

    s.receiveText(R"({"type":"volume","percent":100})", 0);
    CHECK(s.takeVolume() == 90 && s.takeVolume() == -1);  // capped by the device
    s.receiveText(R"({"type":"motor","id":"ear","deg":200,"ms":250})", 0);
    MotorCommand m;
    CHECK(s.nextMotor(m) && m.id == "ear" && m.degrees == 180.0f && m.ms == 250 && !m.off);
    s.receiveText(R"({"type":"motor","id":"ear","off":true})", 0);
    CHECK(s.nextMotor(m) && m.off);
    s.receiveText(R"({"type":"led","id":"cheeks","rgb":"#ff8080","ms":300})", 0);
    LedCommand l;
    CHECK(s.nextLed(l) && l.id == "cheeks" && l.rgb == 0xFF8080);
}

void testDisconnectResets() {
    Playout p;
    FrontSession s(config(), p);
    s.connected(0);
    s.receiveText(R"({"type":"welcome","proto":1})", 0);
    s.receiveText(R"({"type":"mic","on":true})", 0);
    s.receiveText(R"({"type":"caption","text":"x"})", 0);
    auto f = speakerFrame(kFlagFirst | kFlagLast, 0, 320);
    s.receiveBinary(f.data(), f.size(), 0);
    s.disconnected(100);
    CHECK(!s.linked() && !s.micWanted() && !s.welcomed());
    CHECK(p.stats().queuedMs == 0);
    CHECK(s.face().caption.empty());
    CHECK(s.localState() == LocalState::LookingForLaptop);
    MotorCommand m;
    CHECK(s.nextMotor(m) && m.off);
    s.input(Input::Tap, 200);
    std::string t;
    CHECK(!s.nextText(t));  // nothing is queued without a link
}

void testBackoff() {
    Backoff b;
    const uint32_t want[] = {500, 1000, 2000, 4000, 8000, 8000};
    for (uint32_t w : want) {
        const uint32_t d = b.next(12345);
        CHECK(d >= w * 8 / 10 && d <= w * 12 / 10);
    }
    b.reset();
    CHECK(b.next(0) == 400);
    CHECK(b.next(1000) == 1200);
}

// ------------------------------------------------------------------ Discovery
void testDiscovery() {
    json::Value probe;
    CHECK(json::parse(probeJson("front-3a9f"), probe));
    CHECK(probe.getString("type") == "smarttoy.probe" && probe["proto"].num() == 1);
    CHECK(probe.getString("device") == "front-3a9f");
    Beacon b;
    CHECK(parseBeacon(R"({"type":"smarttoy.sim","proto":1,"name":"Andrey-PC","port":9000,"path":"/v1/device"})", b));
    CHECK(b.name == "Andrey-PC" && b.port == 9000 && b.path == "/v1/device");
    CHECK(parseBeacon(R"({"type":"smarttoy.sim","proto":1})", b) && b.port == 8765 && b.path == "/v1/device");
    CHECK(!parseBeacon(R"({"type":"smarttoy.sim","proto":2})", b));
    CHECK(!parseBeacon(R"({"type":"smarttoy.probe","proto":1})", b));
    CHECK(!parseBeacon("garbage", b));
    CHECK(linkUri("192.168.1.20", 8765, "/v1/device") == "ws://192.168.1.20:8765/v1/device");
    std::string host;
    uint16_t port = 0;
    CHECK(parseHostPort("192.168.1.20:9000", host, port) && host == "192.168.1.20" && port == 9000);
    CHECK(parseHostPort("laptop.local", host, port) && host == "laptop.local" && port == 8765);
    CHECK(!parseHostPort("host:0", host, port));
    CHECK(!parseHostPort("host:abc", host, port));
    CHECK(!parseHostPort("", host, port));
}

int countColour(const std::vector<uint16_t>& fb, uint16_t c);

void testSimPicker() {
    // A beacon with the simulator's status (spec §3).
    Beacon b;
    CHECK(parseBeacon(R"({"type":"smarttoy.sim","proto":1,"name":"Andrey-PC","port":8765,"path":"/v1/device",)"
                      R"("os":"windows","state":"idle","busy":true,"device":"front-4b00","toy":"Киса","lang":"ru","uptime_s":42})",
                      b));
    CHECK(b.os == "windows" && b.state == "idle" && b.busy && b.device == "front-4b00" && b.toy == "Киса");
    CHECK(b.lang == "ru" && b.uptimeS == 42);

    auto beacon = [](const std::string& name, bool busy = false, const std::string& dev = "") {
        Beacon x;
        x.name = name;
        x.os = "macos";
        x.state = "idle";
        x.busy = busy;
        x.device = dev;
        return x;
    };
    SimList list(5000);
    CHECK(autoPick(list, "", "front-1") == nullptr);  // nothing heard yet
    CHECK(list.heard("192.168.1.20", beacon("Windows-PC"), 1000));
    CHECK(!list.heard("192.168.1.20", beacon("Windows-PC"), 1500));  // the same one again
    const SimEntry* only = autoPick(list, "", "front-1");
    CHECK(only && only->beacon.name == "Windows-PC");  // the only one: no question
    CHECK(list.heard("192.168.1.30", beacon("MacBook"), 1600));
    CHECK(list.entries().size() == 2 && list.entries()[0].beacon.name == "MacBook");  // sorted by name
    CHECK(autoPick(list, "", "front-1") == nullptr);  // two free: the person chooses
    const SimEntry* pref = autoPick(list, "Windows-PC", "front-1");
    CHECK(pref && pref->ip == "192.168.1.20");  // the remembered one
    // A simulator busy with another device does not count as free.
    list.heard("192.168.1.30", beacon("MacBook", true, "front-other"), 1700);
    const SimEntry* freeOne = autoPick(list, "", "front-1");
    CHECK(freeOne && freeOne->beacon.name == "Windows-PC");
    // ... but busy with this very device it does (it is us).
    list.heard("192.168.1.20", beacon("Windows-PC", true, "front-1"), 1800);
    CHECK(list.freeCount("front-1") == 1);
    CHECK(list.find("192.168.1.20:8765") && !list.find("192.168.1.20:9999"));
    // Silent simulators leave the list.
    CHECK(!list.expire(5000));
    list.heard("192.168.1.20", beacon("Windows-PC"), 9000);
    CHECK(list.expire(9000) && list.entries().size() == 1);

    // The picker screen: rows by touch, the linked one marked.
    FrontScreen screen({466, 466, hal::DisplayShape::Round}, 2);
    list.heard("192.168.1.30", beacon("MacBook"), 9000);
    std::vector<uint16_t> fb;
    screen.drawPicker(fb, list, list.entries()[1].key(), "front-1 192.168.1.133");
    CHECK(fb.size() == 233u * 233u);
    CHECK(countColour(fb, core::rgb565(30, 70, 50)) > 100);   // the linked row
    CHECK(countColour(fb, core::rgb565(34, 38, 50)) > 100);   // the other row
    CHECK(screen.pickerRowAt(list, 233, 2 * 60) == 0);        // touch in panel pixels
    CHECK(screen.pickerRowAt(list, 233, 2 * 95) == 1);
    CHECK(screen.pickerRowAt(list, 233, 2 * 140) == -1);      // below the last row
    CHECK(screen.pickerRowAt(list, 233, 10) == -1);           // the title
    SimList empty;
    screen.drawPicker(fb, empty, "", "");
    CHECK(fb.size() == 233u * 233u);
}

// ------------------------------------------------------------------ Screen
int countColour(const std::vector<uint16_t>& fb, uint16_t c) {
    int n = 0;
    for (uint16_t px : fb) n += px == c;
    return n;
}

void testCaptionPages() {
    const std::vector<std::string> w{"a", "b", "c", "d", "e"};
    auto p0 = FrontScreen::captionPage(w, 0);
    CHECK(p0.size() == 3 && p0[0] == "a" && p0[2] == "c...");
    auto p1 = FrontScreen::captionPage(w, FrontScreen::kCaptionPageMs + 10);
    CHECK(p1.size() == 2 && p1[0] == "d" && p1[1] == "e");
    CHECK(FrontScreen::captionPage(w, 60000) == p1);  // the last page stays
    CHECK(FrontScreen::captionPage({"x", "y"}, 99999).size() == 2);
}

void testScreenDraws() {
    Playout p;
    FrontSession s(config(), p);
    FrontScreen screen({466, 466, hal::DisplayShape::Round}, 2);
    CHECK(screen.info().width == 233 && screen.info().height == 233);
    std::vector<uint16_t> fb;
    // Before the laptop: a sleepy face with a status line, never a blank panel.
    s.setLocalState(LocalState::LookingForLaptop);
    screen.draw(fb, s, p, 1000);
    CHECK(fb.size() == 233u * 233u);
    int lit = 0;
    for (uint16_t px : fb) lit += px != 0;
    CHECK(lit > 233 * 233 / 4);

    s.connected(0);
    s.receiveText(R"({"type":"welcome","proto":1})", 0);
    s.receiveText(R"({"type":"eye","style":"classic","expression":"neutral"})", 0);
    s.receiveText(R"({"type":"mic","on":true})", 0);
    screen.draw(fb, s, p, 2000);
    CHECK(countColour(fb, core::rgb565(235, 40, 40)) > 10);  // the mic marker
    s.receiveText(R"({"type":"mic","on":false})", 0);
    screen.draw(fb, s, p, 2100);
    CHECK(countColour(fb, core::rgb565(235, 40, 40)) == 0);

    // The goggle eye (the default) shows pages inside its pupil, not as a dark overlay.
    s.receiveText(R"({"type":"eye","style":"eye"})", 0);
    CHECK(screen.styles().front() == "eye");
    screen.setHearLevel(0.8f);
    screen.draw(fb, s, p, 2300);
    s.receiveText(R"({"type":"sysinfo","title":"Laptop link","lines":["RTT 14 ms"]})", 0);
    for (uint64_t t = 2400; t < 4000; t += 50) screen.draw(fb, s, p, t);  // the eye zooms into its pupil
    CHECK(fb.size() == 233u * 233u);

    s.receiveText(R"({"type":"eye","mode":"off"})", 0);
    screen.draw(fb, s, p, 2200);
    CHECK(screen.brightness(s) == 0);
    int on = 0;
    for (uint16_t px : fb) on += px != 0;
    CHECK(on == 0);
}

void testAnimatorBlinksAndGlances() {
    EyeAnimator a(42);
    FaceState f;
    bool blinked = false;
    float minX = 1, maxX = -1;
    for (uint64_t t = 0; t < 20000; t += 20) {
        core::EyePose pose;
        a.animate(pose, f, 0, 0.5f, false, t);
        blinked = blinked || pose.blink > 0.5f;
        minX = std::min(minX, pose.lookX);
        maxX = std::max(maxX, pose.lookX);
        CHECK(pose.mouthOpen == 0.0f);
    }
    CHECK(blinked);
    CHECK(maxX - minX > 0.2f);  // it looks around
    // With a look from the laptop the gaze settles there.
    f.hasLook = true;
    f.lookX = -0.8f;
    core::EyePose pose;
    for (uint64_t t = 20000; t < 20500; t += 20) a.animate(pose, f, 0.6f, 0.5f, true, t);
    CHECK(std::fabs(pose.lookX + 0.8f) < 0.01f);
    CHECK(pose.mouthOpen > 0.3f);  // the mouth follows the audio being played
}

}  // namespace

int main() {
    testPlayoutPrebufferAndDrain();
    testPlayoutUnderrunAndShortReply();
    testPlayoutFlushAndOverflow();
    testImprovWifiSettings();
    testImprovBadChecksumAndFrames();
    testGestures();
    testHelloAndWelcome();
    testPingStatusAndErrors();
    testSqueezeTurnAndMic();
    testSpeakerStreamAndStatus();
    testFaceMessages();
    testDisconnectResets();
    testBackoff();
    testDiscovery();
    testSimPicker();
    testCaptionPages();
    testScreenDraws();
    testAnimatorBlinksAndGlances();
    if (failures) {
        std::fprintf(stderr, "front tests: %d failure(s)\n", failures);
        return 1;
    }
    std::printf("front tests: all passed\n");
    return 0;
}
