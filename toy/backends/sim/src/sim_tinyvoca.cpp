#include "sim_tinyvoca.hpp"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>

#include "dizione.h"
#include "tv.h"
extern "C" {
#include "sentences.h"
}

namespace fs = std::filesystem;

namespace toy::sim {

namespace {

bool readFile(const fs::path& p, std::string& out) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return !out.empty();
}

std::string_view blob(const tv_file& f, const char* name) {
    const tv_entry* e = tv_file_find(&f, name);
    if (!e) return {};
    return std::string_view(reinterpret_cast<const char*>(f.base + e->offset), e->nbytes);
}

constexpr float kSentencePause = 0.18f;  // seconds between sentences

}  // namespace

struct TinyVoca::State {
    std::string modelBytes;      // tv_model points into these
    std::string phonemizerBytes;  // the lexicon view points into these
    tv_model model{};
    bool modelReady = false;
    std::unique_ptr<dizione::Phonemizer> phonemizer;
    ~State() {
        if (modelReady) tv_model_free(&model);
    }
};

TinyVoca::TinyVoca(std::string dir) : dir_(std::move(dir)) {}
TinyVoca::~TinyVoca() = default;

bool TinyVoca::looksComplete(const std::string& dir) {
    std::error_code ec;
    return fs::exists(fs::path(dir) / "tvoca.bin", ec) && fs::exists(fs::path(dir) / "phonemizer.bin", ec);
}

bool TinyVoca::load(std::string& error) {
    if (s_) return true;
    if (failed_) {
        error = loadError_;
        return false;
    }
    auto s = std::make_unique<State>();
    const fs::path d(dir_);
    try {
        if (!readFile(d / "tvoca.bin", s->modelBytes)) throw std::runtime_error("cannot read tvoca.bin in " + dir_);
        if (tv_model_init(&s->model, s->modelBytes.data(), s->modelBytes.size()) != 0)
            throw std::runtime_error(std::string("tvoca.bin: ") + s->model.error);
        s->modelReady = true;
        if (!readFile(d / "phonemizer.bin", s->phonemizerBytes))
            throw std::runtime_error("cannot read phonemizer.bin in " + dir_);
        tv_file f;
        if (tv_file_open(&f, s->phonemizerBytes.data(), s->phonemizerBytes.size()) != 0)
            throw std::runtime_error("phonemizer.bin is not a TVQ1 file");
        dizione::Data data;
        data.lexicon_view = blob(f, "lexicon.tsv");
        data.align = std::string(blob(f, "align.json"));
        data.g2p = std::string(blob(f, "g2p.json"));
        data.homographs = std::string(blob(f, "homographs.json"));
        data.g2p_weights = dizione::parse_npz(std::string(blob(f, "g2p.npz")));
        if (data.lexicon_view.empty() || data.align.empty()) throw std::runtime_error("phonemizer.bin is incomplete");
        s->phonemizer = std::make_unique<dizione::Phonemizer>(std::move(data));
    } catch (const std::exception& e) {
        failed_ = true;
        loadError_ = error = std::string("tiny-voca: ") + e.what() + " (run toy/tools/get-tts)";
        return false;
    }
    s_ = std::move(s);
    return true;
}

std::vector<float> TinyVoca::generate(const std::string& text, Voice voice, std::string& error) {
    std::lock_guard<std::mutex> lock(m_);
    std::vector<float> out;
    if (!load(error)) return out;
    // The board's splitting: sentences, a final mark added if missing.
    std::vector<char> buf(text.begin(), text.end());
    buf.push_back('\0');
    buf.push_back('\0');  // room for tv_finish_text's "."
    tv_finish_text(buf.data());
    char* parts[128];
    const int count = tv_split_sentences(buf.data(), parts, 128);
    const size_t pause = static_cast<size_t>(kSentencePause * kSampleRate);
    for (int i = 0; i < count; ++i) {
        dizione::Phonemized p;
        try {
            p = s_->phonemizer->phonemize(parts[i]);
        } catch (const std::exception& e) {
            error = std::string("tiny-voca phonemizer: ") + e.what();
            continue;
        }
        const int n = static_cast<int>(p.ids.size());
        if (n == 0) continue;
        std::vector<int32_t> ids(p.ids.begin(), p.ids.end()), stress(p.stress.begin(), p.stress.end());
        tv_options opt{};
        opt.speed = 1.0f;
        opt.seed = static_cast<uint32_t>(i);
        tv_result r{};
        if (tv_synthesize(&s_->model, ids.data(), stress.data(), n, voice, &opt, &r) != 0 || !r.audio) {
            error = "tiny-voca could not synthesize a sentence";
            continue;
        }
        if (!out.empty()) out.insert(out.end(), pause, 0.0f);
        out.insert(out.end(), r.audio, r.audio + r.n_samples);
        std::free(r.audio);
        std::free(r.durations);
    }
    if (!out.empty()) error.clear();
    return out;
}

}  // namespace toy::sim
