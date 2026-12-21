// The toy's singing voice in the simulator: a DiffSinger voicebank for
// OpenUtau (docs/research/singing-voice.md; CHiAKi by default, which sings
// Russian and English) run with ONNX Runtime. The runtime is the one
// sherpa-onnx ships (toy/tools/get-stt), loaded at run time like sherpa-onnx
// itself; the voicebank comes from toy/tools/get-sing.
//
// Rendering takes about half as long as the song on a laptop CPU, so sung
// phrases are kept on disk (.toy-sim/sing-cache) and the songs' lines are
// rendered in the background when the simulator starts: only a line with a
// child's name in it is sung while the toy waits.
#pragma once

#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "toy/brain/music.hpp"

namespace toy::sim {

struct DiffSingerOptions {
    int acousticSteps = 20;  // the voicebank's advice: acoustic 20, variance 40, pitch 10
    int varianceSteps = 20;  // 40 doubles the time for little difference
    int pitchSteps = 10;
    float gender = 0.0f;     // the model's gender input: -0.42 a boy's voice (OpenUtau GENC +42), 0 as recorded
    int threads = 0;         // 0: one less than the cores
};

class DiffSinger : public brain::Singer {
public:
    // voicebankDir: the unpacked voicebank (the folder with dsconfig.yaml).
    // ortLibDir: the folder with onnxruntime.dll / libonnxruntime.so (the
    // sherpa-onnx lib folder). cacheDir: where sung phrases are kept ("" for none).
    // Null with error set if the files are not there; the models load on
    // the first phrase, on the worker thread.
    static std::unique_ptr<DiffSinger> open(const std::string& voicebankDir, const std::string& ortLibDir,
                                            const std::string& cacheDir, const DiffSingerOptions& opt,
                                            std::string& error);
    static bool looksComplete(const std::string& voicebankDir);
    ~DiffSinger() override;

    const char* name() const override { return name_.c_str(); }
    bool sings(brain::Lang lang) const override;
    void start(const std::vector<brain::SungNote>& notes, uint32_t sampleRate) override;
    bool poll(std::vector<int16_t>& pcm, size_t& lead) override;
    void cancel() override;

    // Renders in the background, after any phrase the toy is waiting for.
    void prerender(const std::vector<brain::SungNote>& notes);
    // Blocks until the background work is done (for --sing and tests).
    void waitIdle();
    // The last error (models failed to load, a phrase failed), for the log.
    std::string lastError() const;

    struct Engine;

private:
    DiffSinger() = default;
    struct Rendered {
        std::vector<int16_t> pcm;  // at the voicebank's rate
        size_t lead = 0;           // samples before the first beat
        int rate = 44100;
        bool ok = false;
    };
    void run();
    Rendered render(const std::vector<brain::SungNote>& notes);
    std::string key(const std::vector<brain::SungNote>& notes) const;
    bool loadCached(const std::string& key, Rendered& out) const;
    void saveCached(const std::string& key, const Rendered& r) const;

    std::string name_;
    std::string dir_;
    std::string ortLibDir_;
    std::string cacheDir_;
    DiffSingerOptions opt_;
    std::unique_ptr<Engine> engine_;
    bool failed_ = false;  // the models would not load: sing no more

    mutable std::mutex m_;
    std::condition_variable cv_;
    std::thread worker_;
    bool quit_ = false;
    // The phrase the toy waits for.
    bool liveWanted_ = false;
    bool liveDone_ = false;
    uint64_t liveId_ = 0;
    std::vector<brain::SungNote> live_;
    uint32_t liveRate_ = 16000;
    Rendered liveOut_;
    std::deque<std::vector<brain::SungNote>> background_;
    bool busy_ = false;
    std::string error_;
};

// .toy-sim/sing/Chiaki in the working folder or a folder above the program
// (like the speech models), unless given.
std::string findSingDir(const std::string& option, const char* argv0);

// Starts singing every song's lines (songPieces) in the background, both
// languages, so the games do not wait for them later. Returns how many phrases.
size_t prerenderSongs(DiffSinger& singer);

}  // namespace toy::sim
