// A Voice whose sound someone else makes: the hosted page, which runs the
// Russian tiny-voca model beside the toy. start() tells it the line, the page
// hands the samples over, and the mouth moves with the real sound. Lines the
// page does not make are babbled.
#pragma once

#include <algorithm>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "toy/brain/speech.hpp"
#include "toy/brain/voice_effects.hpp"
#include "toy/brain/voices.hpp"

namespace toy::brain {

class HandedVoice : public Voice {
public:
    // line: the number to hand the samples over with; 0: nobody is waiting.
    using Say = std::function<void(const std::string& text, Lang lang, uint32_t line)>;
    using Hush = std::function<void()>;

    HandedVoice(Say say, Hush hush) : say_(std::move(say)), hush_(std::move(hush)) {}

    const char* name() const override { return "browser"; }
    // The page makes the Russian lines from now on, or stops doing so.
    void setHanded(bool on) {
        handed_ = on;
        if (!on) waiting_ = 0;
    }
    void setPitch(int semitones) {
        pitch_ = std::clamp(semitones, VoiceSettings::kMinPitch, VoiceSettings::kMaxPitch);
    }

    void start(const std::string& text, Lang lang, uint32_t sampleRate) override {
        rate_ = sampleRate;
        given_ = false;
        pcm_.clear();
        babble_.start(text, lang, sampleRate);
        waiting_ = handed_ && lang == Lang::Ru ? ++lines_ : 0;
        say_(text, lang, waiting_);
    }
    // The samples of a line at the toy's rate; count < 0: there are none, so
    // babble. An answer to a line that is over is ignored.
    void give(uint32_t line, const int16_t* pcm, int count) {
        if (!line || line != waiting_) return;
        waiting_ = 0;
        if (count < 0) return;
        given_ = true;
        babble_.cancel();
        pcm_.assign(pcm, pcm + count);
        if (pitch_) pcm_ = shiftPitch(pcm_, rate_, pitch_);
    }
    bool poll(std::vector<int16_t>& pcm) override {
        if (waiting_) return false;
        if (!given_) return babble_.poll(pcm);
        given_ = false;
        pcm = std::move(pcm_);
        pcm_.clear();
        return true;
    }
    void cancel() override {
        waiting_ = 0;
        given_ = false;
        babble_.cancel();
        hush_();
    }

private:
    Say say_;
    Hush hush_;
    BabbleVoice babble_;
    std::vector<int16_t> pcm_;
    uint32_t rate_ = 16000;
    uint32_t lines_ = 0;
    uint32_t waiting_ = 0;  // the line the page is making
    int pitch_ = VoiceSettings::kDefaultPitch;
    bool handed_ = false;
    bool given_ = false;
};

}  // namespace toy::brain
