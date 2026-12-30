// Real speech recognition for the simulator: sherpa-onnx with NVIDIA's
// Parakeet TDT 0.6B v3 (Russian, English and 23 more languages in one model),
// per docs/research/speech-engines-ru-en.md.
//
// The sherpa-onnx library is loaded at run time from the folder that
// toy/tools/get-stt.ps1 or get-stt.sh fills, so building toy-sim needs no
// download and runs without it (typed answers only).
#pragma once

#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "sim_board.hpp"
#include "toy/brain/speech.hpp"

namespace toy::sim {

class SherpaRecognizer : public brain::Recognizer {
public:
    // dir holds lib/ (sherpa-onnx + onnxruntime) and model/ (encoder, decoder,
    // joiner, tokens). Returns null and sets error if anything is missing.
    static std::unique_ptr<SherpaRecognizer> open(const std::string& dir, std::string& error);
    ~SherpaRecognizer() override;

    const char* name() const override { return "sherpa-onnx parakeet-v3"; }
    bool slow() const override { return true; }
    std::string transcribe(const std::vector<int16_t>& pcm, uint32_t sampleRate, brain::Lang hint) override;
    // Decodes a little noise so the first real answer is not slowed by
    // onnxruntime's first-run setup. Safe to call on a worker thread at start.
    void warmUp();

    struct Api;

private:
    SherpaRecognizer() = default;
    std::unique_ptr<Api> api_;
    const void* recognizer_ = nullptr;
    std::mutex m_;  // one decode at a time (warm-up vs. the first answer)
};

// What the child said: typed or scripted words win (they were entered for
// this turn); otherwise the microphone audio goes to the speech recognizer.
class ChildRecognizer : public brain::Recognizer {
public:
    ChildRecognizer(SimBoard& sim, brain::Recognizer* speech) : sim_(sim), speech_(speech) {}
    const char* name() const override { return speech_ ? speech_->name() : "typed"; }
    bool slow() const override { return speech_ && speech_->slow(); }
    std::string transcribe(const std::vector<int16_t>& pcm, uint32_t sampleRate, brain::Lang hint) override;

private:
    SimBoard& sim_;
    brain::Recognizer* speech_;
};

// Where get-stt puts the files: <dir>/lib and <dir>/model, and TinyASR in
// <dir>/tinyasr. Searches --stt-dir, then .toy-sim/stt and stt/ next to the
// executable, for a folder that holds what is asked for.
std::string findSttDir(const std::string& option, const char* argv0, const char* holds = "model");

}  // namespace toy::sim
