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

}  // namespace

int main() {
    testSettingsText();
    testDefaultsAndSelection();
    testCycle();
    testMissingVoiceFallsBack();
    testCancelAndLateSwitch();
    testResample();
    if (failures) {
        std::fprintf(stderr, "voice tests: %d failure(s)\n", failures);
        return 1;
    }
    std::printf("voice tests: all passed\n");
    return 0;
}
