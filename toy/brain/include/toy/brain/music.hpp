// Singing with the toy's own voice (docs/research/singing-games.md §3).
//
// Songs are written as notes with syllables. To sing, the toy's speaking
// voice says each syllable on its own, and the syllable is put onto its note:
// the vowel is re-pitched and stretched with TD-PSOLA (pitch-synchronous
// overlap-add), so formants stay where the voice has them and the note is a
// steady sung pitch; consonants keep their own length and land just before
// the beat. A soft tone plays the melody underneath, so the tune is heard
// even when a syllable comes out rough. "Humming" a tune is the tone alone.
//
// Plain C++17 on 16-bit PCM, no engine involved, so it runs wherever the
// brain runs (the simulator, the browser, a Linux board, the house).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "toy/brain/speech.hpp"
#include "toy/brain/text.hpp"

namespace toy::brain {

// One note of a song. midi < 0 is a rest.
struct Note {
    int midi = -1;
    float beats = 1.0f;
    std::string syl;    // the syllable as written (for captions)
    std::string say;    // what the voice is asked to say (often = syl)
    bool wordEnd = true;  // the word ends after this syllable
    bool gap = false;     // the child's part in "finish the line"
    bool slot = false;    // filled in at play time (a name)
    bool lineEnd = false; // the last note of a song's line (songs.hpp sets it)
};

// A line in the song notation: tokens separated by spaces,
//   syllable:pitch:beats   e.g.  Twin-:C4:1  kle=kull:C4:1  *star:G4:2
// "-" at the end of a syllable: the word goes on; "=x": the voice says x;
// "*" in front: the gap the child fills; "{name}": a slot; pitch "R": a rest
// (syllable "_"); "_" inside a syllable is a space ("С_днём" on one note). Pitches: C4, F#4, Bb3 (C4 = MIDI 60). Bad tokens are skipped.
std::vector<Note> parseNotes(const std::string& line);
int parsePitch(const std::string& s);  // -1 if not a pitch
double midiHz(double midi);

// The words of some notes ("Twinkle twinkle little star"); gap syllables as
// "..." when hideGap.
std::string lyrics(const std::vector<Note>& notes, bool hideGap = false);

// Splits a word into syllables: one vowel group each, a single consonant
// between vowels starts the next syllable ("Маша" -> "Ма", "ша").
std::vector<std::string> splitSyllables(const std::string& word);

// Replaces the slot notes with the syllables of `text` (a name): one
// syllable per note while they last; more syllables than notes split the
// last note, fewer join the remaining notes onto the last syllable.
std::vector<Note> fillSlot(const std::vector<Note>& notes, const std::string& text);

// One piece of a performance.
struct SongPart {
    enum class Kind : uint8_t { Speak, Sing, Hum };
    Kind kind = Kind::Speak;
    std::string text;         // Speak
    std::vector<Note> notes;  // Sing, Hum
    float bpm = 100.0f;
    int transpose = 0;        // semitones
    float gain = 1.0f;        // 0.6 for a lullaby
    bool accompany = true;    // Sing: the melody's tone softly underneath
    // Sing: sung together with the child (ADR 0009 step 2). The voice goes to
    // its own track (Together::vocal) so the toy can turn it down while the
    // child sings; the tune plays louder in the main track to keep time.
    bool together = false;
};
using Performance = std::vector<SongPart>;

SongPart speakPart(std::string text);
SongPart singPart(std::vector<Note> notes, float bpm, int transpose = 0, float gain = 1.0f);
SongPart togetherPart(std::vector<Note> notes, float bpm, int transpose = 0);
SongPart humPart(std::vector<Note> notes, float bpm, int transpose = 0, float gain = 1.0f);

// The melody as a soft tone (sine with a few harmonics, quick attack, gentle
// release). level: peak amplitude, 0..1.
std::vector<float> toneMelody(const std::vector<Note>& notes, float bpm, int transpose, uint32_t rate, float level);

// One spoken syllable sung at hz for `seconds` (vowel length, not counting
// the consonants before it). onsetSamples: how much of the result comes
// before the vowel, so the caller can put the vowel on the beat.
std::vector<float> singSyllable(const std::vector<int16_t>& speech, uint32_t rate, double hz, double seconds,
                                size_t& onsetSamples, bool vibrato);

// Cuts speech of `n` syllables into syllables: one loudness peak of voiced
// sound per syllable, cuts at the quietest point between two peaks. Peaks
// need a clear dip between them unless `loose`. Empty if it does not find n.
std::vector<std::vector<int16_t>> cutSyllables(const std::vector<int16_t>& pcm, uint32_t rate, size_t n,
                                               bool loose = false);

// Groups a part's sung notes into phrases: a song's line each, cut at a
// word after 10 syllables if longer. Indices into notes.
std::vector<std::vector<size_t>> phrases(const std::vector<Note>& notes);

// Where the toy's voice sings in a performance with a together part: one
// window per sung note, in samples of the performance's audio.
struct SungWindow {
    uint32_t start = 0;
    uint32_t end = 0;
    int midi = -1;           // the note, transposed
    bool lineStart = false;  // the first note of a song's line
};

// The voice of the together parts, apart from the rest (ADR 0009): the core
// mixes it in with a gain it changes while the song plays.
struct Together {
    std::vector<int16_t> vocal;  // same length as the performance audio; empty: no together part
    std::vector<SungWindow> notes;
    uint32_t beatMs = 600;
    bool empty() const { return vocal.empty(); }
};

// One note for a singing synthesizer (sing_phonemes.hpp makes them): its
// phonemes (consonants before the vowel are sung just before the beat, the
// ones after it before the next note), none for a note that carries on the
// vowel before it, and its pitch.
struct SungNote {
    std::vector<std::string> phonemes;
    float midi = 60.0f;
    float ms = 500.0f;
};

// A singing synthesizer (DiffSinger in the simulator): sings a phrase of
// sung notes (sing_phonemes.hpp) in its own voice. Works like a Voice:
// start, then poll until ready.
class Singer {
public:
    virtual ~Singer() = default;
    virtual const char* name() const = 0;
    virtual bool sings(Lang lang) const = 0;
    virtual void start(const std::vector<SungNote>& notes, uint32_t sampleRate) = 0;
    // True once done. pcm empty on failure; lead: samples before the first
    // note's beat (consonants sung ahead of it).
    virtual bool poll(std::vector<int16_t>& pcm, size_t& lead) = 0;
    virtual void cancel() = 0;
};

// Renders a Performance with a Voice: speech parts as they are, sung parts
// a phrase at a time: the voice says the phrase's words naturally ("Ты
// гори, гори, звезда"), the speech is cut into syllables (cutSyllables) and
// each is put on its note. A neural voice takes about as long for a phrase
// as for one syllable, and joined words sound more natural. If the cut
// fails, the phrase's syllables are asked for one at a time. Phrases and
// syllables are kept for the next performances while the voice stays the
// same, so a song's next round comes quicker. With a Singer that sings the
// language, sung phrases come from the Singer instead (the speaking voice
// is the fallback if it fails). Works like a Voice: start, then poll until ready.
class Performer {
public:
    explicit Performer(Voice& voice) : voice_(voice) {}
    void setSinger(Singer* singer) { singer_ = singer; }
    // Who sings the language of the last start().
    const char* singerName() const { return useSinger() ? singer_->name() : voice_.name(); }
    void start(const Performance& p, Lang lang, uint32_t rate);
    bool poll(std::vector<int16_t>& pcm);
    // After poll returned true: the voice of the together parts, if any
    // (then the pcm from poll holds everything else).
    const Together& together() const { return together_; }
    void cancel();
    bool busy() const { return active_; }
    // Where the finished audio is sung or hummed; beat 0 of each line is at startMs.
    struct Span {
        uint32_t startMs = 0;
        uint32_t endMs = 0;
        float bpm = 100.0f;
    };
    const std::vector<Span>& spans() const { return spans_; }

private:
    struct Job {
        enum class Kind : uint8_t { Speech, Phrase, Syllable, Sung } kind;
        std::string text;
        size_t index = 0;  // Speech: which speech part
        std::string key;   // Phrase: its store key
        std::vector<std::string> says;  // Phrase: its syllables, for one at a time
        std::vector<SungNote> sung;     // Sung: what the singer sings
        std::string phraseKey;          // Sung: the phrase, for the speaking voice if the singer fails
    };
    struct Sung {
        std::string key;
        std::vector<int16_t> pcm;
        size_t lead = 0;
    };
    void next();
    void take(const Job& job, std::vector<int16_t> pcm, size_t lead = 0);
    std::string key(const std::string& syl) const;
    std::vector<int16_t> assemble();
    Together together_;
    std::vector<Span> spans_;

    Voice& voice_;
    Singer* singer_ = nullptr;
    bool singing_ = false;  // asked_ is for the singer, not the voice
    Performance perf_;
    Lang lang_ = Lang::Ru;
    uint32_t rate_ = 16000;
    bool active_ = false;
    bool asked_ = false;
    std::vector<Job> jobs_;  // still to say, in order
    std::vector<std::vector<int16_t>> speech_;  // per Speak part
    std::string cacheVoice_;
    std::vector<std::pair<std::string, std::vector<int16_t>>> syllables_;  // key -> speech
    std::vector<std::pair<std::string, std::vector<std::vector<int16_t>>>> phrases_;  // key -> its syllables
    const std::vector<int16_t>* syllable(const std::string& syl) const;
    const std::vector<std::vector<int16_t>>* phrase(const std::string& key) const;
    std::string phraseKey(const std::vector<Note>& notes, const std::vector<size_t>& idx, std::string* text) const;
    std::vector<Sung> sung_;  // sung phrases, by key (the singer's name and the notes)
    std::string sungKey(const std::vector<SungNote>& notes) const;
    const Sung* sungPhrase(const std::string& key) const;
    bool useSinger() const;
};

}  // namespace toy::brain
