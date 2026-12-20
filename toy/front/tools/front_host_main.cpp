// toy-front-host: the ESP32 front end's own logic (toy/front: FrontSession,
// Playout, FrontScreen), run on the laptop against a real toy-sim --device.
//
// It does what the firmware's app loop does, with the hardware replaced: a
// tone for the microphone, a virtual speaker pulling 20 ms from the playout
// buffer in real time, the face drawn every 50 ms, and scripted squeezes.
// So the device side of front link v1 is tested end to end without a board.
// It reports on stderr (ctest pipes its stdout into toy-sim).
//
//   toy-front-host --host 127.0.0.1 --port 8765 --turns 2 --hold 1200
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

#include "toy/front/discovery.hpp"
#include "toy/front/front_screen.hpp"
#include "toy/front/front_session.hpp"
#include "toy/front/playout.hpp"
#include "toy/link/connection.hpp"
#include "toy/link/net.hpp"
#include "toy/link/websocket.hpp"

using namespace toy;
using namespace toy::front;

namespace {

uint64_t steady() {
    using namespace std::chrono;
    return static_cast<uint64_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

struct Args {
    std::string host = "127.0.0.1";
    uint16_t port = kDefaultLinkPort;
    int connectWaitMs = 8000;
    int turns = 2;
    int holdMs = 1200;
    int gapMs = 2500;
    std::string token;
    std::string out;  // speaker audio as raw PCM16
};

bool parse(int argc, char** argv, Args& a) {
    for (int i = 1; i < argc; ++i) {
        const std::string k = argv[i];
        const std::string v = i + 1 < argc ? argv[i + 1] : "";
        if (k == "--host") a.host = v, ++i;
        else if (k == "--port") a.port = static_cast<uint16_t>(std::atoi(v.c_str())), ++i;
        else if (k == "--connect-wait") a.connectWaitMs = std::atoi(v.c_str()), ++i;
        else if (k == "--turns") a.turns = std::atoi(v.c_str()), ++i;
        else if (k == "--hold") a.holdMs = std::atoi(v.c_str()), ++i;
        else if (k == "--gap") a.gapMs = std::atoi(v.c_str()), ++i;
        else if (k == "--token") a.token = v, ++i;
        else if (k == "--out") a.out = v, ++i;
        else {
            std::fprintf(stderr, "usage: toy-front-host [--host H] [--port P] [--turns N] [--hold MS] [--gap MS]\n"
                                 "                      [--connect-wait MS] [--token T] [--out speaker.pcm]\n");
            return false;
        }
    }
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    Args a;
    if (!parse(argc, argv, a)) return 2;
    link::netInit();

    // Connect, retrying while toy-sim starts (the firmware backs off the same way).
    link::SocketHandle s = link::kNoSocket;
    std::vector<uint8_t> leftover;
    std::string err;
    const uint64_t giveUp = steady() + static_cast<uint64_t>(a.connectWaitMs);
    Backoff backoff;
    while (steady() < giveUp) {
        s = link::tcpConnect(a.host, a.port, 1000, err);
        if (s != link::kNoSocket) {
            if (link::ws::clientHandshake(s, a.host + ":" + std::to_string(a.port), kDefaultLinkPath, 2000, err,
                                          leftover))
                break;
            link::closeSocket(s);
            s = link::kNoSocket;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(std::min<uint32_t>(backoff.next(12345), 1000)));
    }
    if (s == link::kNoSocket) {
        std::fprintf(stderr, "toy-front-host: no laptop at %s:%u (%s)\n", a.host.c_str(), a.port, err.c_str());
        return 1;
    }
    link::Connection conn(s, true, std::move(leftover), a.host);

    FrontConfig cfg;
    cfg.device = "front-host";
    cfg.fw = "host";
    cfg.token = a.token;
    Playout playout;
    FrontSession session(cfg, playout);
    FrontScreen screen(cfg.display, 2);
    std::vector<uint16_t> fb;
    FILE* out = a.out.empty() ? nullptr : std::fopen(a.out.c_str(), "wb");

    const uint64_t t0 = steady();
    session.connected(0);
    uint64_t nextAudio = 0, nextFrame = 0, frames = 0, micSamples = 0, heardSamples = 0;
    double phase = 0;
    int turn = 0;
    uint64_t nextSqueeze = 1500, releaseAt = 0;
    bool holding = false, sawWelcome = false;
    int eyes = 0, speakerStarts = 0;
    const uint64_t endAt = 1500 + static_cast<uint64_t>(a.turns) * (a.holdMs + a.gapMs) + 3000;

    for (;;) {
        const uint64_t now = steady() - t0;
        if (now > endAt || !conn.open()) break;

        link::ws::Message m;
        while (conn.poll(m)) {
            if (m.op == link::ws::Opcode::Binary) {
                session.receiveBinary(m.data.data(), m.data.size(), now);
            } else if (m.op == link::ws::Opcode::Text) {
                const std::string t = m.text();
                if (t.find("\"eye\"") != std::string::npos) ++eyes;
                if (t.find("\"start\"") != std::string::npos) ++speakerStarts;
                session.receiveText(t, now);
            }
        }
        if (!sawWelcome && session.welcomed()) {
            sawWelcome = true;
            std::fprintf(stderr, "front: welcomed by %s\n", session.laptopName().c_str());
        }

        // Scripted squeezes, like a child holding the screen.
        if (sawWelcome && turn < a.turns && !holding && now >= nextSqueeze) {
            session.input(Input::SqueezeDown, now);
            holding = true;
            releaseAt = now + static_cast<uint64_t>(a.holdMs);
        }
        if (holding && now >= releaseAt) {
            session.input(Input::SqueezeUp, now);
            holding = false;
            ++turn;
            nextSqueeze = now + static_cast<uint64_t>(a.gapMs);
        }

        // 20 ms audio tick: speaker pull and mic capture, in real time.
        while (now >= nextAudio) {
            int16_t spk[kAudioFrameSamples];
            heardSamples += playout.pull(spk, kAudioFrameSamples);
            if (out) std::fwrite(spk, sizeof(int16_t), kAudioFrameSamples, out);
            int16_t mic[kAudioFrameSamples];
            for (auto& x : mic) {
                x = static_cast<int16_t>(6000 * std::sin(phase));
                phase += 2 * 3.14159265358979 * 300 / 16000;
            }
            const auto f = session.micFrame(mic, kAudioFrameSamples);
            if (!f.empty()) {
                conn.sendBinary(f);
                micSamples += kAudioFrameSamples;
            }
            nextAudio += 20;
        }

        Readings r;
        r.battery = 90;
        r.tempC = 35.0f;
        r.rssi = -50;
        session.tick(now, r);
        std::string text;
        while (session.nextText(text)) conn.sendText(text);

        if (now >= nextFrame) {
            screen.draw(fb, session, playout, now);
            ++frames;
            nextFrame = now + 50;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    conn.close();
    if (out) std::fclose(out);
    std::fprintf(stderr, "front_summary welcomed=%d turns=%d mic_samples=%llu heard_samples=%llu eye_messages=%d "
                "speaker_streams=%d frames=%llu bad_messages=%u underruns=%u\n",
                sawWelcome ? 1 : 0, turn, static_cast<unsigned long long>(micSamples),
                static_cast<unsigned long long>(heardSamples), eyes, speakerStarts,
                static_cast<unsigned long long>(frames), session.badMessages(), playout.stats().underruns);
    return sawWelcome && turn == a.turns ? 0 : 1;
}
