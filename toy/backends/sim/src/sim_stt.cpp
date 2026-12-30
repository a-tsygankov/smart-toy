#include "sim_stt.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <thread>

#include "sherpa-onnx/c-api.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace fs = std::filesystem;

namespace toy::sim {

struct SherpaRecognizer::Api {
#ifdef _WIN32
    HMODULE lib = nullptr;
#else
    void* lib = nullptr;
#endif
    decltype(&SherpaOnnxCreateOfflineRecognizer) create = nullptr;
    decltype(&SherpaOnnxDestroyOfflineRecognizer) destroy = nullptr;
    decltype(&SherpaOnnxCreateOfflineStream) createStream = nullptr;
    decltype(&SherpaOnnxDestroyOfflineStream) destroyStream = nullptr;
    decltype(&SherpaOnnxAcceptWaveformOffline) accept = nullptr;
    decltype(&SherpaOnnxDecodeOfflineStream) decode = nullptr;
    decltype(&SherpaOnnxGetOfflineStreamResult) result = nullptr;
    decltype(&SherpaOnnxDestroyOfflineRecognizerResult) destroyResult = nullptr;

    void* sym(const char* name) {
#ifdef _WIN32
        return reinterpret_cast<void*>(GetProcAddress(lib, name));
#else
        return dlsym(lib, name);
#endif
    }
    ~Api() {
#ifdef _WIN32
        if (lib) FreeLibrary(lib);
#else
        if (lib) dlclose(lib);
#endif
    }
};

namespace {
template <typename F>
bool bind(SherpaRecognizer::Api& a, F& fn, const char* name) {
    fn = reinterpret_cast<F>(a.sym(name));
    return fn != nullptr;
}

// For sherpa-onnx, which opens some files by the system's code page. A folder
// that has no name in it must not end the program.
std::string narrow(const fs::path& p) {
    try {
        return p.string();
    } catch (const std::exception&) {
        return p.u8string();
    }
}

std::string firstExisting(const fs::path& dir, std::initializer_list<const char*> names) {
    for (const char* n : names)
        if (fs::exists(dir / n)) return narrow(dir / n);
    return "";
}
}  // namespace

std::unique_ptr<SherpaRecognizer> SherpaRecognizer::open(const std::string& dirStr, std::string& error) {
    const fs::path dir = fs::u8path(dirStr);
    const fs::path libDir = dir / "lib";
    const fs::path model = dir / "model";
    std::unique_ptr<SherpaRecognizer> r(new SherpaRecognizer());
    r->api_ = std::make_unique<Api>();
    Api& a = *r->api_;
#ifdef _WIN32
    const fs::path libPath = libDir / "sherpa-onnx-c-api.dll";
    // Altered search path: onnxruntime.dll is found next to the library.
    a.lib = LoadLibraryExW(libPath.wstring().c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
#elif defined(__APPLE__)
    // The macOS build finds libonnxruntime.dylib next to itself (@loader_path).
    const fs::path libPath = libDir / "libsherpa-onnx-c-api.dylib";
    a.lib = dlopen(libPath.string().c_str(), RTLD_NOW | RTLD_LOCAL);
#else
    const fs::path libPath = libDir / "libsherpa-onnx-c-api.so";
    a.lib = dlopen(libPath.string().c_str(), RTLD_NOW | RTLD_LOCAL);
#endif
    if (!a.lib) {
        error = "cannot load " + libPath.u8string() + " (run toy/tools/get-stt to download it)";
        return nullptr;
    }
    if (!bind(a, a.create, "SherpaOnnxCreateOfflineRecognizer") ||
        !bind(a, a.destroy, "SherpaOnnxDestroyOfflineRecognizer") ||
        !bind(a, a.createStream, "SherpaOnnxCreateOfflineStream") ||
        !bind(a, a.destroyStream, "SherpaOnnxDestroyOfflineStream") ||
        !bind(a, a.accept, "SherpaOnnxAcceptWaveformOffline") ||
        !bind(a, a.decode, "SherpaOnnxDecodeOfflineStream") ||
        !bind(a, a.result, "SherpaOnnxGetOfflineStreamResult") ||
        !bind(a, a.destroyResult, "SherpaOnnxDestroyOfflineRecognizerResult")) {
        error = libPath.u8string() + " is missing sherpa-onnx functions (wrong version?)";
        return nullptr;
    }

    const std::string encoder = firstExisting(model, {"encoder.int8.onnx", "encoder.onnx"});
    const std::string decoder = firstExisting(model, {"decoder.int8.onnx", "decoder.onnx"});
    const std::string joiner = firstExisting(model, {"joiner.int8.onnx", "joiner.onnx"});
    const std::string tokens = firstExisting(model, {"tokens.txt"});
    if (encoder.empty() || decoder.empty() || joiner.empty() || tokens.empty()) {
        error = "no Parakeet model in " + model.u8string() + " (run toy/tools/get-stt to download it)";
        return nullptr;
    }

    SherpaOnnxOfflineRecognizerConfig cfg;
    std::memset(&cfg, 0, sizeof cfg);
    cfg.feat_config.sample_rate = 16000;
    cfg.feat_config.feature_dim = 80;
    cfg.model_config.transducer.encoder = encoder.c_str();
    cfg.model_config.transducer.decoder = decoder.c_str();
    cfg.model_config.transducer.joiner = joiner.c_str();
    cfg.model_config.tokens = tokens.c_str();
    cfg.model_config.num_threads = static_cast<int32_t>(std::clamp(std::thread::hardware_concurrency() / 2, 1u, 4u));
    cfg.model_config.provider = "cpu";
    cfg.model_config.model_type = "nemo_transducer";
    cfg.decoding_method = "greedy_search";
    r->recognizer_ = a.create(&cfg);
    if (!r->recognizer_) {
        error = "sherpa-onnx could not load the model in " + model.u8string();
        return nullptr;
    }
    return r;
}

SherpaRecognizer::~SherpaRecognizer() {
    if (api_ && recognizer_) api_->destroy(static_cast<const SherpaOnnxOfflineRecognizer*>(recognizer_));
}

void SherpaRecognizer::warmUp() {
    std::vector<int16_t> noise(16000);
    uint32_t x = 12345;
    for (auto& s : noise) {
        x = x * 1103515245u + 12345u;
        s = static_cast<int16_t>(static_cast<int>((x >> 16) % 2000) - 1000);
    }
    transcribe(noise, 16000, brain::Lang::Ru);
}

std::string SherpaRecognizer::transcribe(const std::vector<int16_t>& pcm, uint32_t sampleRate, brain::Lang) {
    std::lock_guard<std::mutex> lock(m_);
    if (pcm.empty()) return "";
    // Skip near-silence: the model can invent words from room noise.
    int peak = 0;
    for (int16_t s : pcm) peak = std::max(peak, std::abs(static_cast<int>(s)));
    if (peak < 600) return "";
    std::vector<float> samples(pcm.size() + sampleRate / 4, 0.0f);  // + 250 ms of tail silence
    for (size_t i = 0; i < pcm.size(); ++i) samples[i] = pcm[i] / 32768.0f;
    auto* rec = static_cast<const SherpaOnnxOfflineRecognizer*>(recognizer_);
    const SherpaOnnxOfflineStream* stream = api_->createStream(rec);
    if (!stream) return "";
    api_->accept(stream, static_cast<int32_t>(sampleRate), samples.data(), static_cast<int32_t>(samples.size()));
    api_->decode(rec, stream);
    std::string text;
    if (const SherpaOnnxOfflineRecognizerResult* res = api_->result(stream)) {
        if (res->text) text = res->text;
        api_->destroyResult(res);
    }
    api_->destroyStream(stream);
    // Trim spaces.
    const auto b = text.find_first_not_of(' ');
    const auto e = text.find_last_not_of(' ');
    return b == std::string::npos ? "" : text.substr(b, e - b + 1);
}

std::string ChildRecognizer::transcribe(const std::vector<int16_t>& pcm, uint32_t sampleRate, brain::Lang hint) {
    if (!sim_.childSays.empty()) {
        std::string s = sim_.childSays.front();
        sim_.childSays.pop_front();
        return s;
    }
    return speech_ ? speech_->transcribe(pcm, sampleRate, hint) : "";
}

std::string findSttDir(const std::string& option, const char* argv0, const char* holds) {
    if (!option.empty()) return option;
    std::error_code ec;
    std::vector<fs::path> candidates = {fs::path(".toy-sim") / "stt", fs::path("stt")};
    if (argv0 && *argv0) {
        const fs::path exe = fs::absolute(fs::u8path(argv0), ec).parent_path();
        candidates.push_back(exe / "stt");
        // build\toy\Release\toy-sim.exe -> repo root .toy-sim\stt
        for (fs::path p = exe; !p.empty() && p != p.root_path(); p = p.parent_path())
            candidates.push_back(p / ".toy-sim" / "stt");
    }
    for (const auto& c : candidates)
        if (fs::exists(c / holds, ec)) return c.u8string();
    return (fs::path(".toy-sim") / "stt").u8string();
}

}  // namespace toy::sim
