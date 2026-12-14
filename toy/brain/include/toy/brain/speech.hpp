// Speech in and out for the brain. Engines plug in here: sherpa-onnx STT/TTS
// (docs/research/speech-engines-ru-en.md), OS voices on the simulator, or the
// built-in babble voice for tests.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "toy/brain/text.hpp"

namespace toy::brain {

class Recognizer {
public:
    virtual ~Recognizer() = default;
    virtual const char* name() const = 0;
    // True if transcribe() can take long (a neural model): callers then run
    // it off the main loop.
    virtual bool slow() const { return false; }
    // Text of one squeeze-to-talk turn; empty if nothing was understood.
    virtual std::string transcribe(const std::vector<int16_t>& pcm, uint32_t sampleRate, Lang hint) = 0;
};

class Voice {
public:
    virtual ~Voice() = default;
    virtual const char* name() const = 0;
    // Starts synthesis. Must not block for long; poll() delivers the result.
    virtual void start(const std::string& text, Lang lang, uint32_t sampleRate) = 0;
    // True once the speech is ready (pcm filled, possibly empty on failure).
    virtual bool poll(std::vector<int16_t>& pcm) = 0;
    virtual void cancel() = 0;
};

// A synthetic sing-song "voice": one short tone per syllable, pauses at
// spaces and punctuation. Deterministic and instant, so tests and CI hear a
// toy that talks for about as long as real speech would take.
class BabbleVoice : public Voice {
public:
    const char* name() const override { return "babble"; }
    void start(const std::string& text, Lang lang, uint32_t sampleRate) override;
    bool poll(std::vector<int16_t>& pcm) override;
    void cancel() override { ready_ = false; }

    static std::vector<int16_t> synthesize(const std::string& text, uint32_t sampleRate);

private:
    std::vector<int16_t> pcm_;
    bool ready_ = false;
};

// No sound at all (captions only).
class SilentVoice : public Voice {
public:
    const char* name() const override { return "none"; }
    void start(const std::string&, Lang, uint32_t) override { ready_ = true; }
    bool poll(std::vector<int16_t>& pcm) override {
        if (!ready_) return false;
        pcm.clear();
        ready_ = false;
        return true;
    }
    void cancel() override { ready_ = false; }

private:
    bool ready_ = false;
};

}  // namespace toy::brain
