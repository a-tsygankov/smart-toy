// Tests of the voice setting (toy/brain/voices.hpp) and of the simulator's
// resampler for neural voices. No voice files or OS speech needed.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <cstdio>
#include <string>
#include <vector>

#include "sim_tts.hpp"
#include "toy/brain/handed_voice.hpp"
#include "toy/brain/voice_effects.hpp"
#include "toy/brain/voices.hpp"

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

// A voice that "speaks" a fixed number of samples tagged with its own value,
// so a test can tell which voice was used.
class TagVoice : public brain::Voice {
public:
    TagVoice(int tag, int* created) : tag_(static_cast<int16_t>(tag)) { ++*created; }
    const char* name() const override { return "tag"; }
    void start(const std::string&, Lang lang, uint32_t) override {
        ready_ = true;
        lang_ = lang;
    }
    bool poll(std::vector<int16_t>& pcm) override {
        if (!ready_) return false;
        ready_ = false;
        pcm.assign(10, static_cast<int16_t>(tag_ + (lang_ == Lang::En ? 100 : 0)));
        return true;
    }
    void cancel() override { ready_ = false; }

private:
    int16_t tag_;
    bool ready_ = false;
    Lang lang_ = Lang::Ru;
};

brain::VoiceInfo info(const char* id, bool ru, bool en) {
    brain::VoiceInfo v;
    v.id = id;
    v.name = id;
    v.engine = "test";
    v.ru = ru;
    v.en = en;
    return v;
}

int16_t speak(brain::VoiceBox& box, Lang lang) {
    box.start("привет", lang, 16000);
    std::vector<int16_t> pcm;
    if (!box.poll(pcm) || pcm.empty()) return -1;
    return pcm[0];
}

void testSettingsText() {
    brain::VoiceSettings s;
    s.ru = "piper-irina";
    s.en = "supertonic-F1";
    const auto back = brain::VoiceSettings::parse(s.serialize() + "future.key=1\r\n");
    CHECK_EQ(back.ru, std::string("piper-irina"));
    CHECK_EQ(back.en, std::string("supertonic-F1"));
    CHECK(brain::VoiceSettings::parse("").ru.empty());
}

void testDefaultsAndSelection() {
    brain::MemoryProfileStore store;
    int created = 0;
    brain::VoiceBox box(&store);
    box.add(info("ru-a", true, false), [&] { return std::make_unique<TagVoice>(1, &created); });
    box.add(info("both", true, true), [&] { return std::make_unique<TagVoice>(2, &created); });
    box.add(info("ru-b", true, false), [&] { return std::make_unique<TagVoice>(3, &created); });
    box.add(info("en-a", false, true), [&] { return std::make_unique<TagVoice>(4, &created); });
    CHECK_EQ(created, 0);  // nothing is loaded until it speaks

    // Defaults: the first voice that speaks each language.
    CHECK_EQ(box.current(Lang::Ru)->id, std::string("ru-a"));
    CHECK_EQ(box.current(Lang::En)->id, std::string("both"));
    CHECK_EQ(speak(box, Lang::Ru), int16_t(1));
    CHECK_EQ(created, 1);

    // A Russian-only voice cannot speak English.
    CHECK(!box.select(Lang::En, "ru-b"));
    CHECK(!box.select(Lang::Ru, "missing"));
    CHECK(box.select(Lang::Ru, "ru-b"));
    CHECK_EQ(speak(box, Lang::Ru), int16_t(3));
    CHECK_EQ(box.current(Lang::En)->id, std::string("both"));

    // A voice for both languages is chosen for both (one character).
    CHECK(box.select(Lang::En, "en-a"));
    CHECK(box.select(Lang::Ru, "both"));
    CHECK_EQ(box.current(Lang::En)->id, std::string("both"));
    CHECK_EQ(speak(box, Lang::En), int16_t(102));

    // Saved, and read back by a new box.
    brain::VoiceBox again(&store);
    again.add(info("ru-a", true, false), [&] { return std::make_unique<TagVoice>(1, &created); });
    again.add(info("both", true, true), [&] { return std::make_unique<TagVoice>(2, &created); });
    again.load();
    CHECK_EQ(again.current(Lang::Ru)->id, std::string("both"));

    // select(..., save=false) leaves the store alone.
    CHECK(again.select(Lang::Ru, "ru-a", false));
    brain::VoiceBox third(&store);
    third.load();
    CHECK_EQ(third.settings().ru, std::string("both"));
}

void testCycle() {
    int created = 0;
    brain::VoiceBox box;
    box.add(info("a", true, false), [&] { return std::make_unique<TagVoice>(1, &created); });
    box.add(info("en", false, true), [&] { return std::make_unique<TagVoice>(2, &created); });
    box.add(info("b", true, false), [&] { return std::make_unique<TagVoice>(3, &created); });
    CHECK_EQ(box.cycle(Lang::Ru, 1)->id, std::string("b"));  // skips the English-only voice
    CHECK_EQ(box.cycle(Lang::Ru, 1)->id, std::string("a"));  // wraps
    CHECK_EQ(box.cycle(Lang::Ru, -1)->id, std::string("b"));
    CHECK_EQ(box.voicesFor(Lang::Ru).size(), size_t(2));
}

void testMissingVoiceFallsBack() {
    brain::MemoryProfileStore store;
    store.save("voice.ru=gone\n");  // its files were deleted since
    int created = 0;
    brain::VoiceBox box(&store);
    box.add(info("ru-a", true, false), [&] { return std::make_unique<TagVoice>(1, &created); });
    box.load();
    CHECK_EQ(box.settings().ru, std::string("gone"));  // kept, in case it comes back
    CHECK_EQ(box.current(Lang::Ru)->id, std::string("ru-a"));

    // No voice at all for a language: the box babbles rather than stay silent.
    CHECK(box.current(Lang::En) == nullptr);
    box.start("hello there", Lang::En, 16000);
    std::vector<int16_t> pcm;
    CHECK(box.poll(pcm));
    CHECK(!pcm.empty());
    CHECK_EQ(std::string(box.name()), std::string("babble"));
}

void testCancelAndLateSwitch() {
    int created = 0;
    brain::VoiceBox box;
    box.add(info("a", true, false), [&] { return std::make_unique<TagVoice>(1, &created); });
    box.add(info("b", true, false), [&] { return std::make_unique<TagVoice>(3, &created); });
    box.start("раз", Lang::Ru, 16000);
    box.select(Lang::Ru, "b", false);  // switched while "a" is speaking
    std::vector<int16_t> pcm;
    CHECK(box.poll(pcm));
    CHECK_EQ(pcm[0], int16_t(1));  // the reply already started keeps its voice
    box.start("два", Lang::Ru, 16000);
    box.cancel();
    CHECK(!box.poll(pcm));
}

void testResample() {
    // 1 s of a 440 Hz tone at 44.1 kHz becomes 1 s at 16 kHz, loud and clean.
    std::vector<float> tone(44100);
    for (size_t i = 0; i < tone.size(); ++i) tone[i] = static_cast<float>(0.3 * std::sin(2 * 3.14159265 * 440 * i / 44100.0));
    const auto pcm = sim::toPcm16(tone, 44100, 16000);
    CHECK(pcm.size() >= 15990 && pcm.size() <= 16010);
    int peak = 0;
    for (size_t i = 100; i + 100 < pcm.size(); ++i) peak = std::max(peak, std::abs(static_cast<int>(pcm[i])));
    CHECK(peak > 28000 && peak <= 32767);  // normalised to about 0.9
    // A tone above the new Nyquist frequency (10 kHz > 8 kHz) is filtered out.
    std::vector<float> high(44100);
    for (size_t i = 0; i < high.size(); ++i) high[i] = static_cast<float>(0.3 * std::sin(2 * 3.14159265 * 10000 * i / 44100.0));
    std::vector<float> mix(44100);
    for (size_t i = 0; i < mix.size(); ++i) mix[i] = tone[i] + high[i];
    const auto clean = sim::toPcm16(mix, 44100, 16000);
    double err = 0, ref = 0;
    for (size_t i = 200; i + 200 < clean.size() && i < pcm.size(); ++i) {
        err += std::pow(clean[i] / 32767.0 - pcm[i] / 32767.0, 2);  // both normalised after filtering
        ref += std::pow(pcm[i] / 32767.0, 2);
    }
    CHECK(err < ref * 0.05);
    // Same rate: copied, still normalised.
    CHECK_EQ(sim::toPcm16({0.0f, 0.5f, -0.25f}, 16000, 16000).size(), size_t(3));
}

// Crossings of zero per second / 2 = the frequency of a clean tone.
double toneHz(const std::vector<int16_t>& pcm, uint32_t rate, size_t from, size_t to) {
    int crossings = 0;
    for (size_t i = from + 1; i < to; ++i)
        if ((pcm[i - 1] < 0) != (pcm[i] < 0)) ++crossings;
    return crossings * rate / 2.0 / static_cast<double>(to - from);
}

void testPitchShift() {
    const uint32_t rate = 16000;
    std::vector<int16_t> tone(rate);  // 1 s of 200 Hz
    for (size_t i = 0; i < tone.size(); ++i)
        tone[i] = static_cast<int16_t>(12000 * std::sin(2 * 3.14159265358979 * 200 * i / rate));
    CHECK(std::abs(toneHz(tone, rate, 2000, 14000) - 200) < 3);

    // 0 semitones and very short clips come back untouched.
    CHECK(brain::shiftPitch(tone, rate, 0) == tone);
    const std::vector<int16_t> blip(100, 5);
    CHECK(brain::shiftPitch(blip, rate, 5) == blip);

    // An octave up doubles the tone and keeps the length (so the mouth keeps time).
    const auto up = brain::shiftPitch(tone, rate, 12);
    CHECK_EQ(up.size(), tone.size());
    const double hz = toneHz(up, rate, 2000, 14000);
    CHECK(std::abs(hz - 400) < 12);
    // +3 semitones: 200 * 2^(3/12) = 238 Hz.
    const auto three = brain::shiftPitch(tone, rate, 3);
    CHECK(std::abs(toneHz(three, rate, 2000, 14000) - 237.8) < 8);
    // Down 4: 158.7 Hz.
    const auto down = brain::shiftPitch(tone, rate, -4);
    CHECK_EQ(down.size(), tone.size());
    CHECK(std::abs(toneHz(down, rate, 2000, 14000) - 158.7) < 6);
}

void testPitchSetting() {
    brain::VoiceSettings d;
    CHECK_EQ(d.pitch, 3);  // a little cartoonish out of the box
    brain::VoiceSettings s;
    s.pitch = -2;
    CHECK_EQ(brain::VoiceSettings::parse(s.serialize()).pitch, -2);
    CHECK_EQ(brain::VoiceSettings::parse("voice.pitch=40\n").pitch, brain::VoiceSettings::kMaxPitch);
    CHECK_EQ(brain::VoiceSettings::parse("voice.pitch=x\n").pitch, brain::VoiceSettings::kDefaultPitch);
    CHECK_EQ(brain::VoiceSettings::parse("voice.ru=a\n").pitch, brain::VoiceSettings::kDefaultPitch);

    brain::MemoryProfileStore store;
    brain::VoiceBox box(&store);
    CHECK_EQ(box.setPitch(99), brain::VoiceSettings::kMaxPitch);
    CHECK_EQ(box.setPitch(-1), -1);
    brain::VoiceBox again(&store);
    again.load();
    CHECK_EQ(again.pitch(), -1);  // saved
    CHECK_EQ(again.setPitch(5, false), 5);
    brain::VoiceBox third(&store);
    third.load();
    CHECK_EQ(third.pitch(), -1);  // not saved
}

}  // namespace

void testFavourites() {
    // Text form: tabs in a name become spaces, bad lines are skipped, pitch clamped.
    std::vector<brain::VoiceFavourite> list = {{"Squeaky\tmouse", "piper-irina", "supertonic-F1", 7},
                                               {"Deep", "supertonic-M2", "supertonic-M2", -2}};
    const auto back = brain::parseFavourites(brain::serializeFavourites(list) + "broken line\n\tno\tname\t1\nHigh\ta\tb\t99\r\n");
    CHECK_EQ(back.size(), size_t(3));
    CHECK_EQ(back[0].name, std::string("Squeaky mouse"));
    CHECK_EQ(back[0].ru, std::string("piper-irina"));
    CHECK_EQ(back[0].en, std::string("supertonic-F1"));
    CHECK_EQ(back[0].pitch, 7);
    CHECK_EQ(back[1].pitch, -2);
    CHECK_EQ(back[2].pitch, brain::VoiceSettings::kMaxPitch);
    CHECK(brain::parseFavourites("").empty());

    // Snapshot and apply.
    brain::MemoryProfileStore store;
    int created = 0;
    brain::VoiceBox box(&store);
    box.add(info("ru-a", true, false), [&] { return std::make_unique<TagVoice>(1, &created); });
    box.add(info("both", true, true), [&] { return std::make_unique<TagVoice>(2, &created); });
    box.add(info("en-a", false, true), [&] { return std::make_unique<TagVoice>(4, &created); });
    CHECK(box.select(Lang::En, "en-a"));
    box.setPitch(5);
    const brain::VoiceFavourite fav = box.favourite("mine");
    CHECK_EQ(fav.ru, std::string("ru-a"));
    CHECK_EQ(fav.en, std::string("en-a"));
    CHECK_EQ(fav.pitch, 5);

    CHECK(box.select(Lang::Ru, "both"));  // a two-language voice takes both
    box.setPitch(0);
    CHECK(box.apply(fav));
    CHECK_EQ(box.current(Lang::Ru)->id, std::string("ru-a"));
    CHECK_EQ(box.current(Lang::En)->id, std::string("en-a"));
    CHECK_EQ(box.pitch(), 5);
    brain::VoiceBox again(&store);
    again.load();
    CHECK_EQ(again.settings().en, std::string("en-a"));  // saved

    // A favourite whose voices are gone changes only the pitch.
    // ru "gone" is unknown and "ru-a" cannot speak English.
    CHECK(!box.apply({"old", "gone", "ru-a", 2}));
    CHECK_EQ(box.current(Lang::Ru)->id, std::string("ru-a"));
    CHECK_EQ(box.current(Lang::En)->id, std::string("en-a"));
    CHECK_EQ(box.pitch(), 2);
}

// A voice that keeps the text it was given.
class TextVoice : public brain::Voice {
public:
    explicit TextVoice(std::string* got) : got_(got) {}
    const char* name() const override { return "text"; }
    void start(const std::string& text, Lang, uint32_t) override { *got_ = text; }
    bool poll(std::vector<int16_t>&) override { return true; }
    void cancel() override {}

private:
    std::string* got_;
};

void testSpokenText() {
    std::printf("stress: words a voice gets wrong are respelled for it\n");
    const auto ru = [](const char* s) { return brain::spokenText(s, Lang::Ru); };
    CHECK_EQ(ru("Сожми мне лапку, и начнём!"), std::string("Со жми мне лапку, и начнём!"));
    CHECK_EQ(ru("Чтобы ответить, сожми мне лапку и говори."), std::string("Чтобы ответить, со жми мне лапку и говори."));
    CHECK_EQ(ru("Спроси у взрослых. Лучше спроси"), std::string("Спроси\u0301 у взрослых. Лучше спроси\u0301"));
    CHECK_EQ(ru("Сложи, слоны! Сочиним?"), std::string("Слажи\u0301, слоны\u0301! Со чиним?"));
    // Whole words only.
    for (const char* same : {"Сожмите лапку", "спросил", "переспроси", "слоны́", "сожми́", "сложим", "Привет! Hello, 5+3 — да?", ""})
        CHECK_EQ(ru(same), std::string(same));
    // Broken UTF-8 goes through untouched, as does English.
    CHECK_EQ(ru("ok \xD0"), std::string("ok \xD0"));
    CHECK_EQ(brain::spokenText("сожми", Lang::En), std::string("сожми"));
}

void testOnlyGuessingVoicesAreRespelled() {
    std::printf("stress: a voice with a stress dictionary gets the text as it is\n");
    std::string guesses, knows;
    brain::VoiceBox box;
    auto a = info("guesses", true, true);
    a.guessesStress = true;
    box.add(a, [&] { return std::make_unique<TextVoice>(&guesses); });
    box.add(info("knows", true, false), [&] { return std::make_unique<TextVoice>(&knows); });
    box.start("Сожми лапку", Lang::Ru, 16000);
    CHECK_EQ(guesses, std::string("Со жми лапку"));
    box.select(Lang::Ru, "knows");
    box.start("Сожми лапку", Lang::Ru, 16000);
    CHECK_EQ(knows, std::string("Сожми лапку"));
}

// The hosted page makes the Russian lines: the toy waits for them, takes only
// the answer to the line it is saying, and babbles without one.
void testHandedVoice() {
    uint32_t line = 99;
    int hushed = 0;
    std::vector<int16_t> pcm;
    const std::vector<int16_t> made = {1, 2, 3};
    brain::HandedVoice v([&](const std::string&, Lang, uint32_t n) { line = n; }, [&] { ++hushed; });
    v.setPitch(0);

    v.start("Привет", Lang::Ru, 16000);
    CHECK_EQ(line, 0u);  // nobody makes it yet
    CHECK(v.poll(pcm) && !pcm.empty());

    v.setHanded(true);
    v.start("Hello", Lang::En, 16000);
    CHECK_EQ(line, 0u);
    CHECK(v.poll(pcm));

    v.start("Привет", Lang::Ru, 16000);
    CHECK(line != 0 && !v.poll(pcm));
    v.give(line, made.data(), 3);
    CHECK(v.poll(pcm) && pcm == made);
    CHECK(!v.poll(pcm));

    const uint32_t old = line;
    v.start("Пока", Lang::Ru, 16000);
    v.give(old, made.data(), 3);
    CHECK(!v.poll(pcm));  // the answer to the line before
    v.give(line, nullptr, -1);
    CHECK(v.poll(pcm) && pcm.size() > 3);  // babble

    v.start("Пока", Lang::Ru, 16000);
    v.cancel();
    v.give(line, made.data(), 3);
    CHECK_EQ(hushed, 1);
    CHECK(!v.poll(pcm));

    v.start("Пока", Lang::Ru, 16000);
    v.setHanded(false);  // the choice changed while it waited
    CHECK(v.poll(pcm) && !pcm.empty());

    const std::vector<int16_t> second(16000, 1000);
    v.setHanded(true);
    v.setPitch(3);
    v.start("Да", Lang::Ru, 16000);
    v.give(line, second.data(), 16000);
    CHECK(v.poll(pcm) && pcm == brain::shiftPitch(second, 16000, 3));
}

int main() {
    testSettingsText();
    testDefaultsAndSelection();
    testCycle();
    testMissingVoiceFallsBack();
    testCancelAndLateSwitch();
    testResample();
    testPitchShift();
    testPitchSetting();
    testFavourites();
    testSpokenText();
    testOnlyGuessingVoicesAreRespelled();
    testHandedVoice();
    if (failures) {
        std::fprintf(stderr, "voice tests: %d failure(s)\n", failures);
        return 1;
    }
    std::printf("voice tests: all passed\n");
    return 0;
}
