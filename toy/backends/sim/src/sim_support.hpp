// Options, event scripts, audio sources/sinks and screenshots shared by the
// windowed and headless simulator. No SDL here.
#pragma once

#include <cstdint>
#include <fstream>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "sim_board.hpp"
#include "toy/hal/hal.hpp"

namespace toy::sim {

// ---------------------------------------------------------------- options
enum class MicMode { Device, Tone, Wav, Silence };

struct Options {
    hal::DisplayInfo display{240, 240, hal::DisplayShape::Round};
    int scale = 2;
    uint32_t sampleRate = 16000;
    uint8_t volumePercent = 70;  // --volume; sent to a linked board too
    bool headless = false;
    // The window: the page shared with the browser simulator (sim_ui_server.hpp), or the SDL one.
    bool classicWindow = false;
    uint16_t uiPort = 8770;      // on this computer only; 0 = any
    bool openPage = true;        // --no-open: serve the page, open it yourself
    uint64_t durationMs = 0;  // 0: until quit (headless defaults to script end + 1 s)
    MicMode mic = MicMode::Device;
    std::string micWav;
    float toneHz = 440.0f;
    std::string speakerWav;  // record everything the speaker plays
    std::string script;
    std::string screenshot;  // headless: PNG of the last frame
    std::string storageDir = ".toy-sim";
    std::string cameraJpeg;
    bool muteAudioOut = false;  // windowed: do not open the PC speaker
    bool printStatus = false;
    // Brain: the introduction scenario (default) or parrot (no brain).
    std::string brain = "intro";
    std::string lang = "ru";
    std::string voice = "auto";  // auto | system | babble | none | a voice id (--list-voices)
    std::string ttsDir;          // default: .toy-sim/tts (see toy/tools/get-tts.*)
    bool listVoices = false;     // print the voices and exit
    std::string say;             // speak this with the chosen voice and exit
    std::string sing;            // sing this song (number in --lang's list, or "list") and exit
    std::string singer = "auto"; // auto: the DiffSinger voicebank if present | voice: the speaking voice
    bool singerSet = false;
    std::string singDir;         // default: .toy-sim/sing/Chiaki (see toy/tools/get-sing.*)
    float singGender = 0.0f;
    bool pitchSet = false;       // --pitch given
    int pitch = 0;               // semitones for every voice (saved, like the voice)
    bool forgetProfile = false;
    std::string stt = "auto";  // auto | sherpa | tinyasr | typed
    std::string sttDir;        // default: .toy-sim/stt (see toy/tools/get-stt.*)
    // LLM understanding of the child (sim_llm.hpp): auto = use the providers
    // whose keys are found (window default), off = offline rules only
    // (headless default, so CI stays deterministic).
    std::string llm = "auto";
    std::string llmOrder;      // "groq,cloudflare,openrouter,gemini,llamacpp,ollama" (default)
    std::string llmLocal = "auto";  // auto | off | URL of an OpenAI-compatible local server
    std::string secrets;       // secrets file (default: setup-secrets.local.ps1 found upwards)
    // Marks to the hosted simulator's D1 database (sim_cloud_marks.hpp):
    // auto = on in the window, off headless (tests and CI stay offline).
    std::string cloudMarks = "auto";
    // --perf-log: load, turn times and model requests into <storage>/perf (sim_perf.hpp).
    std::string perfLog = "auto";
    std::string cloudSecrets = "cloud-secrets.local.env";  // relative to the working folder
    std::string cloudDb;       // D1 database id; "" = the file's D1_DATABASE_ID, else smart-toy-sim
    bool exportMarks = false;  // send the saved marks (from --storage) to the D1 database once and exit
    std::string exportState;   // write the toy's state to this file and exit
    std::string importState;   // take the state in this file and exit
    bool importAsIfNow = false;  // --import-dates now
    bool showMemory = false;   // print what the toy remembers about the child and exit
    std::string band;          // pin the age band ("3-4"; "auto" follows the age again); "" leaves it
    std::string face = "plush";  // plush | classic (G in the window)
    std::string faceGallery;     // write every mood and mouth shape to this PNG and exit
    // Device mode (docs/protocols/front-link-v1.md): an ESP32 front end is the
    // toy's mic, speaker, face and buttons; toy-sim is everything else.
    bool device = false;
    // --scenarios: plays written conversations against chosen models and exits (sim_scenarios.hpp).
    std::string scenarios;       // all | list | ids separated by commas
    std::string scenarioFile;    // another scenarios.json; "": the built-in ones
    bool listModels = false;            // --list-models
    std::string scenarioLlm = "script";  // "gemini,groq/openai/gpt-oss-20b,toy,script"
    std::string scenarioOut;     // folder for the records; "": <storage>/runs
    int scenarioRepeat = 1;
    bool scenarioEveryTurn = false, scenarioPatient = false;
    std::string scenarioOff = "mark";  // mark | written | ask: a reply that leaves the story
    uint32_t seed = 0;           // --seed: varied jokes and wordings in a headless run
    std::string now;             // --now: pretend it is this local time ("2026-12-23T08:10")
    bool calm = false;           // --calm: the character has no idle life (character.hpp)
    // --hands-free on|off: songs listen without a squeeze in their gaps (ADR 0009).
    // Default on in the window, off headless (scripts squeeze for every answer).
    bool handsFree = true;
    bool handsFreeSet = false;
    // --duplex on|off: talk without a squeeze, listening while the toy talks (ADR 0011).
    // Default on in the window when there is speech recognition, off headless.
    bool duplex = true;
    bool duplexSet = false;
    float echoDb = -100.0f;      // headless --echo DB: the speaker is heard by the microphone this loud
    bool noDevice = false;       // --no-device: a window does not offer itself to devices
    uint16_t devicePort = 8765;
    std::string deviceToken;     // pairing token the device must send in hello
    std::string deviceName;      // shown on the device (default: this PC's name)
    std::string deviceStyle = "eye";  // face style asked of the device (eye = the minion eye)
    bool deviceDiscovery = true; // UDP beacon on port 47800
    bool deviceFollowDisplay = true;  // the window takes the device's panel size
    bool deviceLaptopSpeaker = false; // the toy's voice plays on this PC, not on the device
    // With --laptop-speaker the voice crosses a simulated Wi-Fi link and device
    // speaker buffer first (sim_link_sim.hpp), unless --no-link-sim.
    bool linkSim = true;
    uint32_t linkLatencyMs = 40;
    uint32_t linkJitterMs = 20;
    uint32_t linkStallsPerMin = 2;
};

// Parses argv. On error or --help, prints to stderr/stdout and returns nullopt
// with exitCode set.
std::optional<Options> parseOptions(int argc, char** argv, int& exitCode);
void printUsage(const char* prog);

struct Preset {
    const char* name;
    hal::DisplayInfo display;
    const char* description;
};
const std::vector<Preset>& presets();

// ----------------------------------------------------------------- script
// Lines: "<when> <command> [arg]". '#' starts a comment. <when> is one of
//   1500        absolute milliseconds from start
//   +300        300 ms after the previous line fired
//   idle+800    800 ms after the toy is next idle (done speaking or thinking)
// Scripts that use only absolute times may list lines in any order. Commands: squeeze_down, squeeze_up,
// squeeze <hold_ms>, stop, mute_on, mute_off, shutter_close, shutter_open,
// tap, long_press, shake, pickup (touch and motion gestures, character.hpp),
// battery <pct>, temp <celsius>, charging <0|1>, shape <round|rect>,
// resize <WxH>, screenshot <file.png>, quit, child <words…>: the child
// squeezes, says the words (simulated recognition) and lets go; and, for the
// grown-up, mark <reason>[|note[|better line]] (marks the toy's last line,
// feedback.hpp) and band <2|3-4|5-6|7-8|9-10|auto> (pins the age band).
// Without a squeeze (--duplex on, ADR 0011): speaking+N and listening+N wait
// for the toy to start a new line, or to open the window
// after one, and then that long; over <ms> [words…]: the child makes a
// voice for that long, and the recogniser gets these words; voice_wav <file>: a real one.
enum class When : uint8_t { At, AfterPrevious, WhenIdle, WhenSpeaking, WhenListening };

struct ScriptEvent {
    uint64_t atMs;  // At: absolute time; otherwise the delay
    std::string command;
    std::string arg;
    When when = When::At;
};

class Script {
public:
    bool load(const std::string& path, std::string& error);
    // Returns events due at or before now, in order. toyIdle: the toy is idle
    // (for idle+N lines).
    std::vector<ScriptEvent> due(uint64_t nowMs, bool toyIdle = true, bool speaking = false, bool listening = false);
    // Absolute time of the last line (0 if the script has relative lines).
    uint64_t lastMs() const;
    bool empty() const { return events_.empty(); }
    bool finished() const { return next_ >= events_.size(); }

private:
    std::vector<ScriptEvent> events_;
    size_t next_ = 0;
    uint64_t lastFiredMs_ = 0;
    bool idleArmed_ = false;
    bool leftState_ = true;  // speaking+N, listening+N: the toy did something else since the last event
    uint64_t idleSinceMs_ = 0;
};

// Applies one scripted or interactive command to the board. Returns false for
// "quit". Unknown commands set error.
bool applyCommand(SimBoard& sim, const std::string& command, const std::string& arg, std::string& error);

// How long a simulated child holds the squeeze while saying text.
uint64_t childHoldMs(const std::string& text);

// ---------------------------------------------------------- audio helpers
bool readWav(const std::string& path, uint32_t wantRate, std::vector<int16_t>& out, std::string& error);

class WavWriter {
public:
    bool open(const std::string& path, uint32_t rate);
    void write(const int16_t* s, size_t n);
    void close();
    ~WavWriter() { close(); }
    uint64_t samples() const { return samples_; }

private:
    std::ofstream f_;
    uint32_t rate_ = 16000;
    uint64_t samples_ = 0;
};

// Produces microphone samples for Tone / Wav / Silence modes, paced by time.
class MicSource {
public:
    MicSource(MicMode mode, uint32_t rate, float toneHz, std::vector<int16_t> wav = {});
    // Feeds the samples for elapsedMs into the mic (only while it is started).
    void pump(SimMic& mic, uint64_t nowMs);
    // A room for headless runs (ADR 0011). What the speaker plays comes back
    // 80 ms later, db louder (negative: quieter) and coloured by a few reflections.
    void setEcho(float db);
    void played(const int16_t* samples, size_t n);
    // The child talks from now on, whether or not the microphone is open.
    void say(std::vector<int16_t> voice);
    static std::vector<int16_t> syllables(uint32_t ms, uint32_t rate);

private:
    MicMode mode_;
    uint32_t rate_;
    float toneHz_;
    std::vector<int16_t> wav_;
    uint64_t lastMs_ = 0;
    uint64_t lastStart_ = 0;
    double phase_ = 0;
    size_t wavPos_ = 0;
    double carry_ = 0;
    std::vector<int16_t> voice_;
    size_t voicePos_ = 0;
    float echo_ = 0.0f;           // 0: none
    std::vector<float> room_;     // ring: sound on its way to the microphone
    size_t roomWrite_ = 0, roomRead_ = 0;
};

// ------------------------------------------------------------ screenshots
// Writes the frame as PNG, with pixels outside a round panel shown dark grey.
bool writePng(const std::string& path, const std::vector<uint16_t>& rgb565, int w, int h, hal::DisplayShape shape,
              uint8_t brightness);

// A sheet of the face in every mood, expression and mouth shape, one tile per
// panel of this size, labelled (--face-gallery). For design review.
// msPerFrame: average time to draw one plush frame on this PC.
// eye: the goggle eye's moods, expressions and panels instead of the plush face's.
bool writeFaceGallery(const std::string& path, const hal::DisplayInfo& tile, double* msPerFrame = nullptr,
                      bool eye = false);

// True if (x, y) is a lit pixel on a panel of this shape.
bool insidePanel(int x, int y, int w, int h, hal::DisplayShape shape);

}  // namespace toy::sim
