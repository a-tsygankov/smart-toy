// Speech for the simulator's local brain: the voices this PC can run, behind
// the brain's VoiceBox (toy/brain/voices.hpp).
#pragma once

#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "toy/brain/speech.hpp"
#include "toy/brain/voices.hpp"

namespace toy::sim {

// A voice that synthesizes on its own worker thread, so the window keeps
// drawing; falls back to the babble voice if synthesis fails.
class AsyncVoice : public brain::Voice {
public:
    // Fills pcm at the given rate; on failure returns false and may set warning.
    using Synth = std::function<bool(const std::string& text, brain::Lang lang, uint32_t rate,
                                     std::vector<int16_t>& pcm, std::string& warning)>;

    AsyncVoice(std::string name, Synth synth);
    ~AsyncVoice() override;
    const char* name() const override { return name_.c_str(); }
    void start(const std::string& text, brain::Lang lang, uint32_t sampleRate) override;
    bool poll(std::vector<int16_t>& pcm) override;
    void cancel() override;

private:
    void run();

    std::string name_;
    Synth synth_;
    std::mutex m_;
    std::condition_variable cv_;
    std::thread worker_;
    bool quit_ = false;
    uint64_t wanted_ = 0;  // id of the speech the brain is waiting for
    uint64_t jobId_ = 0;   // id of the queued job (0: none)
    std::string jobText_;
    brain::Lang jobLang_ = brain::Lang::Ru;
    uint32_t jobRate_ = 16000;
    uint64_t doneId_ = 0;
    std::vector<int16_t> done_;
};

// The last voice problem worth showing (no voice files, a failed engine);
// empty if none. Each warning is returned once.
std::string takeVoiceWarning();

// Where the simulator's voices come from.
struct VoiceSources {
    std::string ttsDir;        // neural voices: .toy-sim/tts (toy/tools/get-tts.*)
    std::string sherpaLibDir;  // sherpa-onnx runtime, shared with recognition: .toy-sim/stt/lib
    bool osVoices = true;      // Windows voices / espeak-ng
};

// Registers every voice this PC can run, best first: Supertonic 3 and Piper
// (if downloaded), the Windows voices (or espeak-ng), and babble. Returns one
// line per source for the console ("piper: 4 voices", "supertonic: not
// downloaded").
std::vector<std::string> registerVoices(brain::VoiceBox& box, const VoiceSources& src);

// The tts folder: the option, else .toy-sim/tts found from the current
// directory or next to/above the executable.
std::string findTtsDir(const std::string& option, const char* argv0);

// One line per voice for --list-voices: id, languages, name, engine, licence.
std::string voiceList(const brain::VoiceBox& box);

}  // namespace toy::sim
