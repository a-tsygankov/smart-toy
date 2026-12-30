#include "sim_tinyasr.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <thread>

#include "tinyasr/tinyasr.h"
#include "toy/brain/json.hpp"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace fs = std::filesystem;

namespace toy::sim {

namespace {
constexpr uint32_t kRate = 16000;
constexpr uint32_t kBeam = 4;

std::vector<std::string> wordsOf(const std::string& text) {
    std::vector<std::string> out(1);
    for (char c : text) {
        if (c != ' ') out.back() += c;
        else if (!out.back().empty()) out.emplace_back();
    }
    if (out.back().empty()) out.pop_back();
    return out;
}

bool latin(const std::string& word) {
    return std::any_of(word.begin(), word.end(), [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); });
}

// The model's Cyrillic is in U+0400..U+04FF: D0..D3 in UTF-8.
bool cyrillic(const std::string& word) {
    return std::any_of(word.begin(), word.end(), [](char c) { return (static_cast<unsigned char>(c) & 0xFC) == 0xD0; });
}

// The brain's own words for it: languageRequest in brain/src/nlu.cpp.
bool asksEnglish(std::string text) {
    for (char& c : text) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return text.find("speak english") != std::string::npos || text.find("in english") != std::string::npos;
}

std::vector<float> toModelRate(const std::vector<int16_t>& pcm, uint32_t rate) {
    if (rate == 0) return {};
    std::vector<float> out(static_cast<size_t>(static_cast<uint64_t>(pcm.size()) * kRate / rate));
    const double step = static_cast<double>(rate) / kRate;
    // From a higher rate each sample is the mean of those it replaces.
    const double width = std::max(1.0, step);
    for (size_t i = 0; i < out.size(); ++i) {
        const double at = static_cast<double>(i) * step;
        double sum = 0, weight = 0;
        for (auto k = static_cast<long long>(std::ceil(at - width)); static_cast<double>(k) <= at + width; ++k) {
            if (k < 0 || k >= static_cast<long long>(pcm.size())) continue;
            const double w = 1.0 - std::abs(static_cast<double>(k) - at) / width;
            sum += w * pcm[static_cast<size_t>(k)];
            weight += w;
        }
        out[i] = weight > 0 ? static_cast<float>(sum / weight / 32768.0) : 0.0f;
    }
    return out;
}
}  // namespace

std::string hearWithTinyAsr(const TinyAsrDecode& decode, brain::Lang hint) {
    // Its speech detector misses a word that starts at once, and now and then
    // one after a certain silence. Other amounts find most of them.
    static constexpr int kPads[][2] = {{300, 300}, {500, 500}, {150, 150}, {700, 300}};
    const brain::Lang other = hint == brain::Lang::Ru ? brain::Lang::En : brain::Lang::Ru;
    for (const auto& p : kPads) {
        const std::string text = decode(p[0], p[1], hint);
        if (text.empty()) continue;
        // "Speak English" to a Russian toy comes out as "Спик English". But "Смотрю
        // YouTube" is Russian, and English would make "Smart through YouTube" of it.
        const auto words = wordsOf(text);
        const auto inLatin = static_cast<size_t>(std::count_if(words.begin(), words.end(), latin));
        if (hint == brain::Lang::Ru && inLatin * 2 >= words.size()) {
            const std::string english = decode(p[0], p[1], other);
            const bool mixed = std::any_of(words.begin(), words.end(), cyrillic);
            if (wordsOf(english).size() >= 2 && (!mixed || asksEnglish(english))) return english;
        }
        return text;
    }
    // Perhaps the child changed the language. One word is too little to tell.
    const std::string text = decode(kPads[1][0], kPads[1][1], other);
    return wordsOf(text).size() >= 2 ? text : "";
}

struct TinyAsrRecognizer::Api {
#ifdef _WIN32
    HMODULE lib = nullptr;
#else
    void* lib = nullptr;
#endif
    decltype(&tinyasr_version) version = nullptr;
    decltype(&tinyasr_load_file) load = nullptr;
    decltype(&tinyasr_free) free = nullptr;
    decltype(&tinyasr_set_threads) setThreads = nullptr;
    decltype(&tinyasr_file_new) fileNew = nullptr;
    decltype(&tinyasr_file_push) filePush = nullptr;
    decltype(&tinyasr_file_finish) fileFinish = nullptr;
    decltype(&tinyasr_file_next) fileNext = nullptr;
    decltype(&tinyasr_file_free) fileFree = nullptr;

    template <typename F>
    bool bind(F& fn, const char* name) {
#ifdef _WIN32
        fn = reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(lib, name)));
#else
        fn = reinterpret_cast<F>(dlsym(lib, name));
#endif
        return fn != nullptr;
    }
    ~Api() {
#ifdef _WIN32
        if (lib) FreeLibrary(lib);
#else
        if (lib) dlclose(lib);
#endif
    }
};

std::unique_ptr<TinyAsrRecognizer> TinyAsrRecognizer::open(const std::string& dirStr, std::string& error) {
    const fs::path dir = fs::u8path(dirStr);
    std::unique_ptr<TinyAsrRecognizer> r(new TinyAsrRecognizer());
    r->api_ = std::make_unique<Api>();
    Api& a = *r->api_;
#ifdef _WIN32
    const fs::path libPath = dir / "tinyasr.dll";
    a.lib = LoadLibraryW(fs::absolute(libPath).wstring().c_str());
#elif defined(__APPLE__)
    const fs::path libPath = dir / "libtinyasr.dylib";
    a.lib = dlopen(libPath.string().c_str(), RTLD_NOW | RTLD_LOCAL);
#else
    const fs::path libPath = dir / "libtinyasr.so";
    a.lib = dlopen(libPath.string().c_str(), RTLD_NOW | RTLD_LOCAL);
#endif
    if (!a.lib) {
        error = "cannot load " + libPath.u8string() + " (run toy/tools/get-stt with --tinyasr, on Windows -TinyAsr)";
        return nullptr;
    }
    if (!a.bind(a.version, "tinyasr_version") || !a.bind(a.load, "tinyasr_load_file") ||
        !a.bind(a.free, "tinyasr_free") || !a.bind(a.setThreads, "tinyasr_set_threads") ||
        !a.bind(a.fileNew, "tinyasr_file_new") || !a.bind(a.filePush, "tinyasr_file_push") ||
        !a.bind(a.fileFinish, "tinyasr_file_finish") || !a.bind(a.fileNext, "tinyasr_file_next") ||
        !a.bind(a.fileFree, "tinyasr_file_free") || a.version() != 10) {
        error = libPath.u8string() + " is another version of TinyASR (run toy/tools/get-stt again)";
        return nullptr;
    }
    char why[256] = "";
    r->models_ = a.load((dir / "en-ru-uk.tzf").u8string().c_str(), (dir / "silero_vad.onnx").u8string().c_str(), why, sizeof why);
    if (!r->models_) {
        error = "TinyASR could not load the model in " + dir.u8string() + ": " + why;
        return nullptr;
    }
    a.setThreads(static_cast<tinyasr_models*>(r->models_), std::clamp(std::thread::hardware_concurrency() / 2, 1u, 4u));
    return r;
}

TinyAsrRecognizer::~TinyAsrRecognizer() {
    if (api_ && models_) api_->free(static_cast<tinyasr_models*>(models_));
}

std::string TinyAsrRecognizer::decode(const std::vector<float>& samples, brain::Lang lang) {
    char why[256] = "";
    tinyasr_file* file = api_->fileNew(static_cast<tinyasr_models*>(models_), lang == brain::Lang::En ? "en" : "ru", kBeam, why, sizeof why);
    if (!file) {
        std::fprintf(stderr, "toy-sim: TinyASR: %s\n", why);
        return "";
    }
    std::string text;
    auto drain = [&] {
        while (const char* piece = api_->fileNext(file)) {
            brain::json::Value v;
            if (!brain::json::parse(piece, v)) continue;
            for (const auto& part : v.items())
                for (const auto& word : wordsOf(part.getString("text"))) text += (text.empty() ? "" : " ") + word;
        }
    };
    api_->filePush(file, samples.data(), samples.size());
    drain();
    api_->fileFinish(file);
    drain();
    api_->fileFree(file);
    return text;
}

std::string TinyAsrRecognizer::transcribe(const std::vector<int16_t>& pcm, uint32_t sampleRate, brain::Lang hint) {
    std::lock_guard<std::mutex> lock(m_);
    // Skip near-silence, as with Parakeet.
    int peak = 0;
    for (int16_t s : pcm) peak = std::max(peak, std::abs(static_cast<int>(s)));
    if (peak < 600) return "";
    const std::vector<float> said = toModelRate(pcm, sampleRate);
    return hearWithTinyAsr(
        [&](int before, int after, brain::Lang lang) {
            std::vector<float> samples(static_cast<size_t>(before) * kRate / 1000, 0.0f);
            samples.insert(samples.end(), said.begin(), said.end());
            samples.resize(samples.size() + static_cast<size_t>(after) * kRate / 1000, 0.0f);
            return decode(samples, lang);
        },
        hint);
}

}  // namespace toy::sim
