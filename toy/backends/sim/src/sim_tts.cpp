#include "sim_tts.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <thread>

#include "sherpa-onnx/c-api.h"
#include "toy/brain/text.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace fs = std::filesystem;

namespace toy::sim {

namespace {

struct Library {
#ifdef _WIN32
    HMODULE h = nullptr;
#else
    void* h = nullptr;
#endif
    bool open(const fs::path& path) {
#ifdef _WIN32
        // Altered search path: dependencies (onnxruntime.dll) are found next to it.
        h = LoadLibraryExW(path.wstring().c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
#else
        h = dlopen(path.string().c_str(), RTLD_NOW | RTLD_LOCAL);
#endif
        return h != nullptr;
    }
    void* sym(const char* name) const {
#ifdef _WIN32
        return reinterpret_cast<void*>(GetProcAddress(h, name));
#else
        return dlsym(h, name);
#endif
    }
    template <typename F>
    bool bind(F& fn, const char* name) const {
        fn = reinterpret_cast<F>(sym(name));
        return fn != nullptr;
    }
    ~Library() {
#ifdef _WIN32
        if (h) FreeLibrary(h);
#else
        if (h) dlclose(h);
#endif
    }
};

std::string firstExisting(const fs::path& dir, std::initializer_list<const char*> names) {
    std::error_code ec;
    for (const char* n : names)
        if (fs::exists(dir / n, ec)) return (dir / n).string();
    return "";
}

// The Piper model in a folder: the one .onnx file.
std::string piperModel(const fs::path& dir) {
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(dir, ec))
        if (e.path().extension() == ".onnx") return e.path().string();
    return "";
}

#ifdef _WIN32
constexpr const char* kSherpaLib = "sherpa-onnx-c-api.dll";
#elif defined(__APPLE__)
constexpr const char* kSherpaLib = "libsherpa-onnx-c-api.dylib";
#else
constexpr const char* kSherpaLib = "libsherpa-onnx-c-api.so";
#endif

}  // namespace

// --------------------------------------------------------------- sherpa-onnx

struct SherpaTts::Api {
    Library lib;
    decltype(&SherpaOnnxCreateOfflineTts) create = nullptr;
    decltype(&SherpaOnnxDestroyOfflineTts) destroy = nullptr;
    decltype(&SherpaOnnxOfflineTtsGenerateWithConfig) generate = nullptr;
    decltype(&SherpaOnnxDestroyOfflineTtsGeneratedAudio) destroyAudio = nullptr;
};

SherpaTts::SherpaTts(Kind kind, std::string libDir, std::string modelDir)
    : kind_(kind), libDir_(std::move(libDir)), modelDir_(std::move(modelDir)) {}

SherpaTts::~SherpaTts() {
    if (api_ && tts_) api_->destroy(static_cast<const SherpaOnnxOfflineTts*>(tts_));
}

bool SherpaTts::looksComplete(Kind kind, const std::string& modelDir) {
    const fs::path d(modelDir);
    std::error_code ec;
    if (kind == Kind::Supertonic)
        return fs::exists(d / "tts.json", ec) && fs::exists(d / "voice.bin", ec) &&
               fs::exists(d / "unicode_indexer.bin", ec);
    return fs::exists(d / "tokens.txt", ec) && !piperModel(d).empty();
}

bool SherpaTts::load(std::string& error) {
    if (tts_) return true;
    if (failed_) {
        error = loadError_;
        return false;
    }
    auto fail = [&](const std::string& e) {
        failed_ = true;
        loadError_ = error = e;
        return false;
    };
    api_ = std::make_unique<Api>();
    Api& a = *api_;
    const fs::path libPath = fs::u8path(libDir_) / kSherpaLib;
    if (!a.lib.open(libPath)) return fail("cannot load " + libPath.u8string() + " (run toy/tools/get-tts)");
    if (!a.lib.bind(a.create, "SherpaOnnxCreateOfflineTts") || !a.lib.bind(a.destroy, "SherpaOnnxDestroyOfflineTts") ||
        !a.lib.bind(a.generate, "SherpaOnnxOfflineTtsGenerateWithConfig") ||
        !a.lib.bind(a.destroyAudio, "SherpaOnnxDestroyOfflineTtsGeneratedAudio"))
        return fail(libPath.u8string() + " has no text-to-speech functions (wrong version?)");

    const fs::path d(modelDir_);
    SherpaOnnxOfflineTtsConfig cfg;
    std::memset(&cfg, 0, sizeof cfg);
    cfg.model.num_threads = static_cast<int32_t>(std::clamp(std::thread::hardware_concurrency() / 2, 1u, 4u));
    cfg.model.provider = "cpu";
    cfg.max_num_sentences = 1;
    // Strings must outlive create().
    std::string s1, s2, s3, s4, s5, s6, s7;
    if (kind_ == Kind::Supertonic) {
        s1 = firstExisting(d, {"duration_predictor.int8.onnx", "duration_predictor.onnx"});
        s2 = firstExisting(d, {"text_encoder.int8.onnx", "text_encoder.onnx"});
        s3 = firstExisting(d, {"vector_estimator.int8.onnx", "vector_estimator.onnx"});
        s4 = firstExisting(d, {"vocoder.int8.onnx", "vocoder.onnx"});
        s5 = (d / "tts.json").string();
        s6 = (d / "unicode_indexer.bin").string();
        s7 = (d / "voice.bin").string();
        if (s1.empty() || s2.empty() || s3.empty() || s4.empty())
            return fail("Supertonic model incomplete in " + modelDir_ + " (run toy/tools/get-tts)");
        cfg.model.supertonic.duration_predictor = s1.c_str();
        cfg.model.supertonic.text_encoder = s2.c_str();
        cfg.model.supertonic.vector_estimator = s3.c_str();
        cfg.model.supertonic.vocoder = s4.c_str();
        cfg.model.supertonic.tts_json = s5.c_str();
        cfg.model.supertonic.unicode_indexer = s6.c_str();
        cfg.model.supertonic.voice_style = s7.c_str();
    } else {
        s1 = piperModel(d);
        s2 = (d / "tokens.txt").string();
        if (s1.empty()) return fail("no Piper model in " + modelDir_ + " (run toy/tools/get-tts)");
        cfg.model.vits.model = s1.c_str();
        cfg.model.vits.tokens = s2.c_str();
        // Piper's own defaults (the voices' .onnx.json files use the same).
        cfg.model.vits.noise_scale = 0.667f;
        cfg.model.vits.noise_scale_w = 0.8f;
        cfg.model.vits.length_scale = 1.0f;
    }
    tts_ = a.create(&cfg);
    if (!tts_) return fail("sherpa-onnx could not load the voice in " + modelDir_);
    return true;
}

std::vector<float> SherpaTts::generate(const std::string& text, int sid, const std::string& lang,
                                       const std::vector<std::u32string>& phonemes, int& rate, std::string& error) {
    std::lock_guard<std::mutex> lock(m_);
    std::vector<float> out;
    if (!load(error)) return out;
    SherpaOnnxGenerationConfig g;
    std::memset(&g, 0, sizeof g);
    g.sid = sid;
    g.speed = 1.0f;
    g.silence_scale = 0.2f;
    std::string extra;
    std::vector<int32_t> cps, lens;
    if (kind_ == Kind::Supertonic) {
        g.num_steps = 8;
        g.speed = 1.15f;  // its default pace is slow for a lively toy
        extra = "{\"lang\": \"" + lang + "\"}";
        g.extra = extra.c_str();
    } else {
        for (const auto& s : phonemes) {
            if (s.empty()) continue;
            for (char32_t c : s) cps.push_back(static_cast<int32_t>(c));
            lens.push_back(static_cast<int32_t>(s.size()));
        }
        if (lens.empty()) return out;
        g.phoneme_codepoints = cps.data();
        g.phoneme_codepoints_lens = lens.data();
        g.phoneme_codepoints_num_sentences = static_cast<int32_t>(lens.size());
    }
    const auto* tts = static_cast<const SherpaOnnxOfflineTts*>(tts_);
    const SherpaOnnxGeneratedAudio* audio = api_->generate(tts, text.c_str(), &g, nullptr, nullptr);
    if (!audio) {
        error = "sherpa-onnx could not speak this text";
        return out;
    }
    if (audio->n > 0 && audio->samples) out.assign(audio->samples, audio->samples + audio->n);
    rate = audio->sample_rate;
    api_->destroyAudio(audio);
    return out;
}

// ------------------------------------------------------------------ espeak-ng

struct EspeakPhonemizer::Api {
    Library lib;
    int (*initialize)(int output, int buflength, const char* path, int options) = nullptr;
    int (*setVoiceByName)(const char* name) = nullptr;
    const char* (*toPhonemesT)(const void** text, int textmode, int phonememode, int* terminator) = nullptr;
    const char* (*toPhonemes)(const void** text, int textmode, int phonememode) = nullptr;
    std::string voice;
};

namespace {
// speak_lib.h / piper-phonemize
constexpr int kAudioOutputSynchronous = 2;
constexpr int kCharsAuto = 0;
constexpr int kPhonemesIpa = 0x02;
constexpr int kIntonationFullStop = 0x00000000;
constexpr int kIntonationComma = 0x00001000;
constexpr int kIntonationQuestion = 0x00002000;
constexpr int kIntonationExclamation = 0x00003000;
constexpr int kTypeClause = 0x00040000;
constexpr int kTypeSentence = 0x00080000;
constexpr int kPeriod = 40 | kIntonationFullStop | kTypeSentence;
constexpr int kComma = 20 | kIntonationComma | kTypeClause;
constexpr int kQuestion = 40 | kIntonationQuestion | kTypeSentence;
constexpr int kExclamation = 45 | kIntonationExclamation | kTypeSentence;
constexpr int kColon = 30 | kIntonationFullStop | kTypeClause;
constexpr int kSemicolon = 30 | kIntonationComma | kTypeClause;

// Drops eSpeak's language switch marks such as "(en)".
std::u32string stripLanguageFlags(const std::u32string& s) {
    std::u32string out;
    bool inFlag = false;
    for (char32_t c : s) {
        if (c == U'(') inFlag = true;
        else if (c == U')' && inFlag) inFlag = false;
        else if (!inFlag) out.push_back(c);
    }
    return out;
}
}  // namespace

EspeakPhonemizer::~EspeakPhonemizer() = default;

bool EspeakPhonemizer::looksComplete(const std::string& dir) {
    std::error_code ec;
    const fs::path d(dir);
#ifdef _WIN32
    if (!fs::exists(d / "espeak-ng.dll", ec)) return false;
#endif
    return fs::exists(d / "espeak-ng-data" / "phontab", ec);
}

EspeakPhonemizer* EspeakPhonemizer::shared(const std::string& dir, std::string& error) {
    static std::mutex m;
    static std::unique_ptr<EspeakPhonemizer> inst;
    static std::string lastError;
    std::lock_guard<std::mutex> lock(m);
    if (inst) return inst.get();
    if (!lastError.empty()) {
        error = lastError;
        return nullptr;
    }
    std::unique_ptr<EspeakPhonemizer> p(new EspeakPhonemizer());
    p->api_ = std::make_unique<Api>();
    Api& a = *p->api_;
    const fs::path d(dir);
#ifdef _WIN32
    const fs::path lib = d / "espeak-ng.dll";
    const bool opened = a.lib.open(lib);
#elif defined(__APPLE__)
    // A copy in the voices folder, else Homebrew's (brew install espeak-ng).
    fs::path lib = d / "libespeak-ng.dylib";
    bool opened = !dir.empty() && a.lib.open(lib);
    for (const char* p : {"/opt/homebrew/lib/libespeak-ng.dylib", "/usr/local/lib/libespeak-ng.dylib", "libespeak-ng.dylib"})
        if (!opened) opened = a.lib.open(lib = p);
#else
    fs::path lib = d / "libespeak-ng.so";
    bool opened = !dir.empty() && a.lib.open(lib);
    if (!opened) opened = a.lib.open(lib = "libespeak-ng.so.1");
#endif
    if (!opened || !a.lib.bind(a.initialize, "espeak_Initialize") ||
        !a.lib.bind(a.setVoiceByName, "espeak_SetVoiceByName") ||
        !a.lib.bind(a.toPhonemes, "espeak_TextToPhonemes")) {
        lastError = error = "cannot load eSpeak NG from " + lib.string() + " (run toy/tools/get-tts)";
        return nullptr;
    }
    a.lib.bind(a.toPhonemesT, "espeak_TextToPhonemesWithTerminator");  // Piper's build has it
    // The path is the folder that holds espeak-ng-data (null: built-in default).
    const std::string dataParent = d.string();
    std::error_code ec;
    const bool ownData = !dir.empty() && fs::exists(d / "espeak-ng-data", ec);
    if (a.initialize(kAudioOutputSynchronous, 0, ownData ? dataParent.c_str() : nullptr, 0) < 0) {
        lastError = error = "eSpeak NG could not start with the data in " + dataParent;
        return nullptr;
    }
    inst = std::move(p);
    return inst.get();
}

std::vector<std::u32string> EspeakPhonemizer::phonemize(const std::string& text, const std::string& voice) {
    std::lock_guard<std::mutex> lock(m_);
    Api& a = *api_;
    std::vector<std::u32string> sentences;
    if (a.voice != voice) {
        if (a.setVoiceByName(voice.c_str()) != 0) return sentences;
        a.voice = voice;
    }
    const std::string copy = text;
    const void* ptr = copy.c_str();
    std::u32string current;
    while (ptr) {
        int terminator = 0;
        const char* ph = a.toPhonemesT ? a.toPhonemesT(&ptr, kCharsAuto, kPhonemesIpa, &terminator)
                                       : a.toPhonemes(&ptr, kCharsAuto, kPhonemesIpa);
        if (ph) current += stripLanguageFlags(brain::toU32(ph));
        if (!a.toPhonemesT) {  // plain eSpeak: no punctuation, one long sentence
            current += U' ';
            continue;
        }
        const int punctuation = terminator & 0x000FFFFF;
        if (punctuation == kPeriod) current += U'.';
        else if (punctuation == kQuestion) current += U'?';
        else if (punctuation == kExclamation) current += U'!';
        else if (punctuation == kComma) current += U", ";
        else if (punctuation == kColon) current += U": ";
        else if (punctuation == kSemicolon) current += U"; ";
        if ((terminator & kTypeSentence) == kTypeSentence) {
            if (!current.empty()) sentences.push_back(current);
            current.clear();
        }
    }
    while (!current.empty() && current.back() == U' ') current.pop_back();
    if (!current.empty()) sentences.push_back(current);
    return sentences;
}

// ------------------------------------------------------------------ resample

std::vector<int16_t> toPcm16(const std::vector<float>& in, int fromRate, uint32_t toRate, bool normalise) {
    std::vector<float> x;
    if (fromRate <= 0 || static_cast<uint32_t>(fromRate) == toRate) {
        x = in;
    } else {
        // Windowed-sinc low-pass at 0.9 of the lower Nyquist frequency.
        const double ratio = static_cast<double>(toRate) / fromRate;
        const double cutoff = 0.45 * std::min(1.0, ratio);  // in cycles per input sample
        const int half = static_cast<int>(std::ceil(12.0 / std::min(1.0, ratio)));
        const size_t n = static_cast<size_t>(std::llround(in.size() * ratio));
        x.resize(n);
        constexpr double kPi = 3.14159265358979323846;
        for (size_t i = 0; i < n; ++i) {
            const double t = i / ratio;
            const long c = static_cast<long>(std::floor(t));
            double acc = 0.0, wsum = 0.0;
            for (long k = c - half + 1; k <= c + half; ++k) {
                if (k < 0 || k >= static_cast<long>(in.size())) continue;
                const double d = t - k;
                const double s = d == 0.0 ? 2 * cutoff : std::sin(2 * kPi * cutoff * d) / (kPi * d);
                const double w = 0.5 + 0.5 * std::cos(kPi * d / half);  // Hann
                acc += in[static_cast<size_t>(k)] * s * w;
                wsum += s * w;
            }
            x[i] = static_cast<float>(wsum != 0.0 ? acc / wsum : 0.0);
        }
    }
    float peak = 0.0f;
    for (float v : x) peak = std::max(peak, std::fabs(v));
    const float gain = normalise && peak > 1e-4f ? 0.9f / peak : 1.0f;
    std::vector<int16_t> out(x.size());
    for (size_t i = 0; i < x.size(); ++i)
        out[i] = static_cast<int16_t>(std::lround(std::clamp(x[i] * gain, -1.0f, 1.0f) * 32767.0f));
    return out;
}

}  // namespace toy::sim
