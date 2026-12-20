// The device side of front link v1 (docs/protocols/front-link-v1.md).
//
// The ESP32 front end is the simulator's face, ears and voice: the toy core
// and the brain stay on the laptop. This class is everything the device does
// with the link that is not hardware: it builds hello/status/pong/input/
// speaker_status, applies eye/scene/caption/sysinfo/mic/speaker/volume/motor/
// led messages, keeps the three local reflexes (stop flushes the speaker at
// once, the face animates between messages, local status screens without a
// laptop) and packs microphone frames.
//
// Portable C++17 with no platform headers, so it is unit-tested on the laptop
// and compiled unchanged into the ESP-IDF firmware. Call everything except
// the Playout from one task; the Playout is shared with the speaker task.
#pragma once

#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#include "toy/core/brain_link.hpp"
#include "toy/core/eyes_renderer.hpp"
#include "toy/front/gestures.hpp"
#include "toy/front/playout.hpp"
#include "toy/hal/hal.hpp"

namespace toy::front {

constexpr uint16_t kAudioFrameSamples = 320;  // 20 ms at 16 kHz
constexpr uint8_t kAudioKindPcm16 = 1;
constexpr uint8_t kFlagFirst = 0x01;
constexpr uint8_t kFlagLast = 0x02;

struct AudioHeader {
    uint8_t kind = kAudioKindPcm16;
    uint8_t flags = 0;
    uint16_t seq = 0;
};
void writeHeader(const AudioHeader& h, uint8_t out[4]);
bool readHeader(const uint8_t* data, size_t len, AudioHeader& h);

struct FrontConfig {
    std::string device = "front";        // "front-3a9f": shown to the laptop
    std::string fw = "0.1.0";
    std::string token;                   // pairing token, empty = none
    std::string board = "waveshare-esp32-s3-touch-amoled-1.75";
    hal::DisplayInfo display{466, 466, hal::DisplayShape::Round};
    std::vector<std::string> styles{"eye", "plush", "classic"};  // compiled-in face renderers
    std::string defaultStyle = "eye";
    uint32_t sampleRate = 16000;
    bool fullDuplex = true;
    std::vector<std::string> caps{"touch", "speaker", "mic2"};
    uint32_t statusEveryMs = 5000;
    uint32_t speakerStatusEveryMs = 100;
    uint8_t maxVolume = 90;              // device cap for "volume"
};

// What the device knows about itself, sampled by the board.
struct Readings {
    int battery = -1;         // percent, -1 = unknown
    bool charging = false;
    float tempC = -1000.0f;   // below -273: unknown
    int rssi = 0;             // dBm, 0 = unknown
    int heapKb = -1;
    int psramKb = -1;
};

// Where the device is when there is no laptop session.
enum class LocalState : uint8_t { NoWifi, JoiningWifi, LookingForLaptop, Connecting, Linked };
const char* toString(LocalState s);

// Everything the screen shows; set by messages and by the local state.
struct FaceState {
    std::string style;
    core::Expression expression = core::Expression::Neutral;
    core::Mood mood = core::Mood::Neutral;
    float moodLevel = 0.0f;
    bool hasLook = false;
    float lookX = 0.0f, lookY = 0.0f;
    bool hasAccent = false;
    uint32_t accentRgb = 0;
    bool dim = false;
    bool muted = false;  // the laptop asks for the muted marker
    bool panelOff = false;
    int brightness = 80;
    core::DisplayScene scene;
    std::string caption;
    // A text page over the face (sysinfo or the device's own info page).
    std::string pageTitle;
    std::vector<std::string> pageLines;
    bool pageShown = false;
    uint64_t pageUntilMs = 0;  // 0 = until the next eye/scene
};

struct MotorCommand {
    std::string id = "ear";
    bool off = false;     // release ("all" on stop or link loss)
    float degrees = 90;
    uint32_t ms = 0;      // ramp time
};

struct LedCommand {
    std::string id;
    uint32_t rgb = 0;
    uint32_t ms = 0;
};

class FrontSession {
public:
    FrontSession(FrontConfig cfg, Playout& playout);

    // ---- link events (from the WebSocket task, via the app loop)
    void connected(uint64_t nowMs);     // queues hello
    void disconnected(uint64_t nowMs);  // mic off, speaker flushed, motors off
    void receiveText(const std::string& json, uint64_t nowMs);
    void receiveBinary(const uint8_t* data, size_t len, uint64_t nowMs);

    // ---- local events
    void setLocalState(LocalState s, const std::string& line = "");
    // A physical input. Stop flushes the speaker here, before anything is sent.
    void input(Input kind, uint64_t nowMs);
    // The device's own info page (BOOT long-press).
    void showPage(const std::string& title, const std::vector<std::string>& lines, uint64_t untilMs);
    void tick(uint64_t nowMs, const Readings& r);

    // ---- outputs, drained by the app loop
    bool nextText(std::string& out);
    bool nextMotor(MotorCommand& out);
    bool nextLed(LedCommand& out);
    // A volume the laptop asked for (already capped), or -1.
    int takeVolume();
    // The mic should run (laptop turned it on, not muted, session up).
    bool micWanted() const { return linked_ && micOn_ && !localMute_; }
    // Packs captured samples (up to kAudioFrameSamples) into one binary frame.
    // Empty when the mic is not wanted.
    std::vector<uint8_t> micFrame(const int16_t* pcm, size_t n);

    // ---- state for the screen and the info page
    const FaceState& face() const { return face_; }
    LocalState localState() const { return local_; }
    const std::string& localLine() const { return localLine_; }
    bool linked() const { return linked_; }
    bool welcomed() const { return welcomed_; }
    const std::string& laptopName() const { return laptopName_; }
    // Last error code from the laptop ("busy", "bad_token" ...), cleared on welcome.
    const std::string& lastError() const { return lastError_; }
    // How long to wait before reconnecting after the last error (0 = backoff as usual).
    uint32_t retryHintMs() const { return lastError_ == "busy" ? 8000 : 0; }
    uint64_t rttMs() const { return rttMs_; }
    uint32_t micFramesSent() const { return micFrames_; }
    uint32_t badMessages() const { return badMessages_; }

private:
    void send(std::string json);
    void stopEverything();
    void sendStatus(uint64_t nowMs, const Readings& r);

    FrontConfig cfg_;
    Playout& playout_;
    FaceState face_;
    LocalState local_ = LocalState::JoiningWifi;
    std::string localLine_;
    bool linked_ = false;
    bool welcomed_ = false;
    bool micOn_ = false;
    bool micFirst_ = false;
    bool localMute_ = false;
    uint16_t micSeq_ = 0;
    uint32_t micFrames_ = 0;
    std::string laptopName_;
    std::string lastError_;
    uint64_t rttMs_ = 0;
    uint32_t badMessages_ = 0;
    int volume_ = -1;
    std::deque<std::string> out_;
    std::deque<MotorCommand> motors_;
    std::deque<LedCommand> leds_;
    uint64_t lastStatusMs_ = 0;
    bool statusSent_ = false;
    Readings lastReadings_;
    uint64_t lastSpeakerStatusMs_ = 0;
    bool speakerWasActive_ = false;
};

// Reconnect delays: 0.5, 1, 2, 4, 8 s (cap), +-20 % jitter.
class Backoff {
public:
    uint32_t next(uint32_t random);  // random: any 32-bit value
    void reset() { step_ = 0; }

private:
    int step_ = 0;
};

// "#rrggbb" -> 0xRRGGBB.
bool parseRgb(const std::string& s, uint32_t& out);

}  // namespace toy::front
