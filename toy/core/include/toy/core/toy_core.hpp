// The portable toy core (ADR 0001): reflexes and device behaviour that must
// work offline and fit on an ESP32. Depends on the HAL only.
//
// It covers squeeze-to-talk capture, playback (half duplex, or listening while
// it talks when the brain asks for it, ADR 0011), physical stop, mic
// mute, thermal and battery rest, dimming and eye animation. Finished turns go
// to a BrainLink (brain_link.hpp) and its replies are played and shown. With
// no brain the toy plays each turn back ("parrot" mode).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "toy/core/brain_link.hpp"
#include "toy/core/character.hpp"
#include "toy/core/duplex_ear.hpp"
#include "toy/core/eyes_renderer.hpp"
#include "toy/core/goggle_eye.hpp"
#include "toy/core/plush_face.hpp"
#include "toy/core/scene_renderer.hpp"
#include "toy/core/voice_detector.hpp"
#include "toy/hal/hal.hpp"

namespace toy::core {

enum class Mode : uint8_t { Idle, Listening, Thinking, Speaking, Resting };

const char* toString(Mode m);

struct CoreConfig {
    uint32_t maxCaptureMs = 10000;  // capture limit for one turn
    uint32_t minCaptureMs = 300;    // shorter squeezes are ignored
    float hotEnterC = 50.0f;        // rest above this temperature
    float hotExitC = 45.0f;         // resume below this temperature
    uint8_t lowBatteryPercent = 5;  // rest at or below this charge
    uint32_t dimAfterMs = 30000;    // dim the eyes after this long idle
    uint8_t dimPercent = 10;
    uint8_t volumePercent = 70;
    uint32_t frameIntervalMs = 33;  // ~30 fps eye animation
    uint32_t calmFrameIntervalMs = 0;  // while nothing but a slow glance moves (0: frameIntervalMs)
    uint32_t pictureEvery = 1;  // draw one frame in this many; the others move the toy but nobody sees them (headless runs)
    uint32_t answerTimeoutMs = 9000;   // after a question, tell the brain nobody answered
    uint32_t thinkingTimeoutMs = 20000;  // give up waiting for a reply
    FaceStyle face = FaceStyle::Plush;   // which face art to draw
    uint32_t moodLingerMs = 3500;        // the reply's mood stays this long after it is said
    int eyeRenderScale = 1;              // goggle eye: 2 draws a quarter of the pixels (466x466 on an ESP32-S3)
    CharacterConfig character;           // idle moods, bits, tiredness (character.hpp)
    bool giggleSound = true;             // a tap giggles out loud, not only on the face
    uint32_t statusPageMs = 8000;        // a long press shows the status page this long
    float quietLevel = 0.12f;            // a long press with the voice below this is not a turn
    // Hands-free listening in a song's gap (ADR 0009 step 1): no squeeze needed.
    bool handsFree = true;               // false: wait for a squeeze as before (no real mic)
    uint32_t handsFreeStartMs = 2000;    // no voice by then: nobody answered
    uint32_t handsFreeEndQuietMs = 700;  // the child went quiet this long: the turn is over
    VoiceDetectorConfig voice;           // what counts as voice and as singing
    // Singing together (ADR 0009 step 2): the toy listens while it sings and
    // turns its voice down while the child sings, back up when they stop.
    bool together = true;          // false: a together song is sung at full voice, mic closed
    float duckGain = 0.2f;         // the toy's voice while the child sings (about -14 dB)
    float softGain = 0.55f;        // coming back in: softly first
    uint32_t voiceRampMs = 120;    // how fast the voice turns down or up
    uint32_t aheadMs = 60;         // audio queued ahead of the speaker in a together song
    uint32_t echoCheckMs = 400;    // the toy's own sound measured this long before the first note
    float echoMarginDb = 8.0f;     // the child must be this much louder than the toy's predicted echo
    // Listening while the toy talks (ADR 0011).
    bool duplex = true;              // false: the mic is closed while the toy talks
    uint32_t talkAheadMs = 120;      // audio queued ahead, so that a stop or a lower voice is heard soon
    float overMarginDb = 6.0f;       // the child must be this much louder than what is left of the toy's own voice
    uint32_t noticeMs = 80;          // a voice this long: the toy lowers its own
    float falseAlarmDb = 3.0f;       // and this much more after each sound with no words in it,
    float falseAlarmMaxDb = 12.0f;   // up to this; every real word takes one step back
    float overGain = 0.35f;          // to this
    uint32_t interruptMs = 350;      // a voice this long over a phrase: the toy falls silent and listens
    uint32_t interruptPauseMs = 120; // and this long in the pause between two phrases
    uint32_t shortWordQuietMs = 450; // a shorter one is over after this much quiet
    uint32_t prerollMs = 500;        // kept from before the voice was noticed
    uint32_t noMicMs = 700;        // no mic samples this long while playing: sing alone
};

struct CoreStatus {
    Mode mode = Mode::Idle;
    Expression expression = Expression::Neutral;
    bool muted = false;
    bool shutterClosed = false;
    bool dimmed = false;
    bool motorEnabled = true;
    float earDegrees = 45.0f;
    uint32_t turns = 0;            // persisted turn counter
    uint32_t capturedSamples = 0;  // in the current or last turn
    uint64_t framesDrawn = 0;
    float mouthOpen = 0.0f;        // 0..1, how open the drawn mouth is
    float mouthWide = 0.5f;        // 0 a round "o" .. 1 a wide "ee"
    float hearLevel = 0.0f;        // 0..1, how loud the child is while the toy listens
    Mood mood = Mood::Neutral;     // the last reply's mood
    float moodLevel = 0.0f;        // how strongly the face shows it now (0..1)
    FaceStyle face = FaceStyle::Plush;
    FacePanel panel = FacePanel::Face;  // what the goggle eye shows instead of itself
    bool awaitingAnswer = false;   // the toy asked something and waits for a squeeze
    uint32_t replies = 0;          // replies received from the brain
    std::string caption;           // what the toy said last
    DisplayScene scene;            // what the display shows besides the eyes
    bool hasAccent = false;        // the eyes are tinted (the child's favourite colour)
    uint32_t accentRgb = 0;        // 0xRRGGBB
    // What the face shows now: the reply's mood or the character's (character.hpp).
    Mood faceMood = Mood::Neutral;
    float faceMoodLevel = 0.0f;
    bool hasLook = false;          // the character directs the gaze now
    float lookX = 0.0f;
    float lookY = 0.0f;
    Bit bit = Bit::None;           // the character's bit playing now
    float bitPhase = 0.0f;         // how far through it, 0..1
    Drives drives;                 // energy, boredom, joy, excitement
    bool giggling = false;         // the speaker plays a giggle, not a reply
    uint32_t taps = 0;             // taps the toy has felt
    bool handsFree = false;        // listening without a squeeze (a song's gap)
    float songBeat = -1.0f;        // beats into the line being sung (goes on in its gap); -1: no song
    VoiceKind heard = VoiceKind::Silent;  // the last capture: silent, sang or spoke
    uint32_t handsFreeWindows = 0;  // hands-free windows opened
    uint32_t handsFreeSilent = 0;   // of them, ended with nobody singing
    // Singing together (ADR 0009 step 2).
    bool together = false;          // a together song is playing
    bool togetherListening = false; // and the mic is open while it plays
    float voiceGain = 1.0f;         // the toy's singing voice now (0..1)
    bool childSinging = false;      // the child's voice is heard now
    bool echoMeasured = false;
    float echoDb = 0.0f;            // the toy's sound coming back into the mic, relative
    // Listening while the toy talks (ADR 0011).
    bool duplex = false;            // the mic is open while the toy talks
    bool childOver = false;         // and the child is talking over it now
    bool lineCut = false;           // it fell silent in the middle of a line, which may still go on
    uint32_t interruptions = 0;     // times the toy fell silent for the child
    uint32_t shortWords = 0;        // short words said over it, judged by the brain
    uint32_t wentOn = 0;            // times it carried on with a cut line
    float echoRemovedDb = 0.0f;     // how much of its own voice was taken out of the mic
    float echoLeftDb = 0.0f;        // what was left, against what was played
    int echoDelayMs = 0;
    TogetherReport lastTogether;    // the last together song
    uint32_t togetherSongs = 0;
};

class ToyCore {
public:
    // brain may be null: then every turn is played back (parrot mode).
    explicit ToyCore(hal::Board& board, CoreConfig config = {}, BrainLink* brain = nullptr);

    void begin();
    // The brain was given another memory: whatever is going on ends, and it
    // opens the conversation anew.
    void beginAgain();
    // Call often (every few ms). Never blocks.
    void tick();

    const CoreStatus& status() const { return status_; }
    // Switch the face art (the simulator's G key, --face).
    void setFaceStyle(FaceStyle s) { cfg_.face = s; status_.face = s; }
    // False: someone else draws the toy (a 3D character on a PC), so the face is
    // not drawn or presented. Moods, mouth and bits in status() go on.
    void setFaceShown(bool shown) { faceShown_ = shown; }
    // Show a mood for a while without a reply (the simulator's F7 preview).
    void showMood(Mood m, uint32_t forMs);
    // Play one of the character's bits now (the simulator's preview key).
    void playBit(Bit b) { character_.play(b, b_.clock.nowMs()); }
    // The character's idle life on or off (off: the plain idle of before).
    void setLively(bool on) { character_.setLively(on); }
    // Listening while it talks, from the next line on.
    void setDuplex(bool on) { cfg_.duplex = on; }
    const Character& character() const { return character_; }
    // Panels (the goggle eye; other faces ignore them). Info shows the toy's
    // status (battery, temperature, mode, turns, uptime, mic) plus the lines
    // set with setInfoLines; Text shows the text from showText, or what the
    // toy said last. forMs 0: until changed. A squeeze or a rest returns to the eye.
    void showPanel(FacePanel p, uint32_t forMs = 0);
    void showText(const std::string& utf8, uint32_t forMs = 0);
    // An information page from elsewhere (the laptop's sysinfo message): shown
    // in the Info panel instead of the toy's own status.
    void showPage(const std::string& title, std::vector<std::string> lines, uint32_t forMs = 0);
    // Extra status lines from the board or the backend (Wi-Fi, the link to the brain).
    void setInfoLines(std::vector<std::string> lines) { infoLines_ = std::move(lines); }
    // How much audio must wait in the speaker's queue while the toy listens as
    // it talks: more for a speaker behind a network link.
    void setTalkAhead(uint32_t ms) { cfg_.talkAheadMs = ms; }
    // Last frame drawn, width*height RGB565 (for tests and screenshots).
    const std::vector<uint16_t>& frame() const { return frame_; }

private:
    void handleInput(const hal::InputEvent& ev, uint64_t now);
    void giggle(uint64_t now);
    void startListening(uint64_t now);
    void startHandsFree(uint64_t now);
    void endHandsFreeSilent(uint64_t now);
    void startTogether(BrainReply& reply, uint64_t now);
    void pumpTogether(uint64_t now);
    void endTogether(bool finished);
    float playedDb(size_t heardPos) const;
    void finishListening(uint64_t now);
    // Listening while the toy talks (ADR 0011).
    void openEar();
    void closeEar();
    bool hearOver();                 // mic -> own voice removed -> capture_ and detector_
    void pumpEar(uint64_t now);
    void holdLine();                 // stop talking, remember where to go on
    void interrupt(uint64_t now);
    void goOn(uint64_t now);
    size_t heardPos() const;
    bool questionHeardAt(size_t pos) const;  // most of the last phrase was said
    void startSpeaking(uint64_t now);
    void applyReply(BrainReply& reply, uint64_t now);
    void pumpBrain(uint64_t now);
    void silenceAll();
    void updatePower(uint64_t now);
    void pumpMic(uint64_t now);
    bool collectMic();  // true when the capture limit is reached
    void pumpSpeaker(uint64_t now);
    void updateEar(uint64_t now);
    void drawEyes(uint64_t now);
    void fillInfo(EyePose& pose, uint64_t now);
    void wake(uint64_t now);
    void setMotor(float degrees);
    uint32_t msToSamples(uint32_t ms) const;

    hal::Board& b_;
    CoreConfig cfg_;
    CoreStatus status_;
    BrainLink* brain_;
    FaceRenderer& face();
    EyesRenderer classic_;
    PlushFaceRenderer plush_;
    GoggleEyeRenderer eye_;
    bool faceShown_ = true;
    FacePanel panel_ = FacePanel::Face;
    uint64_t panelUntilMs_ = 0;  // 0: no end
    std::string panelText_;
    std::vector<std::string> infoLines_;
    bool pageSet_ = false;  // Info shows pageTitle_/pageLines_, not the status
    std::string pageTitle_;
    std::vector<std::string> pageLines_;
    float hearLevel_ = 0.0f;
    float capturePeak_ = 0.0f;   // loudest the child was in this capture (0..1)
    bool longPress_ = false;     // a long press came during this squeeze
    Character character_;
    uint32_t giggleN_ = 0;
    SceneRenderer sceneRenderer_;
    std::vector<uint16_t> frame_;
    std::vector<int16_t> capture_;
    std::vector<int16_t> playback_;
    bool hasAccent_ = false;
    uint16_t accent_ = 0;
    uint32_t accentRgb_ = 0;
    Mood mood_ = Mood::Neutral;
    uint64_t moodUntilMs_ = 0;
    uint64_t answerDeadlineMs_ = 0;
    uint32_t answerWaitMs_ = 0;  // for the reply being said (BrainReply::answerTimeoutMs)
    uint64_t thinkingSinceMs_ = 0;
    size_t playPos_ = 0;
    uint32_t sampleRate_ = 16000;
    uint64_t lastActivityMs_ = 0;
    uint64_t lastFrameMs_ = 0;
    uint32_t frames_ = 0;  // drawn or not (CoreConfig::pictureEvery)
    bool calm_ = false;  // the last frame showed nothing that moves fast
    uint64_t nextBlinkMs_ = 0;
    uint64_t mutedFlashUntilMs_ = 0;
    float speechLevel_ = 0.0f;
    float speechBrightness_ = 0.5f;  // 0 dark/round .. 1 bright/wide sound
    float speechHiss_ = 0.0f;        // 0..1 hissing sound ("s", "ш"): show the teeth
    float mouthTeeth_ = 0.0f;
    float mouthOpen_ = 0.0f;
    bool begun_ = false;
    VoiceDetector detector_;
    bool handsFree_ = false;        // the open mic is a hands-free window
    bool handsFreeNext_ = false;    // open one when the reply being said ends
    uint32_t handsFreeStartMs_ = 0;
    uint64_t handsFreeSinceMs_ = 0;
    // Singing together (ADR 0009 step 2).
    struct Together {
        bool on = false;
        bool listening = false;
        std::vector<int16_t> main;   // the reply's pcm (speech, tune)
        std::vector<int16_t> vocal;  // the toy's voice, mixed in with gain
        std::vector<SungNoteSpan> sung;
        size_t span = 0;             // first span not yet over
        uint32_t beatMs = 600;
        enum class Phase : uint8_t { Lead, Ducked, Soft } phase = Phase::Lead;
        float target = 1.0f;
        float gain = 1.0f;           // at the write position
        uint64_t startedMs = 0;
        uint64_t softSinceMs = 0;
        uint64_t lastVoiceMs = 0;
        bool childOn = false;
        size_t micSamples = 0;
        double frameEnergy = 0.0;    // the mic frame being collected
        size_t frameFill = 0;
        std::vector<float> echoDiffs;  // mic dB minus played dB, while measuring
        bool measuring = true;
        float echoDb = 0.0f;
        uint64_t lastTickMs = 0;
        TogetherReport report;
    } tg_;
    DuplexEar ear_;
    struct Ear {
        bool on = false;
        bool childOn = false;
        bool interrupted = false;   // the capture began over the toy's talk
        bool questionHeard = false;
        size_t micSamples = 0;
        uint64_t openedMs = 0;
        float gain = 1.0f;          // the toy's voice at the write position
        float target = 1.0f;
    } over_;
    float extraDb_ = 0.0f;          // CoreConfig::falseAlarmDb, added up
    bool judging_ = false;          // the brain has something said over the toy
    bool duplexLine_ = false;       // the reply being said listens as it goes
    std::vector<PhraseSpan> phrases_;
    // A line cut off by the child, in case it was nothing.
    struct Held {
        bool on = false;
        std::vector<int16_t> pcm;
        std::vector<PhraseSpan> phrases;
        size_t from = 0;
        bool awaiting = false;
        bool handsFreeNext = false;
    } held_;
    uint32_t endQuietMs_ = 0;
    uint32_t listenAfterMs_ = 0;
    bool idleWindow_ = false;       // the open window follows a statement: silence is fine
    std::vector<SungSpan> song_;    // of the reply being said (BrainReply::song)
    float songBeatAt(uint64_t now) const;
};

}  // namespace toy::core
