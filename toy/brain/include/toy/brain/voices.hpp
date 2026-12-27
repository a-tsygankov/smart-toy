// The toy's voice as a setting: which voices exist, which one speaks each
// language, and a Voice that speaks with the chosen one.
//
// The choice belongs to the brain, not to the core (ADR 0001): the parent app
// will list the voices and pick one through P01 (`voices.list`,
// `settings.set voice.ru=<id>`), the simulator does the same with its V/F4
// keys and --voice flag. Backends only register the voices they can run.
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "toy/brain/profile.hpp"
#include "toy/brain/speech.hpp"
#include "toy/brain/text.hpp"

namespace toy::brain {

struct VoiceInfo {
    std::string id;       // stable and saved in the settings: "piper-irina", "supertonic-F1"
    std::string name;     // for people: "Ирина", "Supertonic F1"
    std::string engine;   // "Piper", "Supertonic 3", "Windows", "babble"
    std::string gender;   // "female", "male" or ""
    bool ru = false;
    bool en = false;
    std::string licence;  // short note on the voice's licence (engine, weights, data)
    std::string model;    // what runs it, for people: model folder, Windows voice token or program
    // It reads plain text and guesses where Russian words are stressed, so it
    // gets spokenText(). Voices with a stress dictionary (Piper through
    // eSpeak, tiny-voca-ru) must not: a stress mark breaks them.
    bool guessesStress = false;

    bool speaks(Lang l) const { return l == Lang::Ru ? ru : en; }
    bool multilingual() const { return ru && en; }
    std::string label() const;  // "Ирина (Piper)"
};

// The text for a voice that guesses stress: the few Russian words such voices
// were measured to stress wrongly ("со́жми") respelled so that they come out
// right. Only for the voice: captions, marks and memories keep the real text.
std::string spokenText(const std::string& text, Lang lang);

// The chosen voice id for each language (empty means "the default") and the
// character's pitch, applied to every voice.
struct VoiceSettings {
    static constexpr int kDefaultPitch = 3;  // semitones: slightly cartoonish
    static constexpr int kMinPitch = -4;
    static constexpr int kMaxPitch = 12;

    std::string ru;
    std::string en;
    int pitch = kDefaultPitch;  // semitones up (+) or down (-); 0 = the voice as it is

    std::string& forLang(Lang l) { return l == Lang::Ru ? ru : en; }
    const std::string& forLang(Lang l) const { return l == Lang::Ru ? ru : en; }
    // "voice.ru=<id>" / "voice.en=<id>" / "voice.pitch=<n>" lines; unknown keys are ignored.
    std::string serialize() const;
    static VoiceSettings parse(const std::string& text);
};

// A named voice setup a grown-up saved to come back to: the voice for each
// language and the pitch (the simulator's Ctrl+V voice studio keeps a list).
struct VoiceFavourite {
    std::string name;  // tabs and line breaks become spaces
    std::string ru;
    std::string en;
    int pitch = VoiceSettings::kDefaultPitch;
};

// One favourite per line: "name<TAB>ru id<TAB>en id<TAB>pitch". Lines that do
// not parse are skipped; the pitch is clamped to the VoiceSettings range.
std::string serializeFavourites(const std::vector<VoiceFavourite>& list);
std::vector<VoiceFavourite> parseFavourites(const std::string& text);

// A Voice that speaks with the voice chosen for the reply's language. Voices
// are registered with a factory and created the first time they speak, so a
// long list of neural voices costs nothing until one is picked.
class VoiceBox : public Voice {
public:
    using Factory = std::function<std::unique_ptr<Voice>()>;

    // store: where the settings live (nullptr: not saved).
    explicit VoiceBox(ProfileStore* store = nullptr);

    void add(VoiceInfo info, Factory make);
    const std::vector<VoiceInfo>& voices() const { return infos_; }
    const VoiceInfo* find(const std::string& id) const;
    // Voices that speak this language, in registration order.
    std::vector<const VoiceInfo*> voicesFor(Lang l) const;

    // Reads the saved settings (unknown ids are kept: the voice may come back
    // once its files are downloaded again).
    void load();
    const VoiceSettings& settings() const { return settings_; }

    // The voice that speaks this language: the chosen one if it is registered
    // and speaks it, otherwise the first registered voice that does. Null if
    // none does (the box then babbles).
    const VoiceInfo* current(Lang l) const;

    // Chooses a voice. A voice that speaks both languages is chosen for both,
    // so the toy keeps one character. Returns false (and changes nothing) if
    // the id is unknown or the voice cannot speak l. save: write the settings.
    bool select(Lang l, const std::string& id, bool save = true);
    // Chooses the next (step 1) or previous (step -1) voice for l, wrapping.
    const VoiceInfo* cycle(Lang l, int step, bool save = true);
    // Sets the pitch shift in semitones, clamped to kMinPitch..kMaxPitch;
    // returns the value set. Applies from the next thing the toy says.
    int setPitch(int semitones, bool save = true);
    int pitch() const { return settings_.pitch; }

    // The current choice (the voice each language speaks with now, and the
    // pitch) under a name.
    VoiceFavourite favourite(const std::string& name) const;
    // Makes a favourite the current choice. A language whose saved voice is
    // not registered here (or cannot speak it) keeps its current voice; the
    // pitch always applies. Returns false if neither voice could be used.
    bool apply(const VoiceFavourite& fav, bool save = true);

    // Voice: speaks with current(lang).
    const char* name() const override { return name_.c_str(); }
    void start(const std::string& text, Lang lang, uint32_t sampleRate) override;
    bool poll(std::vector<int16_t>& pcm) override;
    void cancel() override;

    // The voice object for an id (created on first use); null if unknown.
    Voice* instance(const std::string& id);

private:
    struct Entry {
        Factory make;
        std::unique_ptr<Voice> voice;
    };

    void persist();

    ProfileStore* store_;
    std::vector<VoiceInfo> infos_;
    std::vector<Entry> entries_;
    VoiceSettings settings_;
    BabbleVoice babble_;
    Voice* active_ = nullptr;  // the voice working on the last start()
    uint32_t activeRate_ = 16000;
    std::string name_ = "babble";
};

}  // namespace toy::brain
