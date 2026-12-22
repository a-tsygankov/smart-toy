// The toy's character: what makes it feel alive between and around turns.
//
// The brain decides what the toy says and how it feels while it says it
// (BrainReply::mood). Everything else that makes a creature look alive lives
// here, in the core, so it works offline and on every board:
//
//   - drives that change slowly: energy (tiredness), boredom, joy and
//     excitement. Turns and awake time tire the toy, dozing rests it;
//     happy replies and taps cheer it up, sad ones bring it down;
//   - an idle mood from those drives: a tired toy looks sleepy, a cheered-up
//     one keeps a little smile, a bored one looks around for company;
//   - short "bits" of behaviour: giggle, yawn, look around, wiggle for
//     attention, sigh, startle, dizzy, double blink. Idle bits come every
//     7 to 16 s, picked by the drives; reactions (giggle on a tap, dizzy on a
//     shake or too many taps, startle on being picked up) come at once;
//   - reactions to the child: an expectant look while it waits for an answer,
//     and a "go on?" tilt when the child holds the toy but stays silent.
//
// The character only says how the face should look (CharacterLook); ToyCore
// blends it with the reply's mood and the mode's expression. It never blocks
// a turn: a squeeze always starts listening. Deterministic for a given seed
// and clock, portable C++17, no allocation per frame.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "toy/core/brain_link.hpp"

namespace toy::core {

enum class Bit : uint8_t {
    None,
    Giggle,       // a tap: happy squint and a shake of the gaze (and a giggle sound, from the core)
    Yawn,         // tired: the lids sink, then pop open
    LookAround,   // bored or curious: left, right, back
    Wiggle,       // bored: excited bounce, "play with me"
    Sigh,         // very bored: a small sad droop
    Startle,      // picked up: wide eyes
    Dizzy,        // shaken, or tapped too many times: the gaze circles
    DoubleBlink,  // a quick double blink
};
constexpr int kBitCount = 9;

const char* toString(Bit b);
bool parseBit(const std::string& s, Bit& out);

struct CharacterConfig {
    bool lively = true;              // false: no idle moods, bits or drives (the old plain idle)
    uint32_t bitMinGapMs = 7000;     // idle bits come every 7..16 s
    uint32_t bitMaxGapMs = 16000;
    uint32_t boredAfterMs = 12000;   // boredom starts rising after this long alone ...
    uint32_t boredFullMs = 40000;    // ... and is full here
    float awakeMinutes = 45.0f;      // awake time that takes energy from full to empty
    float energyPerTurn = 0.02f;     // each conversation turn tires a little more
    float restMinutes = 4.0f;        // dozing (dimmed) or resting refills it in this long
    uint32_t tapWindowMs = 6000;     // taps closer than this make a series
    uint8_t tapsToDizzy = 5;         // the fifth tap in a series makes the toy dizzy
    uint32_t silentListenMs = 1500;  // held but silent this long: the "go on?" look
};

// What the core is doing, handed to the character every frame.
struct Situation {
    bool idle = false;
    bool listening = false;
    bool speaking = false;
    bool thinking = false;
    bool resting = false;
    bool dimmed = false;
    bool awaitingAnswer = false;  // the toy asked a question and waits
    bool replyMood = false;       // a reply's mood is on the face now
    float hearLevel = 0.0f;       // loudness of the child while listening (0..1)
};

struct Drives {
    float energy = 1.0f;      // 1 fresh .. 0 exhausted
    float boredom = 0.0f;     // 0 .. 1
    float joy = 0.0f;         // -1 sad .. 1 cheerful, drifts back to 0
    float excitement = 0.0f;  // 0 .. 1, fades within seconds
};

// How the character wants the face to look this frame.
struct CharacterLook {
    Mood mood = Mood::Neutral;
    float moodLevel = 0.0f;
    bool hasLook = false;  // the character directs the gaze (else the core's idle drift)
    float lookX = 0.0f;
    float lookY = 0.0f;
    float blink = 0.0f;    // extra lid closing 0..1 (yawn, double blink)
    Bit bit = Bit::None;   // the bit playing now
    float bitPhase = 0.0f; // how far through it, 0..1
    bool reaction = false; // the bit answers the child (tap, shake): it wins over the reply's mood
};

class Character {
public:
    explicit Character(CharacterConfig cfg = {}, uint32_t seed = 0x5EEDu);

    const CharacterConfig& config() const { return cfg_; }
    void setLively(bool on) { cfg_.lively = on; }

    // Events from the core.
    void squeezed(uint64_t now);
    // A tap. Returns the bit it set off: Giggle, or Dizzy on the tapsToDizzy-th
    // tap of a series (None when not lively).
    Bit tapped(uint64_t now);
    void shaken(uint64_t now);
    void pickedUp(uint64_t now);
    void replied(Mood m, uint64_t now);
    void turnDone(uint64_t now);
    // Play a bit now (the simulator's preview key, tests).
    void play(Bit b, uint64_t now);

    // Advance drives and idle bits. Call once per frame.
    void update(uint64_t now, const Situation& s);
    CharacterLook look(uint64_t now) const;

    const Drives& drives() const { return d_; }
    Bit bit() const { return bit_; }
    uint32_t tapsInSeries() const { return taps_; }
    // Very tired: the core lets the toy doze off sooner.
    bool sleepy() const { return cfg_.lively && d_.energy < 0.2f; }
    // How long a blink lasts, in ms: slower when tired.
    uint32_t blinkMs() const;

private:
    uint32_t rand();
    Bit pickIdleBit();
    void interact(uint64_t now);
    static uint32_t duration(Bit b);

    CharacterConfig cfg_;
    Drives d_;
    Situation s_;
    uint32_t rng_;
    bool started_ = false;
    uint64_t lastMs_ = 0;
    uint64_t lastInteractionMs_ = 0;
    Bit bit_ = Bit::None;
    uint64_t bitStartMs_ = 0;
    uint64_t nextBitMs_ = 0;  // 0: not scheduled
    uint32_t taps_ = 0;
    uint64_t lastTapMs_ = 0;
    uint64_t listenSinceMs_ = 0;
    uint64_t lastHeardMs_ = 0;
    bool wasListening_ = false;
};

// A short synthetic giggle ("hee-hee-hee"), PCM16 mono at sampleRate. pitch
// 1.0 is the base; a series of taps giggles higher. Varies with seed.
void synthGiggle(std::vector<int16_t>& out, uint32_t sampleRate, uint32_t seed, float pitch = 1.0f);

}  // namespace toy::core
