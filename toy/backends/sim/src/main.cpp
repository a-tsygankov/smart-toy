// toy-sim: the toy core running on the desktop simulator backend (ADR 0002).
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <future>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "sim_app.hpp"
#include "sim_llm.hpp"
#include "sim_models.hpp"
#include "sim_page.hpp"
#include "sim_perf.hpp"
#include "sim_scenarios.hpp"
#include "sim_speech.hpp"
#include "sim_stt.hpp"
#include "sim_tinyasr.hpp"
#include "sim_sing.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#endif

#if TOY_SIM_HAS_SDL
#define SDL_MAIN_HANDLED
#include <SDL.h>
#endif

using namespace toy;

#ifdef _WIN32
namespace {
// The log is UTF-8 (Russian lines); the console's default OEM code page shows
// it as garbage. Switch to UTF-8 while toy-sim runs and put it back after.
struct Utf8Console {
    UINT out = GetConsoleOutputCP();
    UINT in = GetConsoleCP();
    Utf8Console() {
        SetConsoleOutputCP(CP_UTF8);
        SetConsoleCP(CP_UTF8);
    }
    ~Utf8Console() {
        SetConsoleOutputCP(out);
        SetConsoleCP(in);
    }
};
}  // namespace
#endif

namespace {
// The providers whose keys (or local servers) this computer has, in --llm-order.
std::vector<brain::ProviderConfig> llmProviders(const sim::Options& opt) {
    const sim::Secrets secrets = sim::Secrets::load(opt.secrets, opt.cloudSecrets);
    std::vector<std::string> order;
    for (size_t at = 0; at < opt.llmOrder.size();) {
        size_t comma = opt.llmOrder.find(',', at);
        if (comma == std::string::npos) comma = opt.llmOrder.size();
        if (comma > at) order.push_back(opt.llmOrder.substr(at, comma - at));
        at = comma + 1;
    }
    auto providers = brain::knownProviders(secrets.lookup(opt.llmLocal), order);
    for (auto& p : providers) p.keyFrom = secrets.keySource(p.name);
    return providers;
}
}  // namespace

namespace {
// --export-state and --import-state: the toy in --storage, without starting it.
int stateFiles(const sim::Options& opt, brain::Lang lang, hal::Storage& storage, const std::string& now) {
    if (opt.storageDir.empty()) {
        std::fprintf(stderr, "toy-sim: this toy keeps nothing: give its folder with --storage\n");
        return 2;
    }
    bridge::HalProfileStore profile(storage), talk(storage, "brain.talk"), marks(storage, "brain.feedback"),
        before(storage, "brain.before_import");
    brain::IntroductionScenario scenario(profile, lang);
    std::string text;
    brain::FeedbackBook feedback = marks.load(text) ? brain::FeedbackBook::parse(text) : brain::FeedbackBook{};
    bridge::StateDesk desk({scenario, feedback, profile, talk, marks, before, "desktop", sim::simBuildSha()});
    std::string problem;
    if (!opt.exportState.empty()) {
        const std::string file = desk.save(now);
        std::ofstream f(std::filesystem::u8path(opt.exportState), std::ios::binary | std::ios::trunc);
        f << file;
        f.close();
        if (!f) problem = "cannot write " + opt.exportState;
        else std::printf("Saved the toy to %s: %s\n", opt.exportState.c_str(), sim::stateLine(file, now).c_str());
    }
    if (problem.empty() && !opt.importState.empty()) {
        std::ifstream f(std::filesystem::u8path(opt.importState), std::ios::binary);
        const std::string file{std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
        if (!f) problem = "cannot read " + opt.importState;
        else problem = desk.load(file, opt.importAsIfNow, now);
        if (problem.empty()) std::printf("The toy now knows what is in %s: %s\n", opt.importState.c_str(), sim::stateLine(desk.save(now), now).c_str());
    }
    if (!problem.empty()) std::fprintf(stderr, "toy-sim: %s\n", problem.c_str());
    return problem.empty() ? 0 : 1;
}
}  // namespace

int main(int argc, char** argv) {
    const auto startedAt = std::chrono::steady_clock::now();
#ifdef _WIN32
    static Utf8Console utf8Console;
    // argv comes in the ANSI code page; take the UTF-8 command line so
    // Cyrillic (--say "Привет", paths) survives.
    std::vector<std::string> utf8Args;
    std::vector<char*> utf8Argv;
    int wargc = 0;
    if (LPWSTR* wargv = CommandLineToArgvW(GetCommandLineW(), &wargc)) {
        for (int i = 0; i < wargc; ++i) {
            const int n = WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, nullptr, 0, nullptr, nullptr);
            std::string a(n > 0 ? static_cast<size_t>(n - 1) : 0, '\0');
            if (n > 1) WideCharToMultiByte(CP_UTF8, 0, wargv[i], -1, a.data(), n, nullptr, nullptr);
            utf8Args.push_back(std::move(a));
        }
        LocalFree(wargv);
        for (auto& a : utf8Args) utf8Argv.push_back(a.data());
        utf8Argv.push_back(nullptr);
        argc = wargc;
        argv = utf8Argv.data();
    }
#endif
#if TOY_SIM_HAS_SDL
    SDL_SetMainReady();
#endif
    int code = 0;
    auto parsed = sim::parseOptions(argc, argv, code);
    if (!parsed) return code;
    const sim::Options& opt = *parsed;
    if (!opt.faceGallery.empty()) {
        double ms = 0;
        if (!sim::writeFaceGallery(opt.faceGallery, opt.display, &ms, opt.face == "eye")) {
            std::fprintf(stderr, "toy-sim: cannot write %s\n", opt.faceGallery.c_str());
            return 2;
        }
        std::printf("toy-sim: face gallery %dx%d tiles -> %s (%s face: %.2f ms a frame on this PC)\n",
                    opt.display.width, opt.display.height, opt.faceGallery.c_str(),
                    opt.face == "eye" ? "eye" : "plush", ms);
        return 0;
    }

    if (opt.listModels) {
        const auto web = sim::makeHttpClient();
        return sim::listModelsCommand(web.get(), llmProviders(opt));
    }

    if (!opt.scenarios.empty()) {
        const auto web = sim::makeHttpClient();
        return sim::runScenarioCommand(opt, web.get(), llmProviders(opt), sim::simBuildSha());
    }

#if !TOY_SIM_HAS_SDL
    if (!opt.headless) {
        std::fprintf(stderr, "toy-sim: built without SDL2, only --headless is available\n");
        return 2;
    }
#endif

    sim::SimConfig cfg;
    cfg.display = opt.display;
    cfg.sampleRate = opt.sampleRate;
    // Device mode talks to real hardware, so even headless runs keep real time.
    cfg.virtualTime = opt.headless && !opt.device;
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
    bridge::HalProfileStore talkStore(board.storage, "brain.talk");
    if (opt.forgetProfile) {
        profileStore.clear();
        talkStore.clear();
    }
    if (opt.showMemory) {
        std::string text;
        if (!profileStore.load(text)) {
            std::printf("The toy does not know anyone yet (storage: %s).\n",
                        opt.storageDir.empty() ? "memory" : opt.storageDir.c_str());
            return 0;
        }
        std::printf("%s", sim::memoryReport(brain::ChildProfile::parse(text)).c_str());
        std::string marks;
        bridge::HalProfileStore marksStore(board.storage, "brain.feedback");
        if (marksStore.load(marks) && !brain::FeedbackBook::parse(marks).empty())
            std::printf("%s", sim::feedbackReport(brain::FeedbackBook::parse(marks)).c_str());
        return 0;
    }
    const std::string timeNow = opt.now.empty() ? sim::localTimeString() : opt.now;
    if (!opt.exportState.empty() || !opt.importState.empty())
        return stateFiles(opt, lang, board.storage, timeNow);
    if (opt.exportMarks) {
        // One-time export of the saved marks (sim_cloud_marks.hpp, exportedMark).
        std::string text;
        bridge::HalProfileStore marksStore(board.storage, "brain.feedback");
        const brain::FeedbackBook book =
            marksStore.load(text) ? brain::FeedbackBook::parse(text) : brain::FeedbackBook{};
        if (book.empty()) {
            std::printf("No saved marks to export (storage: %s).\n",
                        opt.storageDir.empty() ? "memory" : opt.storageDir.c_str());
            return 0;
        }
        sim::CloudMarks::Config cc;
        cc.secretsPath = opt.cloudSecrets;
        if (!opt.cloudDb.empty()) cc.databaseId = opt.cloudDb;
        // No outbox file: a failed export is simply run again.
        sim::CloudMarks exporter(cc, sim::makeHttpClient(), [](const std::string& line) {
            std::fprintf(stderr, "toy-sim: %s\n", line.c_str());
        });
        for (const auto& note : book.notes()) exporter.submit(sim::exportedMark(note, sim::simBuildSha()));
        exporter.syncOnce();  // problems are logged above
        exporter.takeNotice();
        const size_t total = book.notes().size(), left = exporter.pending();
        if (left)
            std::printf("Exported %zu of %zu saved marks; %zu not sent. Fix the problem above and run "
                        "--export-marks again (marks already in the database are not stored twice).\n",
                        total - left, total, left);
        else
            std::printf("Exported all %zu saved marks (those already in the database were skipped).\n", total);
        return left ? 1 : 0;
    }
    // The toy's voice: a brain setting (voices.hpp), kept in storage. Headless
    // runs read it but never save it, so tests do not change the developer's choice.
    bridge::HalProfileStore voiceStore(board.storage, "brain.voice");
    brain::VoiceBox voices(&voiceStore);
    voices.load();
    // Named voice setups saved from the window's voice studio (Ctrl+V).
    bridge::HalProfileStore favouritesStore(board.storage, "brain.voice.favourites");
    const bool quickVoice = opt.headless && !opt.listVoices && opt.say.empty() && opt.sing.empty() &&
                            (opt.voice == "babble" || opt.voice == "none");
    sim::VoiceSources sources;
    sources.osVoices = !quickVoice;  // quick: only babble, no PowerShell or model scan
    if (!quickVoice) {
        const char* argv0 = argc > 0 ? argv[0] : nullptr;
        sources.ttsDir = sim::findTtsDir(opt.ttsDir, argv0);
        sources.sherpaLibDir = (std::filesystem::u8path(sim::findSttDir(opt.sttDir, argv0)) / "lib").u8string();
    }
    for (const auto& line : sim::registerVoices(voices, sources))
        if (!quickVoice) std::printf("toy-sim: voices: %s\n", line.c_str());
    const bool saveChoice = !opt.headless;
    if (opt.voice == "babble") {
        voices.select(brain::Lang::Ru, "babble", false);
    } else if (opt.voice == "system") {
        for (brain::Lang l : {brain::Lang::Ru, brain::Lang::En}) {
            for (const brain::VoiceInfo* v : voices.voicesFor(l)) {
                if (v->engine == "Windows" || v->engine == "macOS" || v->engine == "espeak-ng") {
                    voices.select(l, v->id, false);
                    break;
                }
            }
        }
    } else if (opt.voice != "auto" && opt.voice != "none") {
        const brain::VoiceInfo* v = voices.find(opt.voice);
        if (!v) {
            std::fprintf(stderr, "toy-sim: no voice \"%s\" on this PC; --list-voices shows them\n", opt.voice.c_str());
            return 2;
        }
        voices.select(v->speaks(lang) ? lang : (v->ru ? brain::Lang::Ru : brain::Lang::En), v->id, saveChoice);
    }
    if (opt.pitchSet) voices.setPitch(opt.pitch, saveChoice);
    if (opt.listVoices) {
        std::printf("pitch %+d semitones\n", voices.pitch());
        std::printf("R = Russian voice, E = English voice now (id, languages, name, licence)\n%s",
                    sim::voiceList(voices).c_str());
        return 0;
    }
    brain::SilentVoice silent;
    brain::Voice* voiceOrSilence = opt.voice == "none" ? static_cast<brain::Voice*>(&silent) : &voices;
    // The singing voice (sim_sing.hpp): a DiffSinger voicebank if downloaded.
    std::unique_ptr<sim::DiffSinger> singer;
    if (opt.singer == "auto" && opt.voice != "none" && opt.say.empty() && !opt.listVoices) {
        const char* argv0 = argc > 0 ? argv[0] : nullptr;
        const std::string dir = sim::findSingDir(opt.singDir, argv0);
        const std::string ortDir = (std::filesystem::u8path(sim::findSttDir(opt.sttDir, argv0)) / "lib").u8string();
        sim::DiffSingerOptions so;
        so.gender = opt.singGender;
        std::string err;
        singer = sim::DiffSinger::open(dir, ortDir, (std::filesystem::path(dir).parent_path() / "cache").string(), so,
                                       err);
        if (singer) std::printf("toy-sim: singer: %s (%s)\n", singer->name(), dir.c_str());
        else if (!opt.singDir.empty() || !opt.sing.empty()) std::printf("toy-sim: singer: none, %s\n", err.c_str());
    }
    if (!opt.say.empty()) {
        // Audition one line: how long the voice takes and what it sounds like.
        const auto t0 = std::chrono::steady_clock::now();
        voiceOrSilence->start(opt.say, lang, opt.sampleRate);
        std::vector<int16_t> pcm;
        while (!voiceOrSilence->poll(pcm)) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        const std::string w = sim::takeVoiceWarning();
        if (!w.empty()) std::fprintf(stderr, "toy-sim: %s\n", w.c_str());
        std::printf("toy-sim: say voice=%s lang=%s audio=%.2f s synthesis=%.0f ms pitch=%+d\n",
                    voiceOrSilence->name(), brain::toString(lang), pcm.size() / static_cast<double>(opt.sampleRate), ms,
                    voices.pitch());
        speakerWav.write(pcm.data(), pcm.size());  // --speaker-wav, if given
        return w.empty() ? 0 : 3;
    }

    if (!opt.sing.empty()) {
        // Audition a song: the toy's voice put onto the tune (music.hpp).
        const auto& list = brain::songs(lang);
        if (opt.sing == "list") {
            for (size_t i = 0; i < list.size(); ++i)
                std::printf("%zu  %s  (%s)\n", i, list[i].title, list[i].licence);
            return 0;
        }
        char* end = nullptr;
        const unsigned long n = std::strtoul(opt.sing.c_str(), &end, 10);
        if (end == opt.sing.c_str() || *end || n >= list.size()) {
            std::fprintf(stderr, "toy-sim: --sing takes a song number; --sing list shows them\n");
            return 2;
        }
        const brain::Song& song = list[n];
        std::vector<brain::Note> notes;
        for (size_t i = 0; i < song.lines.size(); ++i) {
            auto l = brain::songLine(song, i);
            for (auto& note : l) note.gap = false;
            notes.insert(notes.end(), l.begin(), l.end());
        }
        notes = brain::fillSlot(notes, lang == brain::Lang::Ru ? "Маша" : "Sasha");
        brain::Performer performer(*voiceOrSilence);
        performer.setSinger(singer.get());
        const auto t0 = std::chrono::steady_clock::now();
        performer.start({brain::singPart(notes, song.bpm, song.transpose)}, lang, opt.sampleRate);
        std::vector<int16_t> pcm;
        while (!performer.poll(pcm)) std::this_thread::sleep_for(std::chrono::milliseconds(2));
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        const std::string singerError = singer ? singer->lastError() : "";
        if (!singerError.empty()) std::fprintf(stderr, "toy-sim: singer: %s\n", singerError.c_str());
        std::printf("toy-sim: sing \"%s\" voice=%s lang=%s audio=%.2f s synthesis=%.0f ms\n", song.title,
                    singer && singerError.empty() ? singer->name() : voiceOrSilence->name(), brain::toString(lang),
                    pcm.size() / static_cast<double>(opt.sampleRate), ms);
        speakerWav.write(pcm.data(), pcm.size());
        return 0;
    }

    brain::IntroductionScenario scenario(profileStore, lang);
    scenario.setTalkStore(&talkStore);  // a restart goes on with the talk and the game
    scenario.setToday(sim::todayString());
    // Greetings follow the clock (ADR 0012); a headless run only has one when told the time.
    if (!opt.now.empty()) scenario.setClock([now = opt.now] { return now; });
    else if (!opt.headless) scenario.setClock(sim::localTimeString);
    // A grown-up's marks on what the toy said (feedback.hpp): kept apart from
    // the profile, so "start over" keeps them.
    bridge::HalProfileStore feedbackStore(board.storage, "brain.feedback");
    bridge::HalProfileStore beforeStore(board.storage, "brain.before_import");
    brain::FeedbackBook feedback;
    {
        std::string text;
        if (feedbackStore.load(text)) feedback = brain::FeedbackBook::parse(text);
    }
    scenario.setFeedback(&feedback);
    bridge::StateDesk state({scenario, feedback, profileStore, talkStore, feedbackStore, beforeStore, "desktop", sim::simBuildSha()});
    if (!opt.headless) state.tidy(timeNow);
    // Different jokes and riddles each run in the window; headless runs stay repeatable.
    if (!opt.headless)
        scenario.setSeed(static_cast<uint32_t>(std::chrono::system_clock::now().time_since_epoch().count()));
    if (opt.seed) scenario.setSeed(opt.seed);
    std::unique_ptr<sim::SherpaRecognizer> sherpa;
    std::unique_ptr<sim::TinyAsrRecognizer> tinyasr;
    std::string sttError;
    if (withBrain && (opt.stt == "auto" || opt.stt == "sherpa")) {
        const std::string dir = sim::findSttDir(opt.sttDir, argc > 0 ? argv[0] : nullptr);
        std::printf("toy-sim: loading speech recognition from %s ...\n", dir.c_str());
        std::fflush(stdout);
        sherpa = sim::SherpaRecognizer::open(dir, sttError);
        if (!sherpa && opt.stt == "sherpa") {
            std::fprintf(stderr, "toy-sim: %s\n", sttError.c_str());
            return 2;
        }
    }
    if (withBrain && !sherpa && opt.stt != "typed") {
        const std::string root = sim::findSttDir(opt.sttDir, argc > 0 ? argv[0] : nullptr, "tinyasr");
        const std::string dir = (std::filesystem::u8path(root) / "tinyasr").u8string();
        std::string err;
        // With auto, only a TinyASR that is there is worth a word.
        if (opt.stt == "tinyasr" || std::filesystem::exists(std::filesystem::u8path(dir))) {
            tinyasr = sim::TinyAsrRecognizer::open(dir, err);
            if (!tinyasr) std::fprintf(stderr, "toy-sim: %s\n", err.c_str());
            if (!tinyasr && opt.stt == "tinyasr") return 2;
        }
        if (!tinyasr) {
            std::fprintf(stderr, "toy-sim: %s\n", sttError.c_str());
            std::fprintf(stderr, "toy-sim: no speech recognition; type the child's words (Enter)\n");
        }
    }
    brain::Recognizer* ears = sherpa ? static_cast<brain::Recognizer*>(sherpa.get()) : tinyasr.get();
    std::thread warmUp;
    if (sherpa && !opt.headless) warmUp = std::thread([&sherpa] { sherpa->warmUp(); });
    sim::ChildRecognizer recognizer(board, ears);
    brain::Voice* voice = voiceOrSilence;
    // Declared before the link: it may still be waiting on the LLM when destroyed.
    std::unique_ptr<sim::PerfLog> perf;  // the chain below writes to it
    std::unique_ptr<brain::HttpClient> http;
    sim::Trail trail;  // before the models: their threads may still write to it
    std::unique_ptr<sim::ModelSwitch> models;
    sim::App* appPtr = nullptr;
    bridge::LocalBrainLink link(scenario, recognizer, *voice, opt.sampleRate,
                                [&](const char* who, const std::string& text) {
                                    if (appPtr) sim::logSpeech(*appPtr, who, text);
                                });

    link.setAsyncRecognition(!opt.headless);
    if (singer) {
        link.setSinger(singer.get());
        // The songs are sung ahead of time (kept on disk after the first run).
        if (withBrain) sim::prerenderSongs(*singer);
    }

    // What all this costs: load, turn times and requests to models.
    if (!opt.storageDir.empty() && (opt.perfLog == "on" || (opt.perfLog == "auto" && !opt.headless))) {
        perf = std::make_unique<sim::PerfLog>(opt.storageDir + "/perf", sim::simBuildSha());
        link.setOnTurn([&perf](const bridge::TurnTrace& t) { perf->turn(t); });
    }

    // LLM understanding: the providers whose keys are present, in order, then
    // the offline rules. Keys are never printed.
    if (withBrain && opt.llm == "auto") {
        auto providers = llmProviders(opt);
        http = sim::makeHttpClient();
        std::printf("toy-sim: llm providers:");
        for (const auto& p : providers)
            std::printf(" %s%s", p.name.c_str(), p.keyFrom.empty() ? "" : (" (key from " + p.keyFrom + ")").c_str());
        std::printf("%s\n", providers.empty() ? " none (offline script)" : "");
        if (!http) std::printf("toy-sim: no HTTPS in this build (install libcurl); offline script\n");
        if (http) {
            // The choice made in the page; headless runs stay repeatable.
            const bool keepsChoice = !opt.headless && !opt.storageDir.empty();
            models = std::make_unique<sim::ModelSwitch>(*http, std::move(providers), [&trail](const std::string& line) {
                trail.add("llm", line);
                std::printf("toy-sim: %s\n", line.c_str());
                std::fflush(stdout);
            }, keepsChoice ? opt.storageDir + "/llm.json" : std::string(),
            [&perf](const brain::LlmCall& c, const std::string&) {
                if (perf) perf->call(c);
            });
            models->restore(opt.llmLocal != "auto" || !opt.llmOrder.empty());
            if (models->choice().own) std::printf("toy-sim: llm: your own server, as chosen in the window\n");
            link.setUnderstander(models->chain());
            if (!opt.headless) models->prepare();
        }
        std::fflush(stdout);
    }
    // Written conversations against any of the models (the page's Scenarios), apart from the toy itself.
    std::unique_ptr<sim::ScenarioPage> scenarios;
    std::unique_ptr<brain::HttpClient> scenarioHttp;
    if (!opt.headless && !opt.classicWindow) {
        scenarioHttp = sim::makeHttpClient();
        scenarios = std::make_unique<sim::ScenarioPage>(scenarioHttp.get(), llmProviders(opt), sim::simBuildSha(),
                                                        opt.storageDir.empty() ? "" : opt.storageDir + "/runs");
        if (opt.cloudMarks != "off") scenarios->useCloud(opt);
    }
    core::CoreConfig coreCfg;
    core::parseFaceStyle(opt.face, coreCfg.face);
    coreCfg.character.lively = !opt.calm;
    if (!opt.headless) coreCfg.calmFrameIntervalMs = 66;  // an open window should not keep the PC busy
    // With no window and no picture to save, drawing is nearly all of the run's work.
    if (opt.headless && opt.screenshot.empty()) coreCfg.pictureEvery = 6;
    if (!opt.headless) coreCfg.maxCaptureMs = 20000;  // a child may think aloud; the window ends the turn
    coreCfg.volumePercent = opt.volumePercent;
    coreCfg.handsFree = opt.handsFree;
    coreCfg.together = opt.handsFree;
    scenario.setHandsFreeSongs(opt.handsFree);
    // Talking without a squeeze needs somebody who understands speech; headless scripts give the words.
    const bool canOpenTalk = withBrain && (ears || opt.headless);
    core::ToyCore toyCore(board.board(), coreCfg, withBrain ? &link : nullptr);

    // What the goggle eye's info panel adds to the core's own status.
    toyCore.setInfoLines({std::string("brain ") + (withBrain ? "local (in the sim)" : "parrot"),
                          "link: sim, no Wi-Fi"});
    sim::App app{opt, board, toyCore, script, micSource, speakerWav};
    sim::Conversation conversation;
    app.conversation = &conversation;
    sim::PageLog pageLog;
    app.pageLog = &pageLog;
    app.trail = &trail;
    app.scenarios = scenarios.get();
    app.perf = perf.get();
    if (withBrain) {
        app.scenario = &scenario;
        app.link = &link;
        app.canOpenTalk = canOpenTalk;
        sim::setOpenTalk(app, opt.duplex && opt.handsFree);
        app.voice = voice;
        app.voices = &voices;
        app.favouritesStore = &favouritesStore;
        app.hearing = recognizer.name();
        app.feedback = &feedback;
        app.state = &state;
        app.feedbackStore = &feedbackStore;
        app.models = models.get();
        app.llm = app.chain = models ? models->chain() : nullptr;
        app.llmOn = app.llm != nullptr;  // the link was given the chain above
        const brain::VoiceInfo* cur = voices.current(lang);
        std::printf("toy-sim: brain=introduction lang=%s voice=%s pitch=%+d recognizer=%s\n", opt.lang.c_str(),
                    opt.voice == "none" ? "none" : cur ? cur->label().c_str() : "babble", voices.pitch(),
                    recognizer.name());
    }
    appPtr = &app;
    std::unique_ptr<sim::DevicePump> device;
    // A window always offers itself to devices on the network (beacon with
    // its status, spec §3) unless --no-device; headless only with --device.
    const bool deviceOn = opt.device || (!opt.headless && !opt.noDevice);
    if (deviceOn) {
        device = std::make_unique<sim::DevicePump>(board, toyCore, [](const std::string& line) {
            std::printf("toy-sim: device: %s\n", line.c_str());
            std::fflush(stdout);
        });
        sim::DevicePumpConfig dc;
        dc.server.port = opt.devicePort;
        dc.server.token = opt.deviceToken;
        dc.server.name = opt.deviceName;
        dc.server.discovery = opt.deviceDiscovery;
        dc.style = opt.deviceStyle;
        dc.followDisplay = opt.deviceFollowDisplay;
        dc.laptopSpeaker = opt.deviceLaptopSpeaker;
        dc.simulateLink = opt.linkSim;
        dc.link.latencyMs = opt.linkLatencyMs;
        dc.link.jitterMs = opt.linkJitterMs;
        dc.link.stallsPerMin = opt.linkStallsPerMin;
        dc.link.seed = static_cast<uint32_t>(std::chrono::steady_clock::now().time_since_epoch().count()) | 1u;
        dc.sysinfo.push_back(std::string("brain ") + (withBrain ? "intro" : "parrot") + ", hearing " + app.hearing);
        if (withBrain && app.llm) dc.sysinfo.push_back("LLM on");
        if (withBrain)
            dc.status = [&scenario](link::SimStatus& st) {
                st.toy = scenario.profile().toyName;
                st.lang = scenario.lang() == brain::Lang::En ? "en" : "ru";
            };
        std::string err;
        bool started = device->start(dc, err);
        if (!started && !opt.device) {
            // Not asked for: another toy-sim may hold the port; take any free one.
            dc.server.port = 0;
            started = device->start(dc, err);
        }
        if (!started) {
            std::fprintf(stderr, "toy-sim: device mode: %s\n", err.c_str());
            if (opt.device) return 2;
            device.reset();
        }
    }
    if (device) {
        std::printf("toy-sim: device mode: waiting for the front device on %s%s%s\n", device->url().c_str(),
                    opt.deviceDiscovery ? " (discovery on UDP 47800)" : "",
                    opt.deviceToken.empty() ? "" : " (pairing token required)");
        std::fflush(stdout);
        app.device = device.get();
    }
    // New marks go to the hosted simulator's D1 database too (sim_cloud_marks.hpp).
    std::unique_ptr<sim::CloudMarks> cloudMarks;
    if (withBrain && (opt.cloudMarks == "on" || (opt.cloudMarks == "auto" && !opt.headless))) {
        sim::CloudMarks::Config cc;
        cc.secretsPath = opt.cloudSecrets;
        if (!opt.cloudDb.empty()) cc.databaseId = opt.cloudDb;
        if (!opt.storageDir.empty()) cc.outboxPath = opt.storageDir + "/cloud-marks-outbox.jsonl";
        cloudMarks = std::make_unique<sim::CloudMarks>(cc, sim::makeHttpClient(), [](const std::string& line) {
            std::fprintf(stderr, "toy-sim: %s\n", line.c_str());
        });
        cloudMarks->start();
        app.cloudMarks = cloudMarks.get();
    }
    // The LLM check behind the window's status light; one at a time.
    if (models) app.checkLlm = [&models] { models->check(); };
    toyCore.begin();
    if (withBrain && !opt.band.empty()) {
        scenario.setBandOverride(opt.band == "auto" ? "" : opt.band);
        std::printf("toy-sim: age band %s%s\n", brain::toString(scenario.band()), opt.band == "auto" ? " (from the age)" : " (pinned)");
    }
    if (perf)
        perf->ready(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - startedAt).count());
    int rc = 2;
    if (opt.headless) rc = sim::runHeadless(app);
#if TOY_SIM_HAS_SDL
    else rc = sim::runWindow(app);
#endif
    if (perf) perf->sample();  // the time since the last one
    if (cloudMarks) cloudMarks->flush(10000);  // a mark made just before quitting
    if (warmUp.joinable()) warmUp.join();
    return rc;
}
