// Tests of the singing games (docs/research/singing-games.md): the song
// notation, syllables and slots, the singing voice (pitch and timing), the
// catalogue, song requests, and the games through the companion.
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "toy/brain/introduction.hpp"
#include "toy/brain/music.hpp"
#include "toy/brain/sing_phonemes.hpp"
#include "toy/brain/songs.hpp"
#include "toy/brain/speech.hpp"

using namespace toy;
using brain::Lang;

namespace {

int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::fprintf(stderr, "  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                          \
        }                                                                        \
    } while (0)

#define CHECK_EQ(a, b)                                                                    \
    do {                                                                                  \
        const auto& va = (a);                                                             \
        const auto& vb = (b);                                                             \
        if (!(va == vb)) {                                                                \
            std::fprintf(stderr, "  FAIL %s:%d: %s == %s\n", __FILE__, __LINE__, #a, #b); \
            ++failures;                                                                   \
        }                                                                                 \
    } while (0)

bool contains(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }

constexpr uint32_t kRate = 16000;
constexpr double kPi = 3.14159265358979323846;

// The pitch of a stretch of audio by autocorrelation, in Hz.
double pitchOf(const std::vector<float>& x, size_t from, size_t len) {
    // Normalised autocorrelation; the shortest lag close to the best one
    // (a period's multiples correlate as well).
    const int minLag = kRate / 800, maxLag = kRate / 80;
    std::vector<double> r(maxLag + 1, 0.0);
    double best = 0.0;
    for (int lag = minLag; lag <= maxLag; ++lag) {
        double c = 0.0, e0 = 0.0, e1 = 0.0;
        for (size_t i = 0; i < len; ++i) {
            c += x[from + i] * x[from + i + static_cast<size_t>(lag)];
            e0 += x[from + i] * x[from + i];
            e1 += x[from + i + static_cast<size_t>(lag)] * x[from + i + static_cast<size_t>(lag)];
        }
        r[lag] = c / std::sqrt(e0 * e1 + 1e-12);
        best = std::max(best, r[lag]);
    }
    for (int lag = minLag + 1; lag < maxLag; ++lag)
        if (r[lag] >= 0.9 * best && r[lag] >= r[lag - 1] && r[lag] >= r[lag + 1]) return static_cast<double>(kRate) / lag;
    return 0.0;
}

// A fake spoken syllable: a hiss, then a voiced vowel at `hz` with a gently
// falling pitch, like speech.
std::vector<int16_t> fakeSyllable(double hz, double seconds) {
    std::vector<int16_t> out;
    uint32_t noise = 12345;
    for (size_t i = 0; i < kRate / 20; ++i) {  // 50 ms of "s"
        noise = noise * 1103515245u + 12345u;
        out.push_back(static_cast<int16_t>(static_cast<int>((noise >> 16) & 0x7FF) - 1024));
    }
    double phase = 0.0;
    const size_t n = static_cast<size_t>(seconds * kRate);
    for (size_t i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / n;
        phase += 2 * kPi * hz * (1.0 - 0.08 * t) / kRate;
        const double env = std::sin(kPi * std::min(1.0, t * 1.1));
        const double v = 0.6 * std::sin(phase) + 0.3 * std::sin(2 * phase) + 0.15 * std::sin(3 * phase);
        out.push_back(static_cast<int16_t>(9000.0 * env * v));
    }
    return out;
}

void testNotation() {
    CHECK_EQ(brain::parsePitch("C4"), 60);
    CHECK_EQ(brain::parsePitch("A4"), 69);
    CHECK_EQ(brain::parsePitch("Bb3"), 58);
    CHECK_EQ(brain::parsePitch("F#4"), 66);
    CHECK_EQ(brain::parsePitch("H4"), -1);
    CHECK(std::fabs(brain::midiHz(69) - 440.0) < 1e-9);

    const auto n = brain::parseNotes("Twin-:C4:1 kle=kul:C4:1 _:R:0.5 *star:G4:2 С_днём:G4:0.75 {name}:B4:1 bad");
    CHECK_EQ(n.size(), size_t(6));
    if (n.size() == 6) {
        CHECK(!n[0].wordEnd && n[1].wordEnd);
        CHECK_EQ(n[1].syl, std::string("kle"));
        CHECK_EQ(n[1].say, std::string("kul"));
        CHECK_EQ(n[2].midi, -1);
        CHECK(n[3].gap && n[3].midi == 67 && n[3].beats == 2.0f);
        CHECK_EQ(n[4].syl, std::string("С днём"));
        CHECK(n[5].slot && n[5].syl.empty());
    }
    const auto line = brain::parseNotes("Twin-:C4:1 kle:C4:1 lit-:A4:1 tle:A4:1 *star:G4:2");
    CHECK_EQ(brain::lyrics(line), std::string("Twinkle little star"));
    CHECK_EQ(brain::lyrics(line, true), std::string("Twinkle little ..."));
    // "-" after the spoken form also joins the word.
    const auto row = brain::parseNotes("Mer-:C5:0.5 ri-=ree:C5:0.5 ly=lee:C5:0.5");
    CHECK_EQ(brain::lyrics(row), std::string("Merrily"));
}

void testSyllablesAndSlots() {
    using V = std::vector<std::string>;
    CHECK(brain::splitSyllables("Маша") == V({"Ма", "ша"}));
    CHECK(brain::splitSyllables("Андрей") == V({"Ан", "дрей"}));
    CHECK(brain::splitSyllables("Катя") == V({"Ка", "тя"}));
    CHECK(brain::splitSyllables("Ольга") == V({"Оль", "га"}));
    CHECK(brain::splitSyllables("Лев") == V({"Лев"}));
    CHECK(brain::splitSyllables("Sasha") == V({"Sa", "sha"}));
    CHECK(brain::splitSyllables("Mike") == V({"Mike"}));

    const auto slot = brain::parseNotes("dear:C5:1 {name}:B4:1 {name}:A4:2");
    // Two syllables on two notes.
    auto two = brain::fillSlot(slot, "Маша");
    CHECK_EQ(two.size(), size_t(3));
    if (two.size() == 3) {
        CHECK_EQ(two[1].syl, std::string("Ма"));
        CHECK(!two[1].wordEnd && two[2].wordEnd && !two[2].slot);
        CHECK_EQ(two[2].midi, 69);
    }
    // One syllable holds both notes.
    auto one = brain::fillSlot(slot, "Лев");
    CHECK_EQ(one.size(), size_t(2));
    if (one.size() == 2) CHECK(one[1].beats == 3.0f);
    // Three syllables share the last note.
    auto three = brain::fillSlot(slot, "Наташа");
    CHECK_EQ(three.size(), size_t(4));
    if (three.size() == 4) {
        CHECK(three[2].beats == 1.0f && three[3].beats == 1.0f);
        CHECK_EQ(brain::lyrics(three), std::string("dear Наташа"));
    }
}

void testSingingVoice() {
    // A syllable spoken around 180 Hz, sung at E4 (330 Hz) for half a second.
    const auto spoken = fakeSyllable(180.0, 0.25);
    size_t onset = 0;
    const auto sung = brain::singSyllable(spoken, kRate, 329.63, 0.5, onset, false);
    CHECK(onset > kRate / 50);  // the hiss comes before the beat
    CHECK(sung.size() >= kRate / 2);
    if (sung.size() > onset + kRate / 2) {
        const double f = pitchOf(sung, onset + kRate / 10, 800);
        CHECK(std::fabs(f - 329.63) < 329.63 * 0.03);
        const double g = pitchOf(sung, onset + kRate * 4 / 10, 800);
        CHECK(std::fabs(g - 329.63) < 329.63 * 0.03);  // steady to the end: stretched, not looped short
    }
    // Lower than spoken works too.
    const auto low = brain::singSyllable(spoken, kRate, 130.81, 0.4, onset, false);
    if (low.size() > onset + kRate / 4) CHECK(std::fabs(pitchOf(low, onset + kRate / 10, 800) - 130.81) < 130.81 * 0.04);

    // The tone alone (humming) plays each note at its pitch.
    const auto tune = brain::parseNotes("a:C4:1 b:G4:1");
    const auto hum = brain::toneMelody(tune, 60.0f, 0, kRate, 0.3f);
    CHECK(hum.size() >= 2 * kRate);
    if (hum.size() >= 2 * kRate) {
        CHECK(std::fabs(pitchOf(hum, kRate / 4, 800) - 261.63) < 8.0);
        CHECK(std::fabs(pitchOf(hum, kRate + kRate / 4, 800) - 392.0) < 12.0);
    }
}

void testCutSyllables() {
    // Four syllables with short dips between them, as a voice says a phrase.
    std::vector<int16_t> pcm;
    for (int k = 0; k < 4; ++k) {
        const auto s = fakeSyllable(200.0 + 10 * k, 0.18);
        pcm.insert(pcm.end(), s.begin(), s.end());
        pcm.insert(pcm.end(), kRate / 40, 0);
    }
    CHECK_EQ(brain::cutSyllables(pcm, kRate, 4).size(), size_t(4));
    CHECK(brain::cutSyllables(pcm, kRate, 9).empty());

    const auto ph = brain::phrases(brain::songLine(brain::songs(Lang::En)[0], 0));
    CHECK_EQ(ph.size(), size_t(1));
    if (!ph.empty()) CHECK_EQ(ph[0].size(), size_t(7));
}

void testPerformer() {
    brain::BabbleVoice voice;
    brain::Performer p(voice);
    const auto& s = brain::songs(Lang::Ru)[0];
    const auto line = brain::songLine(s, 0);
    double beats = 0;
    for (const auto& n : line) beats += n.beats;
    p.start({brain::speakPart("Споём!"), brain::singPart(line, s.bpm), brain::humPart(line, s.bpm)}, Lang::Ru, kRate);
    std::vector<int16_t> pcm;
    int polls = 0;
    while (!p.poll(pcm) && ++polls < 1000) {
    }
    CHECK(polls < 1000);
    const double secs = pcm.size() / static_cast<double>(kRate);
    const double sungSecs = beats * 60.0 / s.bpm;
    CHECK(secs > 2 * sungSecs && secs < 2 * sungSecs + 4.0);  // speech + sung line + hummed line
    // The two melodies are reported with their first beats, so the face can keep time.
    CHECK_EQ(p.spans().size(), size_t(2));
    CHECK(p.spans()[0].startMs > 150 && p.spans()[0].endMs <= p.spans()[1].startMs);
    CHECK(std::fabs(p.spans()[1].endMs - p.spans()[1].startMs - sungSecs * 1000) < 700);
    CHECK(p.spans()[1].endMs <= secs * 1000 + 1 && p.spans()[0].bpm == s.bpm);
    int peak = 0;
    for (int16_t v : pcm) peak = std::max(peak, std::abs(static_cast<int>(v)));
    CHECK(peak > 3000);
    // Again: syllables come from the store, the result is the same length.
    std::vector<int16_t> again;
    p.start({brain::speakPart("Споём!"), brain::singPart(line, s.bpm), brain::humPart(line, s.bpm)}, Lang::Ru, kRate);
    while (!p.poll(again)) {
    }
    CHECK_EQ(again.size(), pcm.size());
}

std::string joinPh(const std::vector<std::string>& ph) {
    std::string s;
    for (const auto& p : ph) s += (s.empty() ? "" : " ") + p;
    return s;
}

void testSingPhonemes() {
    // Stress: the word list, ё, and the guess for names.
    CHECK_EQ(brain::russianStress("звезда"), 1);
    CHECK_EQ(brain::russianStress("Маша"), 0);
    CHECK_EQ(brain::russianStress("Алёна"), 1);
    CHECK_EQ(brain::russianStress("Андрей"), 1);
    CHECK_EQ(brain::russianStress("Злата"), 0);
    CHECK_EQ(brain::russianStress("Аркадий"), 2);  // not listed: ends in й, the last vowel
    CHECK_EQ(brain::russianStress("Аделина"), 2);  // not listed: ends in a vowel, the one before last
    CHECK_EQ(brain::russianStress("в"), -1);
    // Spelling rules: reduction, soft consonants, iotation, voicing.
    CHECK_EQ(joinPh(brain::wordPhonemes("звезда", Lang::Ru)), "ru/z ru/vj ru/E ru/z ru/d ru/a");
    CHECK_EQ(joinPh(brain::wordPhonemes("голубой", Lang::Ru)), "ru/g ru/A ru/l ru/u ru/b ru/o ru/j");
    CHECK_EQ(joinPh(brain::wordPhonemes("рожденья", Lang::Ru)), "ru/r ru/A ru/zh ru/dj ru/e ru/nj ru/j ru/A");
    CHECK_EQ(joinPh(brain::wordPhonemes("глазки", Lang::Ru)), "ru/g ru/l ru/a ru/s ru/kj ru/E");
    CHECK_EQ(joinPh(brain::wordPhonemes("шевелит", Lang::Ru)), "ru/sh ru/Y ru/vj ru/E ru/lj ru/i ru/t");
    CHECK_EQ(joinPh(brain::wordPhonemes("дождь", Lang::Ru)), "ru/d ru/o ru/sh ru/tj");
    CHECK_EQ(joinPh(brain::wordPhonemes("что", Lang::Ru)), "ru/sh ru/t ru/o");
    // English: the word list, then spelling rules; h is the shared "hh".
    CHECK_EQ(joinPh(brain::wordPhonemes("Twinkle", Lang::En)), "en/t en/w en/ih en/ng en/k en/ax en/l");
    CHECK_EQ(joinPh(brain::wordPhonemes("high", Lang::En)), "hh en/ay");
    CHECK_EQ(joinPh(brain::wordPhonemes("Jane", Lang::En)), "en/jh en/ey en/n");
    CHECK_EQ(joinPh(brain::wordPhonemes("Bob", Lang::En)), "en/b en/aa en/b");
    // The script decides: a Latin name in a Russian song is read the English way.
    CHECK_EQ(joinPh(brain::wordPhonemes("Sasha", Lang::Ru)), "en/s en/aa en/sh en/ax");

    // Notes: each vowel on its note, consonants before the beat, a preposition
    // joined to its word with its voicing ("С днём" -> z), a name in a slot.
    const auto& birthday = brain::songs(Lang::Ru)[1];
    auto line = brain::fillSlot(brain::songLine(birthday, 2), "Маша");
    auto idx = brain::phrases(line).front();
    auto sung = brain::sungNotes(line, idx, Lang::Ru, birthday.bpm, birthday.transpose);
    CHECK_EQ(sung.size(), idx.size());
    CHECK_EQ(joinPh(sung[0].phonemes), "ru/z ru/d ru/nj ru/o ru/m");
    CHECK_EQ(joinPh(sung[1].phonemes), "ru/r ru/A ru/zh");  // split as the song writes it: рож-день-я
    CHECK_EQ(joinPh(sung[2].phonemes), "ru/dj ru/e ru/nj");
    CHECK_EQ(joinPh(sung[3].phonemes), "ru/j ru/A");
    CHECK_EQ(joinPh(sung[4].phonemes), "ru/m ru/a");
    CHECK_EQ(joinPh(sung[5].phonemes), "ru/sh ru/A");
    CHECK(std::fabs(sung[0].midi - (67 - 5)) < 0.01f);
    CHECK(std::fabs(sung[0].ms - 0.75f * 60000.0f / birthday.bpm) < 1.0f);
    // "в ок-но": the preposition goes with the word on two notes.
    const auto& lullaby = brain::songs(Lang::Ru)[6];
    line = brain::songLine(lullaby, 2);
    idx = brain::phrases(line).front();
    sung = brain::sungNotes(line, idx, Lang::Ru, lullaby.bpm, 0);
    CHECK_EQ(joinPh(sung[5].phonemes), "ru/v ru/A ru/k");
    CHECK_EQ(joinPh(sung[6].phonemes), "ru/n ru/o");
    // Little words without stress, voicing on into them: "над домом", "вот же".
    const auto& star = brain::songs(Lang::Ru)[0];
    line = brain::songLine(star, 2);
    sung = brain::sungNotes(line, brain::phrases(line).front(), Lang::Ru, star.bpm, 0);
    CHECK_EQ(joinPh(sung[1].phonemes), "ru/n ru/A ru/d");
    CHECK_EQ(joinPh(sung[4].phonemes), "ru/n ru/A ru/t");
    line = brain::songLine(star, 3);  // "фонарик | голубой": each word keeps its own ending
    sung = brain::sungNotes(line, brain::phrases(line).front(), Lang::Ru, star.bpm, 0);
    CHECK_EQ(joinPh(sung[3].phonemes), "ru/rj ru/E ru/k");
    line = brain::songLine(star, 0);  // звёз-да
    sung = brain::sungNotes(line, brain::phrases(line).front(), Lang::Ru, star.bpm, 0);
    CHECK_EQ(joinPh(sung[5].phonemes), "ru/z ru/vj ru/E ru/z");
    CHECK_EQ(joinPh(sung[6].phonemes), "ru/d ru/a");
    CHECK_EQ(joinPh(brain::wordPhonemes("же", Lang::Ru)), "ru/zh ru/Y");
    // Fewer vowels than notes: the held vowel carries on, its end on the vowel's note.
    std::vector<brain::Note> held = brain::parseNotes("Moon:C4:1 _:D4:1");
    held[0].wordEnd = false;
    held[1].syl = held[1].say = "";
    sung = brain::sungNotes(held, {0, 1}, Lang::En, 100.0f, 0);
    CHECK_EQ(joinPh(sung[0].phonemes), "en/m en/uw en/n");
    CHECK(sung[1].phonemes.empty());
    // Every song's words are in the word lists or read by the rules without a gap.
    for (Lang l : {Lang::Ru, Lang::En})
        for (const auto& song : brain::songs(l))
            for (const auto& piece : brain::songPieces(song))
                for (const auto& ix : brain::phrases(piece)) {
                    const auto notes = brain::sungNotes(piece, ix, l, song.bpm, song.transpose);
                    CHECK(!notes.empty() && !notes.front().phonemes.empty());
                }
}

// A singer that answers at once with a tone per note (or fails when told).
class FakeSinger : public brain::Singer {
public:
    bool fail = false;
    int started = 0;
    const char* name() const override { return "fake-singer"; }
    bool sings(Lang) const override { return true; }
    void start(const std::vector<brain::SungNote>& notes, uint32_t rate) override {
        ++started;
        pcm_.clear();
        lead_ = rate / 5;  // 200 ms of consonants before the beat
        pcm_.assign(lead_, 0);
        if (fail) return;
        double phase = 0.0;
        for (const auto& n : notes) {
            const size_t len = static_cast<size_t>(n.ms * rate / 1000.0);
            for (size_t i = 0; i < len; ++i) {
                phase += 2 * kPi * brain::midiHz(n.midi) / rate;
                pcm_.push_back(static_cast<int16_t>(8000 * std::sin(phase)));
            }
        }
    }
    bool poll(std::vector<int16_t>& pcm, size_t& lead) override {
        pcm = fail ? std::vector<int16_t>{} : pcm_;
        lead = lead_;
        return true;
    }
    void cancel() override {}

private:
    std::vector<int16_t> pcm_;
    size_t lead_ = 0;
};

void testPerformerWithSinger() {
    brain::BabbleVoice voice;
    brain::Performer p(voice);
    FakeSinger singer;
    p.setSinger(&singer);
    const auto& s = brain::songs(Lang::Ru)[0];
    std::vector<brain::Note> notes;
    for (size_t i = 0; i < 2; ++i) {
        auto l = brain::songLine(s, i);
        notes.insert(notes.end(), l.begin(), l.end());
    }
    p.start({brain::singPart(notes, s.bpm)}, Lang::Ru, kRate);
    std::vector<int16_t> pcm;
    while (!p.poll(pcm)) {
    }
    CHECK_EQ(singer.started, 2);  // one phrase a line
    // The first note is on its beat: the 200 ms the singer put before it fit in.
    std::vector<float> x(pcm.size());
    for (size_t i = 0; i < pcm.size(); ++i) x[i] = pcm[i] / 32768.0f;
    const size_t lead = kRate / 5;
    const double first = pitchOf(x, lead + kRate / 10, kRate / 10);
    CHECK(std::fabs(first - brain::midiHz(60)) < 0.03 * brain::midiHz(60));
    // The third note (G4) where the beats put it.
    const size_t third = lead + static_cast<size_t>(2 * 60.0 / s.bpm * kRate) + kRate / 10;
    CHECK(std::fabs(pitchOf(x, third, kRate / 10) - brain::midiHz(67)) < 0.03 * brain::midiHz(67));
    // Sung again: kept, not asked for again.
    p.start({brain::singPart(notes, s.bpm)}, Lang::Ru, kRate);
    while (!p.poll(pcm)) {
    }
    CHECK_EQ(singer.started, 2);
    // A singer that fails: the speaking voice sings instead.
    brain::Performer q(voice);
    FakeSinger broken;
    broken.fail = true;
    q.setSinger(&broken);
    q.start({brain::singPart(brain::songLine(s, 0), s.bpm)}, Lang::Ru, kRate);
    std::vector<int16_t> fallback;
    int polls = 0;
    while (!q.poll(fallback) && ++polls < 1000) {
    }
    int peak = 0;
    for (int16_t v : fallback) peak = std::max(peak, std::abs(static_cast<int>(v)));
    CHECK(broken.started == 1 && peak > 3000);
}

void testCatalogue() {
    for (Lang lang : {Lang::Ru, Lang::En}) {
        const auto& list = brain::songs(lang);
        CHECK(list.size() >= 7);
        uint8_t uses = 0;
        for (size_t i = 0; i < list.size(); ++i) {
            const auto& s = list[i];
            uses |= s.uses;
            CHECK(s.licence && *s.licence);
            bool gap = false, slot = false;
            for (size_t l = 0; l < s.lines.size(); ++l) {
                const auto notes = brain::songLine(s, l);
                // Every token parsed.
                size_t tokens = 0;
                for (const char* c = s.lines[l]; *c; ++c)
                    if (*c == ':') ++tokens;
                CHECK_EQ(notes.size() * 2, tokens);
                for (const auto& n : notes) {
                    gap = gap || n.gap;
                    slot = slot || n.slot;
                    // In a child's range, give or take, after transposing.
                    if (n.midi >= 0) CHECK(n.midi + s.transpose >= 55 && n.midi + s.transpose <= 76);
                }
            }
            if (s.uses & brain::kSongGaps) CHECK(gap);
            if (s.uses & (brain::kSongBirthday | brain::kSongName)) CHECK(slot);
            // Its own name finds it.
            if (s.uses & brain::kSongGuess) {
                CHECK_EQ(brain::songNamed(s.title, lang), static_cast<int>(i));
                if (brain::songNamed(s.title, lang) != static_cast<int>(i)) std::fprintf(stderr, "    %s\n", s.title);
            }
        }
        CHECK(uses & brain::kSongGaps);
        CHECK(uses & brain::kSongEcho);
        CHECK(uses & brain::kSongLullaby);
        CHECK(uses & brain::kSongBirthday);
        CHECK(uses & brain::kSongName);
    }
}

void testRequests() {
    using brain::SongAsk;
    auto ask = [](const char* s, Lang l = Lang::Ru) { return brain::songRequest(s, l).ask; };
    CHECK(ask("давай споём") == SongAsk::Any);
    CHECK(ask("спой песенку") == SongAsk::Any);
    CHECK(ask("спой колыбельную") == SongAsk::Lullaby);
    CHECK(ask("спой мне перед сном") == SongAsk::Lullaby);
    CHECK(ask("угадай мелодию") == SongAsk::GuessTune);
    CHECK(ask("давай угадывать песни") == SongAsk::GuessTune);
    CHECK(ask("спой про звёздочку") == SongAsk::Title);
    CHECK(ask("спой песенку про меня") == SongAsk::NameSong);
    CHECK(ask("давай в эхо") == SongAsk::Echo);
    CHECK(ask("расскажи шутку") == SongAsk::None);
    CHECK(ask("сколько тебе лет") == SongAsk::None);
    CHECK(ask("let's sing", Lang::En) == SongAsk::Any);
    CHECK(ask("sing me a lullaby", Lang::En) == SongAsk::Lullaby);
    CHECK(ask("can you sing twinkle twinkle", Lang::En) == SongAsk::Title);
    CHECK(ask("let's play guess the song", Lang::En) == SongAsk::GuessTune);
    CHECK(ask("sing a song with my name", Lang::En) == SongAsk::NameSong);
    const auto b = brain::songRequest("спой маме с днём рождения", Lang::Ru);
    CHECK(b.ask == SongAsk::Birthday);
    CHECK_EQ(b.forWhom, std::string("мама"));
    CHECK_EQ(b.forWhomTo, std::string("маме"));
    CHECK(brain::songRequest("sing happy birthday to dad", Lang::En).forWhom == "Dad");
    // Activities from the rules.
    CHECK(brain::activityRequest("давай споём") == brain::Activity::Sing);
    CHECK(brain::activityRequest("угадай мелодию") == brain::Activity::GuessTune);
    CHECK(brain::activityRequest("песенку", true) == brain::Activity::Sing);
    brain::Activity a;
    CHECK(brain::parseActivity("guess_tune", a) && a == brain::Activity::GuessTune);
    CHECK(brain::parseActivity("sing", a) && a == brain::Activity::Sing);

    const auto line = brain::songLine(brain::songs(Lang::Ru)[0], 0);  // ... звезда
    CHECK(brain::sangGap("звезда", line));
    CHECK(brain::sangGap("звездааа", line));
    CHECK(!brain::sangGap("луна", line));
    CHECK(!brain::sangGap("", line));
}

// The introduction, in Russian, for a four-year-old called Маша.
void introduce(brain::IntroductionScenario& s) {
    s.start();
    for (const char* a : {"Меня зовут Маша", "да", "я назову тебя Пушок", "да", "мне четыре года", "синий", "котики"})
        s.answer(a);
}

void testSongGames() {
    brain::MemoryProfileStore store;
    brain::IntroductionScenario s(store, Lang::Ru);
    introduce(s);
    CHECK(s.step() == brain::Step::Done);

    // Finish the line: the toy sings up to the gap and waits a little.
    brain::Reply r = s.answer("спой песенку про зайку");
    CHECK(!r.perform.empty());
    CHECK(r.expectAnswer);
    CHECK(r.answerWaitMs >= 5000 && r.answerWaitMs <= 7000);
    CHECK(contains(r.say, "Зайка серенький"));
    CHECK(contains(r.source, "song.ru."));
    CHECK_EQ(s.companion().state().kind, std::string("song"));
    CHECK(contains(s.companion().state().answer, "сидит"));
    // The child sings the word: "Да!" and the next line.
    r = s.answer("сидит");
    CHECK(contains(r.say, "Да!"));
    CHECK(contains(r.say, "И ушами"));
    // Something else: the toy sings the word itself, nobody is corrected.
    r = s.answer("ля-ля");
    CHECK(contains(r.say, "шевелит"));
    CHECK(!contains(r.say, "Нет") && !contains(r.say, "неправ"));
    // Silence: the toy sings it too and ends the song.
    r = s.noAnswer();
    CHECK(contains(r.say, "шевелит"));
    CHECK(contains(r.say, "Споём ещё?"));
    CHECK(r.scene.kind == brain::SceneKind::Celebrate);
    r = s.answer("нет");
    CHECK(!r.expectAnswer || !s.companion().playing());

    // A lullaby: whole song, softly, nothing asked after it.
    r = s.answer("спой колыбельную");
    CHECK(!r.expectAnswer);
    CHECK(contains(r.say, "Сладких снов"));
    CHECK(r.perform.size() == 3);
    if (r.perform.size() == 3) CHECK(r.perform[1].gain < 1.0f);
    CHECK(brain::guessMood(r, nullptr) == brain::Mood::Sleepy);

    // Birthday song with the child's name, and for mum.
    r = s.answer("спой с днём рождения");
    CHECK(contains(r.say, "С днём рожденья Маша"));
    r = s.answer("нет");
    r = s.answer("спой маме с днём рождения");
    CHECK(contains(r.say, "Споём песенку маме!"));
    CHECK(contains(r.say, "рожденья мама"));
    s.answer("нет");

    // Guess the toy's tune: a hum, a hint after a wrong guess, then the answer.
    r = s.answer("угадай мелодию");
    CHECK(r.expectAnswer);
    bool hum = false;
    for (const auto& p : r.perform) hum = hum || p.kind == brain::SongPart::Kind::Hum;
    CHECK(hum);
    CHECK_EQ(s.companion().state().kind, std::string("tune"));
    const std::string title = s.companion().state().answer;
    r = s.answer("это про трактор");
    CHECK(contains(r.say, "подсказка"));
    CHECK(r.expectAnswer);
    r = s.answer(title);
    CHECK(contains(r.say, "Да! Это"));
    CHECK(r.scene.kind == brain::SceneKind::Celebrate);
    s.answer("нет");

    // Echo song: three silences and the toy finishes alone, kindly.
    r = s.answer("давай в эхо");
    CHECK(r.expectAnswer);
    CHECK(contains(r.say, "повторяй"));
    s.noAnswer();
    s.noAnswer();
    r = s.noAnswer();
    CHECK(!r.expectAnswer);
    CHECK(contains(r.say, "лапку"));
    CHECK(!s.companion().playing());

    // "Хватит" stops a song at once.
    s.answer("давай споём");
    CHECK(s.companion().playing());
    r = s.answer("хватит");
    CHECK(!s.companion().playing());
    CHECK(r.perform.empty());
}

void testSongGamesEnglish() {
    brain::MemoryProfileStore store;
    brain::IntroductionScenario s(store, Lang::En);
    s.start();
    for (const char* a : {"My name is Sasha", "yes", "I'll call you Bobo", "yes", "I'm six", "green", "dogs"}) s.answer(a);
    CHECK(s.step() == brain::Step::Done);
    brain::Reply r = s.answer("sing twinkle twinkle");
    CHECK(contains(r.say, "Twinkle twinkle little"));
    CHECK(r.expectAnswer);
    r = s.answer("star");
    CHECK(contains(r.say, "Yes!"));
    CHECK(contains(r.say, "How I wonder what you"));
    r = s.answer("sing a song with my name");
    CHECK(contains(r.say, "Where is Sasha"));
    CHECK(contains(r.source, "song.en."));
}

// ADR 0009 step 1: the toy listens without a squeeze in a gap, and singing the
// core heard counts as filling it even when no words were recognised.
void testHandsFreeSongs() {
    brain::MemoryProfileStore store;
    brain::IntroductionScenario s(store, Lang::Ru);
    s.setHandsFreeSongs(true);
    introduce(s);
    brain::Reply r = s.answer("спой песенку про зайку");
    CHECK(r.expectAnswer);
    CHECK(r.handsFree);
    CHECK(r.handsFreeStartMs >= 1200 && r.handsFreeStartMs <= 4000);
    CHECK(r.answerWaitMs >= 5000);  // a core without a real mic still waits for a squeeze
    CHECK(!contains(r.say, "Сожми лапку"));
    const uint32_t fourStart = r.handsFreeStartMs;
    // Sung with no words caught: still a filled gap, and the song goes on.
    s.setHeardSinging(true);
    r = s.answer("");
    CHECK(contains(r.say, "Да!"));
    CHECK(contains(r.say, "И ушами"));
    CHECK(r.handsFree);
    // Sung other words: not judged, "Да!" again.
    s.setHeardSinging(true);
    r = s.answer("ля ля ля");
    CHECK(contains(r.say, "Да!"));
    // The singing hint lasts one turn: a noise with no words is not singing,
    // so the toy sings the words itself and goes on (never "не слышно").
    r = s.answer("");
    CHECK(!contains(r.say, "Да!"));
    CHECK(!contains(r.say, "слышно"));
    CHECK(contains(r.say, "шевелит"));

    // Younger children get longer to come in.
    brain::MemoryProfileStore store2;
    brain::IntroductionScenario two(store2, Lang::Ru);
    two.setHandsFreeSongs(true);
    two.start();
    for (const char* a : {"Меня зовут Маша", "да", "я назову тебя Пушок", "да", "мне два года", "синий", "котики"})
        two.answer(a);
    const brain::Reply y = two.answer("спой песенку про зайку");
    CHECK(y.handsFree && y.handsFreeStartMs > fourStart);

    // Off (the hosted simulator has no real mic): as before.
    brain::MemoryProfileStore store3;
    brain::IntroductionScenario off(store3, Lang::Ru);
    introduce(off);
    const brain::Reply o = off.answer("спой песенку про зайку");
    CHECK(!o.handsFree && o.handsFreeStartMs == 0);
    CHECK(contains(o.say, "Сожми лапку"));
}

// ADR 0009 step 2: a song sung together keeps the toy's voice on its own track.
void testTogetherPerformance() {
    brain::BabbleVoice voice;
    brain::Performer p(voice);
    const auto& s = brain::songs(Lang::Ru)[0];
    std::vector<brain::Note> notes = brain::songLine(s, 0);
    const auto second = brain::songLine(s, 1);
    notes.insert(notes.end(), second.begin(), second.end());
    for (auto& n : notes) n.gap = false;
    size_t sungNotes = 0, lines = 0;
    for (const auto& n : notes) {
        if (n.midi >= 0) ++sungNotes;
        if (n.lineEnd) ++lines;
    }
    p.start({brain::speakPart("Споём вместе!"), brain::togetherPart(notes, s.bpm)}, Lang::Ru, kRate);
    std::vector<int16_t> pcm;
    while (!p.poll(pcm)) {
    }
    const brain::Together& tg = p.together();
    CHECK(!tg.empty());
    CHECK_EQ(tg.vocal.size(), pcm.size());
    CHECK_EQ(tg.notes.size(), sungNotes);
    CHECK_EQ(tg.beatMs, static_cast<uint32_t>(60000.0 / s.bpm));
    size_t starts = 0;
    for (size_t i = 0; i < tg.notes.size(); ++i) {
        CHECK(tg.notes[i].start < tg.notes[i].end && tg.notes[i].end <= pcm.size());
        if (i) CHECK(tg.notes[i].start >= tg.notes[i - 1].start);
        if (tg.notes[i].lineStart) ++starts;
    }
    CHECK(starts >= lines && starts <= lines + 1);
    // The voice sits in the note windows; the main track keeps the talk and a tune.
    auto energy = [](const std::vector<int16_t>& v, size_t a, size_t b) {
        double e = 0;
        for (size_t i = a; i < b && i < v.size(); ++i) e += static_cast<double>(v[i]) * v[i];
        return e / std::max<size_t>(1, b - a);
    };
    const size_t first = tg.notes.front().start;
    CHECK(energy(tg.vocal, 0, first / 2) < 1.0);  // no voice during the talk
    CHECK(energy(pcm, 0, first / 2) > 1e5);       // the talk is on the main track
    CHECK(energy(tg.vocal, first, tg.notes.back().end) > 1e5);
    CHECK(energy(pcm, first, tg.notes.back().end) > 1e4);  // the tune
    // A plain performance has no separate voice.
    p.start({brain::singPart(notes, s.bpm)}, Lang::Ru, kRate);
    while (!p.poll(pcm)) {
    }
    CHECK(p.together().empty());
}

void testTogetherRequests() {
    CHECK(brain::songRequest("давай споём вместе", Lang::Ru).together);
    CHECK(brain::songRequest("спой со мной про зайку", Lang::Ru).together);
    CHECK(brain::songRequest("let's sing together", Lang::En).together);
    CHECK(brain::songRequest("sing with me", Lang::En).together);
    CHECK(!brain::songRequest("спой песенку", Lang::Ru).together);

    brain::MemoryProfileStore store;
    brain::IntroductionScenario s(store, Lang::Ru);
    s.setHandsFreeSongs(true);
    introduce(s);
    brain::Reply r = s.answer("давай споём вместе про зайку");
    bool together = false;
    for (const auto& part : r.perform) together = together || part.together;
    CHECK(together);
    CHECK(contains(r.say, "вместе"));
    CHECK(contains(r.say, "Зайка серенький сидит И ушами шевелит"));  // the whole song, no gaps
    // The core could not listen while it sang: next time, turns instead.
    s.togetherHeard(false);
    r = s.answer("давай споём вместе про зайку");
    together = false;
    for (const auto& part : r.perform) together = together || part.together;
    CHECK(!together);
    CHECK(r.expectAnswer && r.handsFree);  // finish the line, heard without a squeeze

    // Without a real mic (the hosted simulator): finish the line, as before.
    brain::MemoryProfileStore store2;
    brain::IntroductionScenario off(store2, Lang::Ru);
    introduce(off);
    r = off.answer("давай споём вместе про зайку");
    together = false;
    for (const auto& part : r.perform) together = together || part.together;
    CHECK(!together && r.expectAnswer);
}

}  // namespace

int main() {
    struct {
        const char* name;
        void (*fn)();
    } tests[] = {
        {"song notation", testNotation},
        {"syllables and name slots", testSyllablesAndSlots},
        {"singing voice", testSingingVoice},
        {"cutting a phrase into syllables", testCutSyllables},
        {"performer", testPerformer},
        {"singing phonemes", testSingPhonemes},
        {"performer with a singer", testPerformerWithSinger},
        {"catalogue", testCatalogue},
        {"song requests", testRequests},
        {"song games ru", testSongGames},
        {"song games en", testSongGamesEnglish},
        {"hands-free songs", testHandsFreeSongs},
        {"together performance", testTogetherPerformance},
        {"together requests", testTogetherRequests},
    };
    for (const auto& t : tests) {
        const int before = failures;
        t.fn();
        std::printf("%s %s\n", failures == before ? "ok  " : "FAIL", t.name);
    }
    return failures == 0 ? 0 : 1;
}
