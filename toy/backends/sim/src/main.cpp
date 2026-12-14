// toy-sim: the toy core running on the desktop simulator backend (ADR 0002).
#include <cstdio>
#include <fstream>
#include <iterator>
#include <memory>

#include "sim_app.hpp"
#include "sim_speech.hpp"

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
    sim::ScriptedRecognizer recognizer(board);
    std::unique_ptr<brain::Voice> voice = sim::makeVoice(opt.voice);
    sim::App* appPtr = nullptr;
    bridge::LocalBrainLink link(scenario, recognizer, *voice, opt.sampleRate,
                                [&](const char* who, const std::string& text) {
                                    if (appPtr) sim::logSpeech(*appPtr, who, text);
                                });

    core::ToyCore toyCore(board.board(), {}, withBrain ? &link : nullptr);

    sim::App app{opt, board, toyCore, script, micSource, speakerWav};
    if (withBrain) {
        app.scenario = &scenario;
        app.link = &link;
        app.voice = voice.get();
        std::printf("toy-sim: brain=introduction lang=%s voice=%s recognizer=%s\n", opt.lang.c_str(), voice->name(),
                    recognizer.name());
    }
    appPtr = &app;
    toyCore.begin();
    if (opt.headless) return sim::runHeadless(app);
#if TOY_SIM_HAS_SDL
    return sim::runWindow(app);
#else
    return 2;
#endif
}
