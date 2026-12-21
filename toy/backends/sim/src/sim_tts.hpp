// Neural voices for the simulator through sherpa-onnx (the runtime picked in
// docs/research/speech-engines-ru-en.md): Supertonic 3 (raw text, RU+EN, ten
// speakers) and Piper (VITS; phonemes from eSpeak NG, which sherpa-onnx 2.x no
// longer bundles, so the simulator loads espeak-ng itself). Both libraries are
// loaded at run time from the folders toy/tools/get-tts.* fills.
#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace toy::sim {

// One sherpa-onnx TTS model, shared by every speaker of that model. Loads
// lazily on the first generate(), on the caller's (worker) thread.
class SherpaTts {
public:
    enum class Kind { Supertonic, Piper };

    // libDir: the folder with sherpa-onnx-c-api.dll / libsherpa-onnx-c-api.so.
    // modelDir: the unpacked model.
    SherpaTts(Kind kind, std::string libDir, std::string modelDir);
    ~SherpaTts();

    // True if the model files are present (does not load anything).
    static bool looksComplete(Kind kind, const std::string& modelDir);

    // Speech for text as samples in [-1, 1] at *rate. Supertonic takes the
    // text and a language ("ru", "en"); Piper takes phoneme sentences
    // (codepoints) instead. Empty on failure, with error set.
    std::vector<float> generate(const std::string& text, int sid, const std::string& lang,
                                const std::vector<std::u32string>& phonemes, int& rate, std::string& error);

    struct Api;

private:
    bool load(std::string& error);

    Kind kind_;
    std::string libDir_;
    std::string modelDir_;
    std::mutex m_;
    std::unique_ptr<Api> api_;
    const void* tts_ = nullptr;
    bool failed_ = false;
    std::string loadError_;
};

// Text to IPA phonemes with eSpeak NG, the way Piper was trained
// (piper-phonemize): one entry per sentence, clause punctuation kept.
class EspeakPhonemizer {
public:
    // dir holds espeak-ng.dll (or libespeak-ng.so) and espeak-ng-data/.
    // An empty dir tries the system library (Linux packages).
    static EspeakPhonemizer* shared(const std::string& dir, std::string& error);
    static bool looksComplete(const std::string& dir);

    std::vector<std::u32string> phonemize(const std::string& text, const std::string& voice);

    struct Api;
    ~EspeakPhonemizer();

private:
    EspeakPhonemizer() = default;
    std::unique_ptr<Api> api_;
    std::mutex m_;
};

// Band-limited resampling (windowed sinc) and conversion to 16-bit PCM,
// normalised so every voice plays at about the same loudness (unless not
// `normalise`: a song's phrases keep their own levels).
std::vector<int16_t> toPcm16(const std::vector<float>& samples, int fromRate, uint32_t toRate, bool normalise = true);

}  // namespace toy::sim
