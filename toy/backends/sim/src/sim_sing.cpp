#include "sim_sing.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

#include "onnxruntime/onnxruntime_c_api.h"
#include "sim_tts.hpp"
#include "toy/brain/sing_phonemes.hpp"
#include "toy/brain/songs.hpp"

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

constexpr int kHeadFrames = 8;  // silence the models expect around a phrase (OpenUtau's padding)
constexpr int kTailFrames = 8;
constexpr double kOnsetPadMs = 500.0;  // room for consonants before the first note

std::string readFile(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::ostringstream s;
    s << in.rdbuf();
    return s.str();
}

// "key: value" from a flat YAML file ("" if missing).
std::string yamlValue(const std::string& text, const std::string& key) {
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        if (line.compare(0, key.size() + 1, key + ":") != 0) continue;
        std::string v = line.substr(key.size() + 1);
        v.erase(0, v.find_first_not_of(" \t\""));
        while (!v.empty() && (v.back() == '\r' || v.back() == ' ' || v.back() == '"')) v.pop_back();
        return v;
    }
    return "";
}

// A flat JSON object of "name": number.
std::map<std::string, int64_t> jsonIds(const std::string& text) {
    std::map<std::string, int64_t> m;
    size_t i = 0;
    while ((i = text.find('"', i)) != std::string::npos) {
        const size_t e = text.find('"', i + 1);
        if (e == std::string::npos) break;
        const std::string k = text.substr(i + 1, e - i - 1);
        size_t c = text.find(':', e);
        if (c == std::string::npos) break;
        m[k] = std::strtoll(text.c_str() + c + 1, nullptr, 10);
        i = text.find_first_of(",}", c);
        if (i == std::string::npos) break;
    }
    return m;
}

// Frame counts for consecutive durations, rounded on the running total the
// way the models were trained.
std::vector<int64_t> msToFrames(const std::vector<double>& ms, double frameMs) {
    std::vector<int64_t> out;
    double acc = 0.0;
    int64_t prev = 0;
    for (double d : ms) {
        acc += std::max(0.0, d);
        const int64_t f = static_cast<int64_t>(std::nearbyint(acc / frameMs + 0.5));
        out.push_back(f - prev);
        prev = f;
    }
    return out;
}

std::string langOf(const std::string& phoneme) {
    const size_t s = phoneme.find('/');
    return s == std::string::npos ? "" : phoneme.substr(0, s);
}

uint64_t fnv(const std::string& s) {
    uint64_t h = 1469598103934665603ull;
    for (unsigned char c : s) {
        h ^= c;
        h *= 1099511628211ull;
    }
    return h;
}

}  // namespace

// ---------------------------------------------------------------- the engine

struct DiffSinger::Engine {
#ifdef _WIN32
    HMODULE lib = nullptr;
#else
    void* lib = nullptr;
#endif
    const OrtApi* api = nullptr;
    OrtEnv* env = nullptr;
    OrtSessionOptions* so = nullptr;
    OrtMemoryInfo* mem = nullptr;
    struct Model {
        OrtSession* s = nullptr;
    };
    Model linguisticDur, dur, linguisticPitch, pitch, linguisticVar, variance, acoustic, vocoder;
    std::map<std::string, int64_t> tokensAcoustic, tokensVariance, langs;
    std::vector<float> speaker;  // one speaker embedding
    int sampleRate = 44100;
    int hop = 512;
    double maxDepth = 1.0;
    std::string error;

    ~Engine() {
        for (Model* m : {&linguisticDur, &dur, &linguisticPitch, &pitch, &linguisticVar, &variance, &acoustic, &vocoder})
            if (m->s) api->ReleaseSession(m->s);
        if (mem) api->ReleaseMemoryInfo(mem);
        if (so) api->ReleaseSessionOptions(so);
        if (env) api->ReleaseEnv(env);
        // The runtime library stays loaded (sherpa-onnx uses it too).
    }
    double frameMs() const { return 1000.0 * hop / sampleRate; }

    bool check(OrtStatus* st) {
        if (!st) return true;
        error = api->GetErrorMessage(st);
        api->ReleaseStatus(st);
        return false;
    }

    bool loadLib(const fs::path& dir) {
#ifdef _WIN32
        const fs::path p = dir / "onnxruntime.dll";
        lib = LoadLibraryExW(p.wstring().c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
        auto getBase = lib ? reinterpret_cast<const OrtApiBase* (*)()>(GetProcAddress(lib, "OrtGetApiBase")) : nullptr;
#else
        fs::path p = dir / "libonnxruntime.so";
#ifdef __APPLE__
        p = dir / "libonnxruntime.dylib";
        if (!fs::exists(p) && fs::exists(dir)) {
            for (const auto& e : fs::directory_iterator(dir)) {
                const std::string n = e.path().filename().string();
                if (n.rfind("libonnxruntime", 0) == 0 && n.find(".dylib") != std::string::npos) p = e.path();
            }
        }
#endif
        lib = dlopen(p.string().c_str(), RTLD_NOW | RTLD_LOCAL);
        auto getBase = lib ? reinterpret_cast<const OrtApiBase* (*)()>(dlsym(lib, "OrtGetApiBase")) : nullptr;
#endif
        if (!getBase) {
            error = "cannot load ONNX Runtime from " + p.string() + " (run toy/tools/get-stt to download it)";
            return false;
        }
        // An old API version is enough for what is used here, and any newer runtime serves it.
        api = getBase()->GetApi(16);
        if (!api) {
            error = "ONNX Runtime in " + dir.string() + " is too old";
            return false;
        }
        return true;
    }

    bool open(Model& m, const fs::path& path) {
#ifdef _WIN32
        return check(api->CreateSession(env, path.wstring().c_str(), so, &m.s));
#else
        return check(api->CreateSession(env, path.string().c_str(), so, &m.s));
#endif
    }

    // Tensors for one run. Data stays in the vectors given.
    struct Inputs {
        std::vector<const char*> names;
        std::vector<OrtValue*> values;
        std::vector<std::vector<uint8_t>> bools;  // keeps bool data alive
    };
    template <typename T>
    bool add(Inputs& in, const char* name, std::vector<T>& data, std::vector<int64_t> shape, ONNXTensorElementDataType type) {
        OrtValue* v = nullptr;
        if (!check(api->CreateTensorWithDataAsOrtValue(mem, data.data(), data.size() * sizeof(T), shape.data(),
                                                       shape.size(), type, &v)))
            return false;
        in.names.push_back(name);
        in.values.push_back(v);
        return true;
    }
    bool addI64(Inputs& in, const char* name, std::vector<int64_t>& d, std::vector<int64_t> shape) {
        return add(in, name, d, std::move(shape), ONNX_TENSOR_ELEMENT_DATA_TYPE_INT64);
    }
    bool addF(Inputs& in, const char* name, std::vector<float>& d, std::vector<int64_t> shape) {
        return add(in, name, d, std::move(shape), ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT);
    }
    bool addBool(Inputs& in, const char* name, size_t n, std::vector<int64_t> shape) {
        in.bools.emplace_back(n, uint8_t{1});
        return add(in, name, in.bools.back(), std::move(shape), ONNX_TENSOR_ELEMENT_DATA_TYPE_BOOL);
    }
    void release(Inputs& in) {
        for (OrtValue* v : in.values) api->ReleaseValue(v);
        in.values.clear();
    }

    // Runs a model; outputs[i] filled with float data (bool outputs ignored)
    // and keeps OrtValue outputs for passing on (encoder_out, x_masks).
    bool run(Model& m, Inputs& in, std::vector<const char*> outNames, std::vector<OrtValue*>& out) {
        out.assign(outNames.size(), nullptr);
        const bool ok = check(api->Run(m.s, nullptr, in.names.data(), in.values.data(), in.values.size(),
                                       outNames.data(), outNames.size(), out.data()));
        return ok;
    }
    std::vector<float> floats(OrtValue* v) {
        float* p = nullptr;
        OrtTensorTypeAndShapeInfo* info = nullptr;
        size_t count = 0;
        if (!check(api->GetTensorMutableData(v, reinterpret_cast<void**>(&p))) ||
            !check(api->GetTensorTypeAndShape(v, &info)))
            return {};
        const bool ok = check(api->GetTensorShapeElementCount(info, &count));
        api->ReleaseTensorTypeAndShapeInfo(info);
        if (!ok) return {};
        return std::vector<float>(p, p + count);
    }
    bool load(const fs::path& vb, const fs::path& ortDir, int threads) {
        if (!loadLib(ortDir)) return false;
        if (!check(api->CreateEnv(ORT_LOGGING_LEVEL_ERROR, "toy-sing", &env))) return false;
        if (!check(api->CreateSessionOptions(&so))) return false;
        if (!check(api->SetIntraOpNumThreads(so, threads)) ||
            !check(api->SetSessionGraphOptimizationLevel(so, ORT_ENABLE_ALL)))
            return false;
        if (!check(api->CreateCpuMemoryInfo(OrtArenaAllocator, OrtMemTypeDefault, &mem))) return false;

        const std::string cfg = readFile(vb / "dsconfig.yaml");
        const std::string durCfg = readFile(vb / "dsdur" / "dsconfig.yaml");
        const std::string pitchCfg = readFile(vb / "dspitch" / "dsconfig.yaml");
        const std::string varCfg = readFile(vb / "dsvariance" / "dsconfig.yaml");
        const fs::path vocDir = vb / yamlValue(cfg, "vocoder");
        const std::string vocCfg = readFile(vocDir / "vocoder.yaml");
        if (cfg.empty() || durCfg.empty() || pitchCfg.empty() || varCfg.empty() || vocCfg.empty()) {
            error = "incomplete voicebank in " + vb.string() + " (run toy/tools/get-sing)";
            return false;
        }
        if (const std::string v = yamlValue(cfg, "sample_rate"); !v.empty()) sampleRate = std::atoi(v.c_str());
        if (const std::string v = yamlValue(cfg, "hop_size"); !v.empty()) hop = std::atoi(v.c_str());
        if (const std::string v = yamlValue(cfg, "max_depth"); !v.empty()) maxDepth = std::atof(v.c_str());
        tokensAcoustic = jsonIds(readFile(vb / yamlValue(cfg, "phonemes")));
        tokensVariance = jsonIds(readFile(vb / "dsdur" / yamlValue(durCfg, "phonemes")));
        langs = jsonIds(readFile(vb / yamlValue(cfg, "languages")));
        // The speaker: the first listed embedding (384 floats).
        std::string spk;
        {
            std::istringstream in(cfg);
            std::string line;
            bool inSpeakers = false;
            while (std::getline(in, line)) {
                if (line.rfind("speakers:", 0) == 0) inSpeakers = true;
                else if (inSpeakers && line.rfind("- ", 0) == 0) {
                    spk = line.substr(2);
                    while (!spk.empty() && (spk.back() == '\r' || spk.back() == ' ')) spk.pop_back();
                    break;
                }
            }
        }
        const std::string emb = readFile(vb / (spk + ".emb"));
        speaker.resize(emb.size() / sizeof(float));
        if (!speaker.empty()) std::memcpy(speaker.data(), emb.data(), speaker.size() * sizeof(float));
        if (tokensAcoustic.empty() || tokensVariance.empty() || langs.empty() || speaker.empty()) {
            error = "cannot read the voicebank's phonemes, languages or speaker in " + vb.string();
            return false;
        }
        const fs::path durDir = vb / "dsdur", pitchDir = vb / "dspitch", varDir = vb / "dsvariance";
        return open(acoustic, vb / yamlValue(cfg, "acoustic")) && open(vocoder, vocDir / yamlValue(vocCfg, "model")) &&
               open(linguisticDur, durDir / yamlValue(durCfg, "linguistic")) && open(dur, durDir / yamlValue(durCfg, "dur")) &&
               open(linguisticPitch, pitchDir / yamlValue(pitchCfg, "linguistic")) &&
               open(pitch, pitchDir / yamlValue(pitchCfg, "pitch")) &&
               open(linguisticVar, varDir / yamlValue(varCfg, "linguistic")) &&
               open(variance, varDir / yamlValue(varCfg, "variance"));
    }

    int64_t token(const std::map<std::string, int64_t>& t, const std::string& p) {
        auto it = t.find(p);
        if (it != t.end()) return it->second;
        auto sp = t.find("SP");
        return sp == t.end() ? 0 : sp->second;
    }
    int64_t lang(const std::string& p) {
        auto it = langs.find(langOf(p));
        return it == langs.end() ? 0 : it->second;
    }
    std::vector<float> speakerFor(size_t n) {
        std::vector<float> out(n * speaker.size());
        for (size_t i = 0; i < n; ++i) std::copy(speaker.begin(), speaker.end(), out.begin() + static_cast<long>(i * speaker.size()));
        return out;
    }
};

// ---------------------------------------------------------------- rendering

namespace {
bool vowelOrRest(const std::string& p) { return p == "SP" || p == "AP" || brain::isSungVowel(p); }
}  // namespace

DiffSinger::Rendered DiffSinger::render(const std::vector<brain::SungNote>& notes) {
    Rendered r;
    Engine& e = *engine_;
    const double frameMs = e.frameMs();
    const int64_t D = static_cast<int64_t>(e.speaker.size());

    // Phoneme groups: what is sung from one note's beat to the next one's
    // (the vowel, then the consonants up to the next vowel). The first holds
    // the rest before the phrase and the consonants before its first beat.
    struct Group {
        std::vector<std::string> ph;
        double at = 0.0;
        float tone = 60.0f;
    };
    std::vector<Group> groups(1);
    groups[0].ph = {"SP"};
    std::vector<double> noteAt;
    double t = 0.0;
    for (const auto& n : notes) {
        noteAt.push_back(t);
        if (!n.phonemes.empty()) {
            size_t k = 0;
            while (k < n.phonemes.size() && !vowelOrRest(n.phonemes[k])) ++k;
            auto& prev = groups.back().ph;
            prev.insert(prev.end(), n.phonemes.begin(), n.phonemes.begin() + static_cast<long>(k));
            if (k < n.phonemes.size()) {
                Group g;
                g.ph.assign(n.phonemes.begin() + static_cast<long>(k), n.phonemes.end());
                g.at = t;
                g.tone = n.midi;
                groups.push_back(std::move(g));
            }
        }
        t += n.ms;
    }
    const double endMs = t;
    if (groups.size() < 2) return r;
    groups[0].at = groups[1].at - kOnsetPadMs;
    groups[0].tone = groups[1].tone;

    std::vector<std::string> phs;
    std::vector<int64_t> tokV, langV, wordDiv, phMidi;
    std::vector<double> wordMs;
    for (size_t i = 0; i < groups.size(); ++i) {
        for (const auto& p : groups[i].ph) {
            phs.push_back(p);
            tokV.push_back(e.token(e.tokensVariance, p));
            langV.push_back(e.lang(p));
            phMidi.push_back(static_cast<int64_t>(std::lround(groups[i].tone)));
        }
        wordDiv.push_back(static_cast<int64_t>(groups[i].ph.size()));
        wordMs.push_back((i + 1 < groups.size() ? groups[i + 1].at : endMs) - groups[i].at);
    }
    std::vector<int64_t> wordDur = msToFrames(wordMs, frameMs);
    const int64_t nTok = static_cast<int64_t>(tokV.size());
    const int64_t nWord = static_cast<int64_t>(wordDiv.size());

    // Durations.
    std::vector<double> durFrames;
    {
        Engine::Inputs in;
        std::vector<OrtValue*> lo, dout;
        bool ok = e.addI64(in, "tokens", tokV, {1, nTok}) && e.addI64(in, "languages", langV, {1, nTok}) &&
                  e.addI64(in, "word_div", wordDiv, {1, nWord}) && e.addI64(in, "word_dur", wordDur, {1, nWord}) &&
                  e.run(e.linguisticDur, in, {"encoder_out", "x_masks"}, lo);
        e.release(in);
        if (!ok) return r;
        std::vector<float> spk = e.speakerFor(static_cast<size_t>(nTok));
        Engine::Inputs din;
        din.names = {"encoder_out", "x_masks"};
        din.values = {lo[0], lo[1]};
        ok = e.addI64(din, "ph_midi", phMidi, {1, nTok}) && e.addF(din, "spk_embed", spk, {1, nTok, D}) &&
             e.run(e.dur, din, {"ph_dur_pred"}, dout);
        e.release(din);  // releases lo too
        if (!ok) return r;
        for (float f : e.floats(dout[0])) durFrames.push_back(f);
        e.api->ReleaseValue(dout[0]);
    }
    if (static_cast<int64_t>(durFrames.size()) != nTok) return r;

    // Fit the predicted lengths to the beats: the consonants before the first
    // beat keep theirs; each group is stretched to fill its note.
    std::vector<double> pos;  // start of each phoneme after the leading SP, ms
    auto stretch = [&](size_t from, size_t to, double ratio, double endPos) {
        double sum = 0.0;
        for (size_t i = from; i < to; ++i) sum += durFrames[i];
        double p = endPos - sum * ratio;
        for (size_t i = from; i < to; ++i) {
            pos.push_back(p);
            p += durFrames[i] * ratio;
        }
    };
    size_t first = groups[0].ph.size();
    stretch(1, first, frameMs, groups[1].at);
    size_t at = first;
    for (size_t g = 1; g < groups.size(); ++g) {
        const size_t n = groups[g].ph.size();
        const double endPos = g + 1 < groups.size() ? groups[g + 1].at : endMs;
        double sum = 0.0;
        for (size_t i = at; i < at + n; ++i) sum += durFrames[i];
        stretch(at, at + n, sum > 0 ? (endPos - groups[g].at) / sum : 1.0, endPos);
        at += n;
    }
    // The phrase's phonemes (without the leading SP) and their lengths, with
    // the silence the models want before and after.
    const double headMs = kHeadFrames * frameMs, tailMs = kTailFrames * frameMs;
    std::vector<std::string> seg = {"SP"};
    std::vector<double> segMs = {headMs};
    for (size_t i = 1; i < phs.size(); ++i) {
        seg.push_back(phs[i]);
        const double end = i < pos.size() ? pos[i] : endMs;
        segMs.push_back(end - pos[i - 1]);
    }
    seg.push_back("SP");
    segMs.push_back(tailMs);
    std::vector<int64_t> phDur = msToFrames(segMs, frameMs);
    int64_t frames = 0;
    for (int64_t f : phDur) frames += f;
    const int64_t nSeg = static_cast<int64_t>(seg.size());
    std::vector<int64_t> segTokV, segTokA, segLang;
    for (const auto& p : seg) {
        segTokV.push_back(e.token(e.tokensVariance, p));
        segTokA.push_back(e.token(e.tokensAcoustic, p));
        segLang.push_back(e.lang(p));
    }
    const double startMs = pos.empty() ? groups[1].at - headMs : pos[0] - headMs;

    // The notes as the pitch model sees them: the lead-in, every note
    // (held vowels included), the tail.
    std::vector<double> noteMs = {std::max(0.0, noteAt[0] - startMs)};
    std::vector<float> noteMidi = {notes[0].midi};
    for (const auto& n : notes) {
        noteMs.push_back(n.ms);
        noteMidi.push_back(n.midi);
    }
    noteMs.push_back(tailMs);
    noteMidi.push_back(notes.back().midi);
    std::vector<int64_t> noteDur = msToFrames(noteMs, frameMs);
    int64_t noteSum = 0;
    for (int64_t f : noteDur) noteSum += f;
    noteDur.back() += frames - noteSum;
    if (noteDur.back() < 0) return r;
    const int64_t nNotes = static_cast<int64_t>(noteDur.size());

    std::vector<float> spkFrames = e.speakerFor(static_cast<size_t>(frames));
    // Pitch.
    std::vector<float> pitch;
    {
        Engine::Inputs in;
        std::vector<OrtValue*> lo, pout;
        bool ok = e.addI64(in, "tokens", segTokV, {1, nSeg}) && e.addI64(in, "languages", segLang, {1, nSeg}) &&
                  e.addI64(in, "ph_dur", phDur, {1, nSeg}) && e.run(e.linguisticPitch, in, {"encoder_out", "x_masks"}, lo);
        e.release(in);
        if (!ok) return r;
        e.api->ReleaseValue(lo[1]);
        std::vector<float> init(static_cast<size_t>(frames), 60.0f), expr(static_cast<size_t>(frames), 1.0f);
        std::vector<int64_t> steps = {opt_.pitchSteps};
        Engine::Inputs pin;
        pin.names = {"encoder_out"};
        pin.values = {lo[0]};
        ok = e.addI64(pin, "ph_dur", phDur, {1, nSeg}) && e.addF(pin, "note_midi", noteMidi, {1, nNotes}) &&
             e.addI64(pin, "note_dur", noteDur, {1, nNotes}) && e.addF(pin, "pitch", init, {1, frames}) &&
             e.addF(pin, "expr", expr, {1, frames}) && e.addBool(pin, "retake", static_cast<size_t>(frames), {1, frames}) &&
             e.addF(pin, "spk_embed", spkFrames, {1, frames, D}) && e.addI64(pin, "steps", steps, {}) &&
             e.run(e.pitch, pin, {"pitch_pred"}, pout);
        e.release(pin);
        if (!ok) return r;
        pitch = e.floats(pout[0]);
        e.api->ReleaseValue(pout[0]);
    }
    if (static_cast<int64_t>(pitch.size()) != frames) return r;

    // Breathiness and tension.
    std::vector<float> breath, tension;
    {
        Engine::Inputs in;
        std::vector<OrtValue*> lo, vout;
        bool ok = e.addI64(in, "tokens", segTokV, {1, nSeg}) && e.addI64(in, "languages", segLang, {1, nSeg}) &&
                  e.addI64(in, "ph_dur", phDur, {1, nSeg}) && e.run(e.linguisticVar, in, {"encoder_out", "x_masks"}, lo);
        e.release(in);
        if (!ok) return r;
        e.api->ReleaseValue(lo[1]);
        std::vector<float> zeros(static_cast<size_t>(frames), 0.0f), zeros2 = zeros;
        std::vector<int64_t> steps = {opt_.varianceSteps};
        Engine::Inputs vin;
        vin.names = {"encoder_out"};
        vin.values = {lo[0]};
        ok = e.addI64(vin, "ph_dur", phDur, {1, nSeg}) && e.addF(vin, "pitch", pitch, {1, frames}) &&
             e.addF(vin, "breathiness", zeros, {1, frames}) && e.addF(vin, "tension", zeros2, {1, frames}) &&
             e.addBool(vin, "retake", static_cast<size_t>(frames) * 2, {1, frames, 2}) &&
             e.addF(vin, "spk_embed", spkFrames, {1, frames, D}) && e.addI64(vin, "steps", steps, {}) &&
             e.run(e.variance, vin, {"breathiness_pred", "tension_pred"}, vout);
        e.release(vin);
        if (!ok) return r;
        breath = e.floats(vout[0]);
        tension = e.floats(vout[1]);
        e.api->ReleaseValue(vout[0]);
        e.api->ReleaseValue(vout[1]);
    }

    // The voice.
    std::vector<float> f0(pitch.size());
    for (size_t i = 0; i < pitch.size(); ++i) f0[i] = static_cast<float>(440.0 * std::pow(2.0, (pitch[i] - 69.0) / 12.0));
    std::vector<float> wave;
    {
        std::vector<float> gender(static_cast<size_t>(frames), opt_.gender), velocity(static_cast<size_t>(frames), 1.0f);
        std::vector<float> depth = {static_cast<float>(std::min(1.0, e.maxDepth))};
        std::vector<int64_t> steps = {opt_.acousticSteps};
        Engine::Inputs ain;
        std::vector<OrtValue*> mel, wout;
        bool ok = e.addI64(ain, "tokens", segTokA, {1, nSeg}) && e.addI64(ain, "languages", segLang, {1, nSeg}) &&
                  e.addI64(ain, "durations", phDur, {1, nSeg}) && e.addF(ain, "f0", f0, {1, frames}) &&
                  e.addF(ain, "tension", tension, {1, frames}) && e.addF(ain, "breathiness", breath, {1, frames}) &&
                  e.addF(ain, "gender", gender, {1, frames}) && e.addF(ain, "velocity", velocity, {1, frames}) &&
                  e.addF(ain, "spk_embed", spkFrames, {1, frames, D}) && e.addF(ain, "depth", depth, {}) &&
                  e.addI64(ain, "steps", steps, {}) && e.run(e.acoustic, ain, {"mel"}, mel);
        e.release(ain);
        if (!ok) return r;
        Engine::Inputs vin;
        vin.names = {"mel"};
        vin.values = {mel[0]};
        ok = e.addF(vin, "f0", f0, {1, frames}) && e.run(e.vocoder, vin, {"waveform"}, wout);
        e.release(vin);
        if (!ok) return r;
        wave = e.floats(wout[0]);
        e.api->ReleaseValue(wout[0]);
    }
    r.pcm.resize(wave.size());
    for (size_t i = 0; i < wave.size(); ++i)
        r.pcm[i] = static_cast<int16_t>(std::lround(std::clamp(wave[i], -1.0f, 1.0f) * 32767.0f));
    r.lead = static_cast<size_t>(std::max(0.0, (noteAt[0] - startMs) * e.sampleRate / 1000.0));
    r.rate = e.sampleRate;
    r.ok = !r.pcm.empty();
    return r;
}

// ---------------------------------------------------------------- the worker

bool DiffSinger::looksComplete(const std::string& dir) {
    const fs::path d(dir);
    return fs::exists(d / "dsconfig.yaml") && fs::exists(d / "dsdur" / "dsconfig.yaml") &&
           fs::exists(d / "dspitch" / "dsconfig.yaml") && fs::exists(d / "dsvariance" / "dsconfig.yaml");
}

std::unique_ptr<DiffSinger> DiffSinger::open(const std::string& voicebankDir, const std::string& ortLibDir,
                                             const std::string& cacheDir, const DiffSingerOptions& opt,
                                             std::string& error) {
    if (!looksComplete(voicebankDir)) {
        error = "no DiffSinger voicebank in " + voicebankDir + " (run toy/tools/get-sing to download it)";
        return nullptr;
    }
    std::unique_ptr<DiffSinger> s(new DiffSinger());
    s->dir_ = voicebankDir;
    s->ortLibDir_ = ortLibDir;
    s->cacheDir_ = cacheDir;
    s->opt_ = opt;
    if (s->opt_.threads <= 0) s->opt_.threads = std::max(1, static_cast<int>(std::thread::hardware_concurrency()) - 1);
    const std::string character = readFile(fs::path(voicebankDir) / "character.yaml");
    std::string who = yamlValue(character, "name");
    if (who.empty()) who = fs::path(voicebankDir).filename().string();
    s->name_ = "diffsinger:" + who;
    s->worker_ = std::thread([p = s.get()] { p->run(); });
    return s;
}

DiffSinger::~DiffSinger() {
    {
        std::lock_guard<std::mutex> l(m_);
        quit_ = true;
    }
    cv_.notify_all();
    if (worker_.joinable()) worker_.join();
}

bool DiffSinger::sings(brain::Lang) const {
    std::lock_guard<std::mutex> l(m_);
    return !failed_;  // the voicebank's own languages; ours are Russian and English
}

std::string DiffSinger::key(const std::vector<brain::SungNote>& notes) const {
    std::string k = name_;
    char buf[96];
    std::snprintf(buf, sizeof buf, "|%d/%d/%d/%.2f", opt_.acousticSteps, opt_.varianceSteps, opt_.pitchSteps,
                  static_cast<double>(opt_.gender));
    k += buf;
    for (const auto& n : notes) {
        k += '|';
        for (const auto& p : n.phonemes) k += p + ' ';
        std::snprintf(buf, sizeof buf, "%.2f:%.1f", static_cast<double>(n.midi), static_cast<double>(n.ms));
        k += buf;
    }
    return k;
}

bool DiffSinger::loadCached(const std::string& k, Rendered& out) const {
    if (cacheDir_.empty()) return false;
    char name[40];
    std::snprintf(name, sizeof name, "%016llx.sung", static_cast<unsigned long long>(fnv(k)));
    std::ifstream in(fs::path(cacheDir_) / name, std::ios::binary);
    if (!in) return false;
    uint32_t keyLen = 0, rate = 0;
    uint64_t lead = 0, n = 0;
    in.read(reinterpret_cast<char*>(&keyLen), sizeof keyLen);
    if (!in || keyLen != k.size()) return false;
    std::string stored(keyLen, '\0');
    in.read(stored.data(), keyLen);
    if (stored != k) return false;
    in.read(reinterpret_cast<char*>(&rate), sizeof rate);
    in.read(reinterpret_cast<char*>(&lead), sizeof lead);
    in.read(reinterpret_cast<char*>(&n), sizeof n);
    if (!in || n > (1ull << 26)) return false;
    out.pcm.resize(n);
    in.read(reinterpret_cast<char*>(out.pcm.data()), static_cast<std::streamsize>(n * sizeof(int16_t)));
    if (!in) return false;
    out.lead = lead;
    out.rate = static_cast<int>(rate);
    out.ok = rate > 0;
    return true;
}

void DiffSinger::saveCached(const std::string& k, const Rendered& r) const {
    if (cacheDir_.empty() || !r.ok) return;
    std::error_code ec;
    fs::create_directories(cacheDir_, ec);
    char name[40];
    std::snprintf(name, sizeof name, "%016llx.sung", static_cast<unsigned long long>(fnv(k)));
    const fs::path final = fs::path(cacheDir_) / name;
    const fs::path tmp = final.string() + ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary);
        const uint32_t keyLen = static_cast<uint32_t>(k.size());
        const uint64_t lead = r.lead, n = r.pcm.size();
        out.write(reinterpret_cast<const char*>(&keyLen), sizeof keyLen);
        out.write(k.data(), keyLen);
        const uint32_t rate = static_cast<uint32_t>(r.rate);
        out.write(reinterpret_cast<const char*>(&rate), sizeof rate);
        out.write(reinterpret_cast<const char*>(&lead), sizeof lead);
        out.write(reinterpret_cast<const char*>(&n), sizeof n);
        out.write(reinterpret_cast<const char*>(r.pcm.data()), static_cast<std::streamsize>(n * sizeof(int16_t)));
        if (!out) return;
    }
    fs::rename(tmp, final, ec);
}

void DiffSinger::run() {
    for (;;) {
        std::vector<brain::SungNote> job;
        bool live = false;
        uint64_t id = 0;
        {
            std::unique_lock<std::mutex> l(m_);
            cv_.wait(l, [&] { return quit_ || (liveWanted_ && !liveDone_) || !background_.empty(); });
            if (quit_) return;
            if (liveWanted_ && !liveDone_) {
                job = live_;
                live = true;
                id = liveId_;
            } else {
                job = std::move(background_.front());
                background_.pop_front();
            }
            busy_ = true;
        }
        Rendered out;
        const std::string k = key(job);
        if (!loadCached(k, out)) {
            bool ok = !failed_;
            if (ok && !engine_) {
                auto e = std::make_unique<Engine>();
                if (e->load(dir_, fs::u8path(ortLibDir_), opt_.threads)) {
                    engine_ = std::move(e);
                } else {
                    std::lock_guard<std::mutex> l(m_);
                    error_ = e->error;
                    failed_ = true;
                    ok = false;
                }
            }
            if (ok) {
                out = render(job);
                if (out.ok) saveCached(k, out);
                else {
                    std::lock_guard<std::mutex> l(m_);
                    error_ = engine_->error.empty() ? "a phrase could not be sung" : engine_->error;
                }
            }
        }
        std::lock_guard<std::mutex> l(m_);
        busy_ = false;
        if (live && liveWanted_ && id == liveId_) {
            liveOut_ = std::move(out);
            liveDone_ = true;
        }
        cv_.notify_all();
    }
}

void DiffSinger::start(const std::vector<brain::SungNote>& notes, uint32_t sampleRate) {
    {
        std::lock_guard<std::mutex> l(m_);
        live_ = notes;
        liveRate_ = sampleRate;
        liveWanted_ = true;
        liveDone_ = false;
        ++liveId_;
        liveOut_ = {};
    }
    cv_.notify_all();
}

bool DiffSinger::poll(std::vector<int16_t>& pcm, size_t& lead) {
    Rendered r;
    uint32_t rate = 0;
    {
        std::lock_guard<std::mutex> l(m_);
        if (!liveWanted_ || !liveDone_) return false;
        r = std::move(liveOut_);
        rate = liveRate_;
        liveWanted_ = false;
    }
    pcm.clear();
    lead = 0;
    if (!r.ok) return true;
    std::vector<float> f(r.pcm.size());
    for (size_t i = 0; i < f.size(); ++i) f[i] = r.pcm[i] / 32768.0f;
    pcm = toPcm16(f, r.rate, rate, false);
    lead = static_cast<size_t>(static_cast<double>(r.lead) * rate / r.rate);
    return true;
}

void DiffSinger::cancel() {
    std::lock_guard<std::mutex> l(m_);
    liveWanted_ = false;
}

void DiffSinger::prerender(const std::vector<brain::SungNote>& notes) {
    {
        std::lock_guard<std::mutex> l(m_);
        if (failed_) return;
        background_.push_back(notes);
    }
    cv_.notify_all();
}

void DiffSinger::waitIdle() {
    std::unique_lock<std::mutex> l(m_);
    cv_.wait(l, [&] { return quit_ || failed_ || (background_.empty() && !busy_ && (!liveWanted_ || liveDone_)); });
}

std::string DiffSinger::lastError() const {
    std::lock_guard<std::mutex> l(m_);
    return error_;
}

std::string findSingDir(const std::string& option, const char* argv0) {
    if (!option.empty()) return option;
    std::error_code ec;
    const fs::path rel = fs::path(".toy-sim") / "sing" / "Chiaki";
    std::vector<fs::path> candidates = {rel};
    if (argv0 && *argv0) {
        const fs::path exe = fs::absolute(fs::path(argv0), ec).parent_path();
        for (fs::path p = exe; !p.empty() && p != p.root_path(); p = p.parent_path()) candidates.push_back(p / rel);
    }
    for (const auto& c : candidates)
        if (fs::is_directory(c, ec)) return c.string();
    return rel.string();
}

size_t prerenderSongs(DiffSinger& singer) {
    size_t n = 0;
    for (brain::Lang lang : {brain::Lang::Ru, brain::Lang::En}) {
        for (const brain::Song& song : brain::songs(lang)) {
            for (const auto& piece : brain::songPieces(song)) {
                for (const auto& idx : brain::phrases(piece)) {
                    singer.prerender(brain::sungNotes(piece, idx, lang, song.bpm, song.transpose));
                    ++n;
                }
            }
        }
    }
    return n;
}

}  // namespace toy::sim
