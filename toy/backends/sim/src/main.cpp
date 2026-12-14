// toy-sim: the toy core running on the desktop simulator backend (ADR 0002).
#include <cstdio>
#include <fstream>
#include <iterator>
#include <memory>
#include <thread>

#include "sim_app.hpp"
#include "sim_speech.hpp"
#include "sim_stt.hpp"

#if TOY_SIM_HAS_SDL
#define SDL_MAIN_HANDLED
#include <SDL.h>
#endif

using namespace toy;

int main(int argc, char** argv) {
#if TOY_SIM_HAS_SDL
    SDL_SetMainReady();
#endif
    int code = 0;
    auto parsed = sim::parseOptions(argc, argv, code);
    if (!parsed) return code;
    const sim::Options& opt = *parsed;

#if !TOY_SIM_HAS_SDL
    if (!opt.headless) {
        std::fprintf(stderr, "toy-sim: built without SDL2, only --headless is available\n");
        return 2;
    }
#endif

    sim::SimConfig cfg;
    cfg.display = opt.display;
    cfg.sampleRate = opt.sampleRate;
    cfg.virtualTime = opt.headless;
    cfg.storageDir = opt.storageDir;
    sim::SimBoard board(cfg);

    if (!opt.cameraJpeg.empty()) {
        std::ifstream f(opt.cameraJpeg, std::ios::binary);
        if (!f) {
            std::fprintf(stderr, "toy-sim: cannot open %s\n", opt.cameraJpeg.c_str());
            return 2;
        }
        board.camera.setImage({std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()});
    }

    sim::Script script;
    if (!opt.script.empty()) {
        std::string err;
        if (!script.load(opt.script, err)) {
            std::fprintf(stderr, "toy-sim: %s\n", err.c_str());
            return 2;
        }
    }

    std::vector<int16_t> wav;
    if (opt.mic == sim::MicMode::Wav) {
        std::string err;
        if (!sim::readWav(opt.micWav, opt.sampleRate, wav, err)) {
            std::fprintf(stderr, "toy-sim: %s\n", err.c_str());
            return 2;
        }
    }
    sim::MicSource micSource(opt.mic, opt.sampleRate, opt.toneHz, std::move(wav));

    sim::WavWriter speakerWav;
    if (!opt.speakerWav.empty() && !speakerWav.open(opt.speakerWav, opt.sampleRate)) {
        std::fprintf(stderr, "toy-sim: cannot write %s\n", opt.speakerWav.c_str());
        return 2;
    }

    // The local brain: simulated recognition -> introduction scenario -> voice.
    const bool withBrain = opt.brain == "intro";
    brain::Lang lang = brain::Lang::Ru;
    brain::parseLang(opt.lang, lang);
    bridge::HalProfileStore profileStore(board.storage);
    if (opt.forgetProfile) profileStore.clear();
    brain::IntroductionScenario scenario(profileStore, lang);
    std::unique_ptr<sim::SherpaRecognizer> sherpa;
    if (withBrain && opt.stt != "typed") {
        const std::string dir = sim::findSttDir(opt.sttDir, argc > 0 ? argv[0] : nullptr);
        std::string err;
        std::printf("toy-sim: loading speech recognition from %s ...\n", dir.c_str());
        std::fflush(stdout);
        sherpa = sim::SherpaRecognizer::open(dir, err);
        if (!sherpa) {
            std::fprintf(stderr, "toy-sim: %s\n", err.c_str());
            if (opt.stt == "sherpa") return 2;
            std::fprintf(stderr, "toy-sim: no speech recognition; type the child's words (Enter)\n");
        }
    }
    std::thread warmUp;
    if (sherpa && !opt.headless) warmUp = std::thread([&sherpa] { sherpa->warmUp(); });
    sim::ChildRecognizer recognizer(board, sherpa.get());
    std::unique_ptr<brain::Voice> voice = sim::makeVoice(opt.voice);
    sim::App* appPtr = nullptr;
    bridge::LocalBrainLink link(scenario, recognizer, *voice, opt.sampleRate,
                                [&](const char* who, const std::string& text) {
                                    if (appPtr) sim::logSpeech(*appPtr, who, text);
                                });

    link.setAsyncRecognition(!opt.headless);
    core::ToyCore toyCore(board.board(), {}, withBrain ? &link : nullptr);

    sim::App app{opt, board, toyCore, script, micSource, speakerWav};
    if (withBrain) {
        app.scenario = &scenario;
        app.link = &link;
        app.voice = voice.get();
        app.hearing = recognizer.name();
        std::printf("toy-sim: brain=introduction lang=%s voice=%s recognizer=%s\n", opt.lang.c_str(), voice->name(),
                    recognizer.name());
    }
    appPtr = &app;
    toyCore.begin();
    int rc = 2;
    if (opt.headless) rc = sim::runHeadless(app);
#if TOY_SIM_HAS_SDL
    else rc = sim::runWindow(app);
#endif
    if (warmUp.joinable()) warmUp.join();
    return rc;
}
