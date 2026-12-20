// tiny-voca: the English voice of the AMOLED ESP32 front device
// (bench/voice-eval, Waveshare ESP32-S3-Touch-AMOLED-1.75). A 4.5M-parameter
// int8 model with the dizione phonemizer, Apache-2.0. The simulator runs the
// same engine with its portable reference kernels (ngxson/tiny-voca-esp32s3 at
// the commit the bench pins), so the toy sounds as it does on the board.
// The model files come from toy/tools/get-tts.
#pragma once

#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace toy::sim {

class TinyVoca {
public:
    enum Voice { F2 = 0, M2 = 1 };  // the bench uses F2
    static constexpr int kSampleRate = 24000;

    // dir holds tvoca.bin and phonemizer.bin.
    explicit TinyVoca(std::string dir);
    ~TinyVoca();

    static bool looksComplete(const std::string& dir);

    // English text to samples in [-1, 1] at kSampleRate. Sentence by sentence,
    // with a short pause between, as the board plays it. Loads lazily on the
    // first call. Empty on failure, with error set.
    std::vector<float> generate(const std::string& text, Voice voice, std::string& error);

    struct State;

private:
    bool load(std::string& error);

    std::string dir_;
    std::mutex m_;
    std::unique_ptr<State> s_;
    bool failed_ = false;
    std::string loadError_;
};

}  // namespace toy::sim
