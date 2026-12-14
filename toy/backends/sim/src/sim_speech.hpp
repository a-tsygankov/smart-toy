// Speech for the simulator's local brain: simulated recognition (typed or
// scripted words) and the PC's own text-to-speech.
#pragma once

#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "sim_board.hpp"
#include "toy/brain/speech.hpp"

namespace toy::sim {

// Returns what the child "said" (SimBoard::childSays) for each turn. Real
// speech recognition (sherpa-onnx) will implement the same interface.
class ScriptedRecognizer : public brain::Recognizer {
public:
    explicit ScriptedRecognizer(SimBoard& sim) : sim_(sim) {}
    const char* name() const override { return "typed"; }
    std::string transcribe(const std::vector<int16_t>& pcm, uint32_t sampleRate, brain::Lang hint) override;

private:
    SimBoard& sim_;
};

// Speaks with the operating system's voice: Windows SAPI (System.Speech via
// PowerShell) or espeak-ng on Linux. Runs on a worker thread so the window
// keeps drawing; falls back to the babble voice if synthesis fails.
class SystemVoice : public brain::Voice {
public:
    SystemVoice();
    ~SystemVoice() override;
    const char* name() const override { return engine_.c_str(); }
    void start(const std::string& text, brain::Lang lang, uint32_t sampleRate) override;
    bool poll(std::vector<int16_t>& pcm) override;
    void cancel() override;

    // True if an OS voice engine looks usable on this machine.
    static bool available();
    // Last problem worth telling the user about (e.g. no Russian voice).
    std::string warning();

private:
    void run();
    bool synthesize(const std::string& text, brain::Lang lang, uint32_t rate, std::vector<int16_t>& out,
                    std::string& warning);

    std::string engine_;
    std::string dir_;
    std::mutex m_;
    std::condition_variable cv_;
    std::thread worker_;
    bool quit_ = false;
    uint64_t wanted_ = 0;  // id of the speech the core is waiting for
    uint64_t jobId_ = 0;   // id of the queued job (0: none)
    std::string jobText_;
    brain::Lang jobLang_ = brain::Lang::Ru;
    uint32_t jobRate_ = 16000;
    uint64_t doneId_ = 0;
    std::vector<int16_t> done_;
    std::string warning_;
    int counter_ = 0;
};

// Picks the voice for --voice auto|system|babble|none.
std::unique_ptr<brain::Voice> makeVoice(const std::string& choice);

}  // namespace toy::sim
