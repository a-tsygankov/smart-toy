#include <cmath>

#include "toy/brain/speech.hpp"

namespace toy::brain {
namespace {
bool isVowel(char32_t c) {
    switch (c) {
        case 'a': case 'e': case 'i': case 'o': case 'u': case 'y':
        case 'A': case 'E': case 'I': case 'O': case 'U': case 'Y':
            return true;
        default: break;
    }
    // а е ё и о у ы э ю я (both cases)
    for (char32_t v : {0x430, 0x435, 0x451, 0x438, 0x43E, 0x443, 0x44B, 0x44D, 0x44E, 0x44F})
        if (c == v || c == v - 0x20 || (v == 0x451 && c == 0x401)) return true;
    return false;
}
}  // namespace

std::vector<int16_t> BabbleVoice::synthesize(const std::string& text, uint32_t rate) {
    constexpr double kPi = 3.14159265358979323846;
    std::vector<int16_t> out;
    const auto silence = [&](int ms) { out.insert(out.end(), static_cast<size_t>(rate) * ms / 1000, 0); };
    double phase = 0;
    int syllable = 0;
    const std::u32string u = toU32(text);
    for (size_t i = 0; i < u.size(); ++i) {
        const char32_t c = u[i];
        if (c == ' ') {
            silence(40);
        } else if (c == ',' || c == ';' || c == ':' || c == 0x2014) {
            silence(180);
        } else if (c == '.' || c == '!' || c == '?') {
            silence(320);
        } else if (isVowel(c)) {
            // Questions rise at the end of the sentence, statements fall.
            bool question = false;
            for (size_t k = i; k < u.size() && k < i + 12; ++k) {
                if (u[k] == '?') question = true;
                if (u[k] == '.' || u[k] == '!' || u[k] == '?') break;
            }
            const double base = 300.0 + 40.0 * std::sin(syllable * 1.9) + (question ? 25.0 : 0.0);
            const size_t n = static_cast<size_t>(rate) * 110 / 1000;
            for (size_t s = 0; s < n; ++s) {
                const double t = static_cast<double>(s) / n;
                const double f = base * (1.0 + (question ? 0.12 : -0.06) * t);
                phase += 2 * kPi * f / rate;
                const double env = std::sin(kPi * t);  // smooth attack and release
                const double v = 0.7 * std::sin(phase) + 0.2 * std::sin(2 * phase) + 0.1 * std::sin(3 * phase);
                out.push_back(static_cast<int16_t>(10000.0 * env * v));
            }
            ++syllable;
        } else if (c > ' ') {
            silence(25);  // consonants: a short closure, so the mouth closes between syllables
        }
    }
    silence(60);
    return out;
}

void BabbleVoice::start(const std::string& text, Lang, uint32_t sampleRate) {
    pcm_ = synthesize(text, sampleRate);
    ready_ = true;
}

bool BabbleVoice::poll(std::vector<int16_t>& pcm) {
    if (!ready_) return false;
    pcm = std::move(pcm_);
    pcm_.clear();
    ready_ = false;
    return true;
}

}  // namespace toy::brain
