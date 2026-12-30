// Small speech recognition for the simulator: TinyASR (Telegram, Apache-2.0),
// a 32 MB model for Russian, English and Ukrainian. The hosted page can listen
// with the same model by the same rules (web/public/listen/hear.js).
//
// The library is loaded at run time from the folder that
// "toy/tools/get-stt --tinyasr" fills.
#pragma once

#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "toy/brain/speech.hpp"

namespace toy::sim {

// How TinyASR is asked, apart from the library so that tests need no model.
// decode(padBeforeMs, padAfterMs, lang) returns the words, or "".
using TinyAsrDecode = std::function<std::string(int, int, brain::Lang)>;
std::string hearWithTinyAsr(const TinyAsrDecode& decode, brain::Lang hint);

class TinyAsrRecognizer : public brain::Recognizer {
public:
    // dir holds the library, en-ru-uk.tzf and silero_vad.onnx. Returns null
    // and sets error if anything is missing.
    static std::unique_ptr<TinyAsrRecognizer> open(const std::string& dir, std::string& error);
    ~TinyAsrRecognizer() override;

    const char* name() const override { return "tinyasr en-ru-uk"; }
    bool slow() const override { return true; }
    std::string transcribe(const std::vector<int16_t>& pcm, uint32_t sampleRate, brain::Lang hint) override;

    struct Api;

private:
    TinyAsrRecognizer() = default;
    std::string decode(const std::vector<float>& samples, brain::Lang lang);

    std::unique_ptr<Api> api_;
    void* models_ = nullptr;
    std::mutex m_;  // one decode at a time
};

}  // namespace toy::sim
