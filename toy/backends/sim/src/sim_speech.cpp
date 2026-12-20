#include "sim_speech.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "sim_support.hpp"
#include "sim_tts.hpp"

namespace fs = std::filesystem;

namespace toy::sim {

namespace {

std::mutex gWarnMutex;
std::string gWarning;

void warn(const std::string& w) {
    std::lock_guard<std::mutex> l(gWarnMutex);
    gWarning = w;
}

int runQuiet(const std::string& cmd) {
#ifdef _WIN32
    // cmd.exe strips one pair of outer quotes.
    return std::system(("\"" + cmd + " >NUL 2>&1\"").c_str());
#else
    return std::system((cmd + " >/dev/null 2>&1").c_str());
#endif
}

#ifdef _WIN32
std::string runCapture(const std::string& cmd) {
    std::string out;
#ifdef _WIN32
    FILE* p = _popen(("\"" + cmd + " 2>NUL\"").c_str(), "r");
#else
    FILE* p = popen((cmd + " 2>/dev/null").c_str(), "r");
#endif
    if (!p) return out;
    char buf[512];
    while (std::fgets(buf, sizeof buf, p)) out += buf;
#ifdef _WIN32
    _pclose(p);
#else
    pclose(p);
#endif
    return out;
}
#endif

std::string q(const std::string& s) { return "\"" + s + "\""; }

fs::path workDir() {
    static const fs::path dir = [] {
        std::error_code ec;
        auto d = fs::temp_directory_path(ec) / "toy-sim-voice";
        fs::create_directories(d, ec);
        return d;
    }();
    return dir;
}

// Unique temporary file names: several voices may synthesize at once.
std::string tempName(const char* ext) {
    static std::atomic<int> n{0};
    return (workDir() / ("say-" + std::to_string(++n) + ext)).string();
}

#ifdef _WIN32
// SAPI 5 through COM, so both the classic "Desktop" voices and the newer
// OneCore ones (Settings > Time & language > Speech: Irina, Pavel) are
// reachable. -Mode list prints "token<TAB>name<TAB>LCID hex<TAB>gender".
constexpr const char* kSapiPs1 = R"PS(param([string]$Mode = 'speak', [string]$Voice = '', [string]$In = '', [string]$Out = '', [int]$Format = 18)
$ErrorActionPreference = 'Stop'
function Get-Tokens {
    foreach ($c in 'HKEY_LOCAL_MACHINE\SOFTWARE\Microsoft\Speech\Voices', 'HKEY_LOCAL_MACHINE\SOFTWARE\Microsoft\Speech_OneCore\Voices') {
        try {
            $cat = New-Object -ComObject SAPI.SpObjectTokenCategory
            $cat.SetId($c, $false)
            foreach ($t in $cat.EnumerateTokens()) { $t }
        } catch {}
    }
}
if ($Mode -eq 'list') {
    foreach ($t in Get-Tokens) {
        Write-Output ($t.Id + "`t" + $t.GetAttribute('Name') + "`t" + $t.GetAttribute('Language') + "`t" + $t.GetAttribute('Gender'))
    }
    exit 0
}
$tok = Get-Tokens | Where-Object { $_.Id -eq $Voice } | Select-Object -First 1
if (-not $tok) { exit 3 }
$v = New-Object -ComObject SAPI.SpVoice
$v.Voice = $tok
$fmt = New-Object -ComObject SAPI.SpAudioFormat
$fmt.Type = $Format
$fs = New-Object -ComObject SAPI.SpFileStream
$fs.Format = $fmt
$fs.Open($Out, 3, $false)
$v.AudioOutputStream = $fs
[void]$v.Speak([System.IO.File]::ReadAllText($In, [System.Text.Encoding]::UTF8), 0)
$fs.Close()
)PS";

std::string sapiScript() {
    static const std::string path = [] {
        const fs::path p = workDir() / "sapi.ps1";
        std::ofstream(p, std::ios::binary | std::ios::trunc) << kSapiPs1;
        return p.string();
    }();
    return path;
}

std::string powershell(const std::string& args) {
    return "powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File " + q(sapiScript()) + " " + args;
}

bool sapiSpeak(const std::string& token, const std::string& label, const std::string& text, uint32_t rate,
               std::vector<int16_t>& pcm, std::string& warning) {
    const std::string in = tempName(".txt");
    const std::string wav = tempName(".wav");
    std::ofstream(in, std::ios::binary | std::ios::trunc) << text;
    // SAPI stream formats: 16 kHz 16-bit mono is 18, 22 kHz is 22.
    const int format = rate == 16000 ? 18 : 22;
    const int rc = runQuiet(powershell("-Voice " + q(token) + " -In " + q(in) + " -Out " + q(wav) +
                                       " -Format " + std::to_string(format)));
    std::error_code ec;
    fs::remove(in, ec);
    bool ok = false;
    if (rc == 3) {
        warning = label + ": this Windows voice is no longer installed";
    } else if (rc != 0) {
        warning = label + ": Windows speech failed (exit " + std::to_string(rc) + "); using babble";
    } else {
        std::string err;
        ok = readWav(wav, rate, pcm, err) && !pcm.empty();
        if (!ok) warning = label + ": " + err;
    }
    fs::remove(wav, ec);
    return ok;
}

std::string shortToken(const std::string& id) {
    const size_t slash = id.find_last_of('\\');
    return slash == std::string::npos ? id : id.substr(slash + 1);
}

void registerWindowsVoices(brain::VoiceBox& box, std::vector<std::string>& lines) {
    std::istringstream in(runCapture(powershell("-Mode list")));
    std::string line;
    int count = 0;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::vector<std::string> f;
        std::istringstream ls(line);
        for (std::string part; std::getline(ls, part, '\t');) f.push_back(part);
        if (f.size() < 3) continue;
        // LCID in hex, possibly a list ("409;9"): the primary language is the low 10 bits.
        const unsigned lcid = static_cast<unsigned>(std::strtoul(f[2].c_str(), nullptr, 16)) & 0x3FF;
        brain::VoiceInfo v;
        v.ru = lcid == 0x19;
        v.en = lcid == 0x09;
        if (!v.ru && !v.en) continue;
        const std::string token = f[0];
        v.name = f[1].rfind("Microsoft ", 0) == 0 ? f[1].substr(10) : f[1];
        // "Irina Desktop" -> "windows-irina-desktop"; the token if the name is odd.
        v.id = "windows-";
        for (char c : v.name.empty() ? shortToken(token) : v.name)
            v.id += std::isalnum(static_cast<unsigned char>(c)) ? static_cast<char>(std::tolower(static_cast<unsigned char>(c))) : '-';
        v.engine = "Windows";
        v.gender = f.size() > 3 ? (f[3] == "Female" ? "female" : f[3] == "Male" ? "male" : "") : "";
        v.licence = "Microsoft voice licensed with Windows: for this PC only, not redistributable";
        v.model = "Windows speech (SAPI) voice " + token;
        const std::string label = v.label();
        box.add(v, [token, label] {
            return std::make_unique<AsyncVoice>(label, [token, label](const std::string& text, brain::Lang,
                                                                      uint32_t rate, std::vector<int16_t>& pcm,
                                                                      std::string& w) {
                return sapiSpeak(token, label, text, rate, pcm, w);
            });
        });
        ++count;
    }
    lines.push_back("windows: " + std::to_string(count) + " Russian/English voices");
}
#else
void registerEspeakVoice(brain::VoiceBox& box, std::vector<std::string>& lines) {
    static const bool ok = runQuiet("espeak-ng --version") == 0;
    if (!ok) {
        lines.push_back("espeak-ng: not installed");
        return;
    }
    brain::VoiceInfo v{"espeak-ng", "eSpeak NG", "espeak-ng", "", true, true, "GPL-3.0 engine and data",
                       "espeak-ng program on the PATH (formant synthesis, no model file)"};
    box.add(v, [] {
        return std::make_unique<AsyncVoice>("eSpeak NG", [](const std::string& text, brain::Lang lang, uint32_t rate,
                                                           std::vector<int16_t>& pcm, std::string& w) {
            const std::string in = tempName(".txt");
            const std::string wav = tempName(".wav");
            std::ofstream(in, std::ios::binary | std::ios::trunc) << text;
            const int rc = runQuiet(std::string("espeak-ng -v ") + (lang == brain::Lang::Ru ? "ru" : "en-us") +
                                    " -s 150 -f " + q(in) + " -w " + q(wav));
            std::string err;
            const bool good = rc == 0 && readWav(wav, rate, pcm, err) && !pcm.empty();
            if (!good) w = rc != 0 ? "espeak-ng failed (exit " + std::to_string(rc) + ")" : err;
            std::error_code ec;
            fs::remove(in, ec);
            fs::remove(wav, ec);
            return good;
        });
    });
    lines.push_back("espeak-ng: 1 voice");
}
#endif

// Piper voices we know: Cyrillic names and what their model cards say.
struct PiperKnown {
    const char* key;
    const char* name;
    const char* gender;
    const char* licence;
};
constexpr PiperKnown kPiperKnown[] = {
    {"irina", "Ирина", "female",
     "Piper (sherpa-onnx Apache-2.0); data RHVoice, licence unknown; base voice lessac (Blizzard 2013 terms)"},
    {"denis", "Денис", "male", "Piper (sherpa-onnx Apache-2.0); data CC0 (NabuCasa); base voice lessac (Blizzard 2013 terms)"},
    {"dmitri", "Дмитрий", "male",
     "Piper (sherpa-onnx Apache-2.0); data CC0 (NabuCasa); base voice lessac (Blizzard 2013 terms)"},
    {"ruslan", "Руслан", "male",
     "Piper (sherpa-onnx Apache-2.0); data RUSLAN CC BY-NC-SA 4.0: non-commercial only"},
};

// "piper-ru_RU-irina-medium" -> lang "ru_RU", speaker "irina".
bool splitPiperDir(const std::string& dir, std::string& lang, std::string& speaker) {
    if (dir.rfind("piper-", 0) != 0) return false;
    const std::string rest = dir.substr(6);
    const size_t a = rest.find('-');
    if (a == std::string::npos) return false;
    lang = rest.substr(0, a);
    const size_t b = rest.find('-', a + 1);
    speaker = rest.substr(a + 1, b == std::string::npos ? std::string::npos : b - a - 1);
    return !lang.empty() && !speaker.empty();
}

// The eSpeak voice a Piper model was trained with ("espeak": {"voice": "ru"}).
std::string piperEspeakVoice(const fs::path& dir, const std::string& lang) {
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(dir, ec)) {
        const std::string n = e.path().filename().string();
        if (n.size() < 10 || n.compare(n.size() - 10, 10, ".onnx.json") != 0) continue;
        std::ifstream f(e.path(), std::ios::binary);
        const std::string json((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        const size_t k = json.find("\"espeak\"");
        const size_t v = k == std::string::npos ? k : json.find("\"voice\"", k);
        const size_t c = v == std::string::npos ? v : json.find(':', v);
        const size_t q1 = c == std::string::npos ? c : json.find('"', c);
        const size_t q2 = q1 == std::string::npos ? q1 : json.find('"', q1 + 1);
        if (q2 != std::string::npos) return json.substr(q1 + 1, q2 - q1 - 1);
    }
    return lang.substr(0, 2) == "en" ? "en-us" : lang.substr(0, 2);
}

void registerPiper(brain::VoiceBox& box, const VoiceSources& src, std::vector<std::string>& lines) {
    const fs::path tts(src.ttsDir);
    const std::string espeakDir = (tts / "espeak-ng").string();
    std::error_code ec;
    std::vector<fs::path> dirs;
    for (const auto& e : fs::directory_iterator(tts, ec))
        if (e.is_directory() && e.path().filename().string().rfind("piper-", 0) == 0) dirs.push_back(e.path());
    std::sort(dirs.begin(), dirs.end());
    int count = 0;
    for (const auto& d : dirs) {
        std::string lang, speaker;
        if (!splitPiperDir(d.filename().string(), lang, speaker)) continue;
        if (!SherpaTts::looksComplete(SherpaTts::Kind::Piper, d.string())) continue;
        brain::VoiceInfo v;
        v.id = "piper-" + speaker;
        v.name = speaker;
        v.engine = "Piper";
        v.ru = lang.rfind("ru", 0) == 0;
        v.en = lang.rfind("en", 0) == 0;
        if (!v.ru && !v.en) continue;
        v.licence = "Piper voice: see MODEL_CARD in " + d.string();
        for (const auto& k : kPiperKnown) {
            if (speaker == k.key) {
                v.name = k.name;
                v.gender = k.gender;
                v.licence = k.licence;
            }
        }
        const std::string espeakVoice = piperEspeakVoice(d, lang);
        v.model = "VITS (Piper) " + lang + ", eSpeak phonemes \"" + espeakVoice + "\", in " + d.string();
        const std::string label = v.label();
        auto engine = std::make_shared<SherpaTts>(SherpaTts::Kind::Piper, src.sherpaLibDir, d.string());
        box.add(v, [engine, label, espeakDir, espeakVoice] {
            return std::make_unique<AsyncVoice>(
                label, [engine, label, espeakDir, espeakVoice](const std::string& text, brain::Lang, uint32_t rate,
                                                                std::vector<int16_t>& pcm, std::string& w) {
                    std::string err;
                    EspeakPhonemizer* ph = EspeakPhonemizer::shared(espeakDir, err);
                    if (!ph) {
                        w = label + ": " + err;
                        return false;
                    }
                    const auto sentences = ph->phonemize(text, espeakVoice);
                    int got = 0;
                    const auto samples = engine->generate(text, 0, "", sentences, got, err);
                    if (samples.empty()) {
                        if (!err.empty()) w = label + ": " + err;
                        return false;
                    }
                    pcm = toPcm16(samples, got, rate);
                    return true;
                });
        });
        ++count;
    }
    if (count == 0) {
        lines.push_back("piper: not downloaded (toy/tools/get-tts)");
        return;
    }
    std::string extra;
#ifdef _WIN32
    if (!EspeakPhonemizer::looksComplete(espeakDir)) extra = ", but eSpeak NG is missing in " + espeakDir;
#endif
    lines.push_back("piper: " + std::to_string(count) + " voices" + extra);
}

void registerSupertonic(brain::VoiceBox& box, const VoiceSources& src, std::vector<std::string>& lines) {
    const std::string dir = (fs::path(src.ttsDir) / "supertonic-3").string();
    if (!SherpaTts::looksComplete(SherpaTts::Kind::Supertonic, dir)) {
        lines.push_back("supertonic: not downloaded (toy/tools/get-tts)");
        return;
    }
    auto engine = std::make_shared<SherpaTts>(SherpaTts::Kind::Supertonic, src.sherpaLibDir, dir);
    // voice.bin holds the ten preset styles in file-name order: F1-F5, M1-M5.
    for (int sid = 0; sid < 10; ++sid) {
        const bool female = sid < 5;
        const std::string style = std::string(female ? "F" : "M") + std::to_string(sid % 5 + 1);
        brain::VoiceInfo v;
        v.id = "supertonic-" + style;
        v.name = "Supertonic " + style;
        v.engine = "Supertonic 3";
        v.gender = female ? "female" : "male";
        v.ru = v.en = true;
        v.licence = "Supertonic 3: weights OpenRAIL-M (use restrictions, commercial use allowed), code MIT";
        v.model = "Supertonic 3 speaker " + std::to_string(sid) + " of 10 (style " + style + "), in " + dir;
        const std::string label = v.label();
        box.add(v, [engine, sid, label] {
            return std::make_unique<AsyncVoice>(label, [engine, sid, label](const std::string& text, brain::Lang lang,
                                                                           uint32_t rate, std::vector<int16_t>& pcm,
                                                                           std::string& w) {
                int got = 0;
                std::string err;
                const auto samples = engine->generate(text, sid, brain::toString(lang), {}, got, err);
                if (samples.empty()) {
                    if (!err.empty()) w = label + ": " + err;
                    return false;
                }
                pcm = toPcm16(samples, got, rate);
                return true;
            });
        });
    }
    lines.push_back("supertonic: 10 voices (Russian and English)");
}

// Cuts the silence some engines put around speech (Supertonic: ~0.7 s each
// side), keeping 60 ms, so the toy starts talking and listening sooner.
void trimSilence(std::vector<int16_t>& pcm, uint32_t rate) {
    const size_t win = std::max<size_t>(1, rate / 100);  // 10 ms
    auto loud = [&](size_t at) {
        for (size_t i = at; i < std::min(at + win, pcm.size()); ++i)
            if (std::abs(static_cast<int>(pcm[i])) > 600) return true;
        return false;
    };
    size_t first = 0;
    while (first < pcm.size() && !loud(first)) first += win;
    if (first >= pcm.size()) return;  // all quiet: leave it alone
    size_t last = (pcm.size() - 1) / win * win;
    while (last > first && !loud(last)) last -= win;
    const size_t keep = rate * 60 / 1000;
    const size_t b = first > keep ? first - keep : 0;
    const size_t e = std::min(pcm.size(), last + win + keep);
    pcm = std::vector<int16_t>(pcm.begin() + static_cast<std::ptrdiff_t>(b), pcm.begin() + static_cast<std::ptrdiff_t>(e));
}

}  // namespace

// ----------------------------------------------------------------- AsyncVoice

AsyncVoice::AsyncVoice(std::string name, Synth synth) : name_(std::move(name)), synth_(std::move(synth)) {
    worker_ = std::thread([this] { run(); });
}

AsyncVoice::~AsyncVoice() {
    {
        std::lock_guard<std::mutex> l(m_);
        quit_ = true;
    }
    cv_.notify_all();
    if (worker_.joinable()) worker_.join();
}

void AsyncVoice::start(const std::string& text, brain::Lang lang, uint32_t sampleRate) {
    {
        std::lock_guard<std::mutex> l(m_);
        jobId_ = ++wanted_;
        jobText_ = text;
        jobLang_ = lang;
        jobRate_ = sampleRate;
    }
    cv_.notify_all();
}

bool AsyncVoice::poll(std::vector<int16_t>& pcm) {
    std::lock_guard<std::mutex> l(m_);
    if (wanted_ == 0 || doneId_ != wanted_) return false;
    pcm = std::move(done_);
    done_.clear();
    doneId_ = 0;
    wanted_ = 0;
    return true;
}

void AsyncVoice::cancel() {
    std::lock_guard<std::mutex> l(m_);
    wanted_ = 0;
    jobId_ = 0;
}

void AsyncVoice::run() {
    for (;;) {
        uint64_t id;
        std::string text;
        brain::Lang lang;
        uint32_t rate;
        {
            std::unique_lock<std::mutex> l(m_);
            cv_.wait(l, [&] { return quit_ || jobId_ != 0; });
            if (quit_) return;
            id = jobId_;
            jobId_ = 0;
            text = jobText_;
            lang = jobLang_;
            rate = jobRate_;
        }
        std::vector<int16_t> pcm;
        std::string w;
        if (!text.empty() && !synth_(text, lang, rate, pcm, w)) {
            if (w.empty()) w = name_ + " failed; using babble";
            pcm = brain::BabbleVoice::synthesize(text, rate);
        } else {
            trimSilence(pcm, rate);
        }
        if (!w.empty()) warn(w);
        std::lock_guard<std::mutex> l(m_);
        if (id == wanted_) {
            done_ = std::move(pcm);
            doneId_ = id;
        }
    }
}

std::string takeVoiceWarning() {
    std::lock_guard<std::mutex> l(gWarnMutex);
    std::string w;
    w.swap(gWarning);
    return w;
}

// ------------------------------------------------------------------- catalogue

std::vector<std::string> registerVoices(brain::VoiceBox& box, const VoiceSources& src) {
    std::vector<std::string> lines;
    if (!src.ttsDir.empty()) {
        // Supertonic first: one character in both languages, permissive licence.
        registerSupertonic(box, src, lines);
        registerPiper(box, src, lines);
    }
    if (src.osVoices) {
#ifdef _WIN32
        registerWindowsVoices(box, lines);
#else
        registerEspeakVoice(box, lines);
#endif
    }
    box.add({"babble", "babble", "babble", "", true, true, "ours: a synthetic tone per syllable",
             "built in: a tone per syllable, no model"},
            [] { return std::make_unique<brain::BabbleVoice>(); });
    return lines;
}

std::string findTtsDir(const std::string& option, const char* argv0) {
    if (!option.empty()) return option;
    std::error_code ec;
    std::vector<fs::path> candidates = {fs::path(".toy-sim") / "tts"};
    if (argv0 && *argv0) {
        const fs::path exe = fs::absolute(fs::path(argv0), ec).parent_path();
        for (fs::path p = exe; !p.empty() && p != p.root_path(); p = p.parent_path())
            candidates.push_back(p / ".toy-sim" / "tts");
    }
    for (const auto& c : candidates)
        if (fs::is_directory(c, ec)) return c.string();
    return (fs::path(".toy-sim") / "tts").string();
}

std::string voiceList(const brain::VoiceBox& box) {
    std::string out;
    for (const auto& v : box.voices()) {
        std::string langs = v.ru && v.en ? "ru,en" : v.ru ? "ru" : "en";
        const brain::VoiceInfo* ru = box.current(brain::Lang::Ru);
        const brain::VoiceInfo* en = box.current(brain::Lang::En);
        std::string mark = (ru && ru->id == v.id ? "R" : " ");
        mark += (en && en->id == v.id ? "E" : " ");
        char line[160];
        std::snprintf(line, sizeof line, "%s %-28s %-6s ", mark.c_str(), v.id.c_str(), langs.c_str());
        out += line + v.label() + (v.gender.empty() ? "" : ", " + v.gender) + "\n      " + v.licence + "\n";
    }
    return out;
}

}  // namespace toy::sim
