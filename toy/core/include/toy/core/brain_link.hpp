// The core's view of the brain (ADR 0001, option D).
//
// Behaviour (dialogue, scenarios, memory, ASR/TTS) lives in the brain, not in
// the core. The core only hands over finished turns and plays the replies it
// gets back. Each call here maps onto one P01 message, so the same core can
// talk to an in-process brain today and to a brain over WebSocket later:
//
//   begin()     -> hello            (the toy woke up and is ready to talk)
//   turn()      -> turn.begin / audio frames / turn.end (+ hands_free, sang)
//   noAnswer()  -> event "no_answer" (the child did not answer a question)
//   stopped()   -> stop             (physical stop: drop pending replies)
//   poll()      <- reply.start / reply.audio / reply.end (+ display scene)
//
// Implementations must not block: poll() returns false until a reply is ready.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace toy::core {

// What the display shows besides the eyes. The core draws it for any panel
// size and shape; the brain only says what, never where.
enum class SceneKind : uint8_t {
    Eyes,       // just the eyes
    Caption,    // eyes plus a big word (a name)
    Number,     // eyes plus a big number and that many dots (age)
    Colour,     // the whole panel in a colour, with its name
    Celebrate,  // confetti and a caption
};

const char* toString(SceneKind k);

// How the toy feels while it says a reply. The brain picks it (from the LLM's
// "mood" or from the scenario); the core shows it on the face while the toy
// talks and for a few seconds after, then relaxes to neutral.
enum class Mood : uint8_t { Neutral, Happy, Excited, Sad, Surprised, Curious, Sleepy, Caring };
constexpr int kMoodCount = 8;

const char* toString(Mood m);
bool parseMood(const std::string& s, Mood& out);

struct DisplayScene {
    SceneKind kind = SceneKind::Eyes;
    std::string text;  // UTF-8 caption, may be empty
    int number = 0;
    uint32_t rgb = 0;  // 0xRRGGBB for Colour
};

// A sung stretch of a reply's audio: beat 0 is at startMs.
struct SungSpan {
    uint32_t startMs = 0;
    uint32_t endMs = 0;
    float bpm = 100.0f;
};

// Where the toy's voice sings a note in a song sung together (ADR 0009 step
// 2), in samples of BrainReply::pcm.
struct SungNoteSpan {
    uint32_t start = 0;
    uint32_t end = 0;
    bool lineStart = false;
};

// How a song sung together went, for the brain (and the logs).
struct TogetherReport {
    bool listened = false;   // the mic heard while the toy played (else it sang alone)
    float echoDb = 0.0f;     // how loud the toy's own sound came back into the mic, relative
    bool echoMeasured = false;
    uint32_t childSangMs = 0;  // how long the child's voice was heard
    uint32_t ducks = 0;        // times the toy turned its voice down for the child
    uint32_t joins = 0;        // times it came back in when the child stopped
    bool finished = true;      // false: stopped early (stop, squeeze, mute)
};

struct BrainReply {
    std::vector<int16_t> pcm;  // speech at the core's sample rate; may be empty
    std::string caption;       // the words being said (subtitles, logs)
    DisplayScene scene;
    bool expectAnswer = false;  // the toy asked a question and waits for a squeeze
    bool hasAccent = false;     // tint the eyes (the child's favourite colour)
    uint32_t accentRgb = 0;
    Mood mood = Mood::Neutral;  // the face while this reply is said
    uint32_t answerTimeoutMs = 0;  // with expectAnswer: how long to wait (0: CoreConfig::answerTimeoutMs)
    // With expectAnswer: open the mic by itself when the reply ends, no squeeze
    // (a song's gap, ADR 0009). If no voice starts within handsFreeStartMs the
    // toy tells the brain nobody answered at once. Cores that cannot listen
    // hands-free ignore it and wait for a squeeze as usual.
    bool handsFree = false;
    uint32_t handsFreeStartMs = 0;  // 0: CoreConfig::handsFreeStartMs
    // A song sung together (ADR 0009 step 2): the toy's voice apart from pcm,
    // the same length, mixed in by the core with a gain it lowers while the
    // child sings and raises when the child stops. Empty: none.
    std::vector<int16_t> vocal;
    std::vector<SungNoteSpan> sung;  // where vocal has notes
    uint32_t beatMs = 600;
    std::vector<SungSpan> song;     // where the pcm is sung or hummed, in order: the face keeps time
};

// What the core noticed about a turn's audio besides the samples.
struct TurnInfo {
    bool handsFree = false;  // heard without a squeeze, in a hands-free window
    bool sang = false;       // the voice held notes: singing, not speech (voice_detector.hpp)
    uint32_t voiceMs = 0;    // how much of the capture was voice
};

class BrainLink {
public:
    virtual ~BrainLink() = default;
    virtual const char* name() const = 0;
    virtual void begin() = 0;
    virtual void turn(const std::vector<int16_t>& pcm, uint32_t sampleRate) = 0;
    // The same turn with what the core noticed; by default the info is dropped.
    virtual void turn(const std::vector<int16_t>& pcm, uint32_t sampleRate, const TurnInfo& info) {
        (void)info;
        turn(pcm, sampleRate);
    }
    virtual void noAnswer() = 0;
    virtual void stopped() = 0;
    virtual bool poll(BrainReply& out) = 0;
    // A song sung together ended (event "together").
    virtual void together(const TogetherReport& report) { (void)report; }
};

}  // namespace toy::core
