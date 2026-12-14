#include "sim_speech.hpp"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>

#include "sim_support.hpp"

namespace toy::sim {

std::string ScriptedRecognizer::transcribe(const std::vector<int16_t>&, uint32_t, brain::Lang) {
    if (sim_.childSays.empty()) return "";
    std::string s = sim_.childSays.front();
    sim_.childSays.pop_front();
    return s;
}

namespace {

#ifdef _WIN32
constexpr const char* kPs1 = R"PS(param([string]$In, [string]$Out, [string]$Lang, [int]$Rate)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Speech
$s = New-Object System.Speech.Synthesis.SpeechSynthesizer
$v = $s.GetInstalledVoices() | Where-Object { $_.Enabled -and $_.VoiceInfo.Culture.TwoLetterISOLanguageName -eq $Lang } | Select-Object -First 1
if (-not $v) { $s.Dispose(); exit 3 }
$s.SelectVoice($v.VoiceInfo.Name)
$fmt = New-Object System.Speech.AudioFormat.SpeechAudioFormatInfo($Rate, [System.Speech.AudioFormat.AudioBitsPerSample]::Sixteen, [System.Speech.AudioFormat.AudioChannel]::Mono)
$s.SetOutputToWaveFile($Out, $fmt)
$s.Speak([System.IO.File]::ReadAllText($In, [System.Text.Encoding]::UTF8))
$s.Dispose()
)PS";
#endif

int runQuiet(const std::string& cmd) {
#ifdef _WIN32
    // cmd.exe strips one pair of outer quotes.
    return std::system(("\"" + cmd + " >NUL 2>&1\"").c_str());
#else
    return std::system((cmd + " >/dev/null 2>&1").c_str());
#endif
}

std::string q(const std::string& s) { return "\"" + s + "\""; }

}  // namespace

bool SystemVoice::available() {
#ifdef _WIN32
    return true;  // System.Speech ships with Windows
#else
    static const bool ok = runQuiet("espeak-ng --version") == 0;
    return ok;
#endif
}

SystemVoice::SystemVoice() {
#ifdef _WIN32
    engine_ = "Windows SAPI";
#else
    engine_ = "espeak-ng";
#endif
    std::error_code ec;
    auto dir = std::filesystem::temp_directory_path(ec) / "toy-sim-voice";
    std::filesystem::create_directories(dir, ec);
    dir_ = dir.string();
#ifdef _WIN32
    std::ofstream(dir / "speak.ps1", std::ios::binary) << kPs1;
#endif
    worker_ = std::thread([this] { run(); });
}

SystemVoice::~SystemVoice() {
    {
        std::lock_guard<std::mutex> l(m_);
        quit_ = true;
    }
    cv_.notify_all();
    if (worker_.joinable()) worker_.join();
}

void SystemVoice::start(const std::string& text, brain::Lang lang, uint32_t sampleRate) {
    {
        std::lock_guard<std::mutex> l(m_);
        ++counter_;
        jobId_ = ++wanted_;
        jobText_ = text;
        jobLang_ = lang;
        jobRate_ = sampleRate;
    }
    cv_.notify_all();
}

bool SystemVoice::poll(std::vector<int16_t>& pcm) {
    std::lock_guard<std::mutex> l(m_);
    if (wanted_ == 0 || doneId_ != wanted_) return false;
    pcm = std::move(done_);
    done_.clear();
    doneId_ = 0;
    wanted_ = 0;
    return true;
}

void SystemVoice::cancel() {
    std::lock_guard<std::mutex> l(m_);
    wanted_ = 0;
    jobId_ = 0;
}

std::string SystemVoice::warning() {
    std::lock_guard<std::mutex> l(m_);
    std::string w;
    w.swap(warning_);
    return w;
}

void SystemVoice::run() {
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
        std::string warn;
        if (text.empty()) {
            pcm.clear();
        } else if (!synthesize(text, lang, rate, pcm, warn)) {
            pcm = brain::BabbleVoice::synthesize(text, rate);
        }
        std::lock_guard<std::mutex> l(m_);
        if (!warn.empty()) warning_ = warn;
        if (id == wanted_) {
            done_ = std::move(pcm);
            doneId_ = id;
        }
    }
}

bool SystemVoice::synthesize(const std::string& text, brain::Lang lang, uint32_t rate, std::vector<int16_t>& out,
                             std::string& warning) {
    const auto base = std::filesystem::path(dir_);
    const std::string in = (base / "say.txt").string();
    const std::string wav = (base / "say.wav").string();
    {
        std::ofstream f(in, std::ios::binary | std::ios::trunc);
        f << text;
    }
    std::error_code ec;
    std::filesystem::remove(wav, ec);
#ifdef _WIN32
    const std::string ps1 = (base / "speak.ps1").string();
    const int rc = runQuiet("powershell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File " + q(ps1) + " -In " +
                            q(in) + " -Out " + q(wav) + " -Lang " + brain::toString(lang) + " -Rate " +
                            std::to_string(rate));
    if (rc == 3) {
        warning = lang == brain::Lang::Ru
                      ? "no Russian SAPI voice: add Russian speech in Windows Settings > Time & language > Speech"
                      : "no English SAPI voice found";
        return false;
    }
#else
    const int rc = runQuiet(std::string("espeak-ng -v ") + (lang == brain::Lang::Ru ? "ru" : "en-us") +
                            " -s 150 -f " + q(in) + " -w " + q(wav));
#endif
    if (rc != 0) {
        if (warning.empty()) warning = engine_ + " failed (exit " + std::to_string(rc) + "); using babble";
        return false;
    }
    std::string err;
    if (!readWav(wav, rate, out, err)) {
        warning = err;
        return false;
    }
    return !out.empty();
}

std::unique_ptr<brain::Voice> makeVoice(const std::string& choice) {
    if (choice == "none") return std::make_unique<brain::SilentVoice>();
    if (choice == "babble") return std::make_unique<brain::BabbleVoice>();
    if (choice == "system" || SystemVoice::available()) return std::make_unique<SystemVoice>();
    return std::make_unique<brain::BabbleVoice>();
}

}  // namespace toy::sim
