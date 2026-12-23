// How well the toy hears a child over its own voice (ADR 0011).
//
// duplex-bench REF.wav MIC.wav MARKS.txt CLEAN.wav [STT_DIR]
//   REF    what was sent to the speaker, MIC what the microphone heard,
//   MARKS  "start end id" in samples per child utterance.
// Prints how much of the toy's voice was removed, which utterances the voice
// detector noticed and how fast, false alarms, and (with STT_DIR) what the
// recogniser makes of each utterance before and after cleaning.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

#include "sim_stt.hpp"
#include "sim_support.hpp"
#include "toy/core/duplex_ear.hpp"
#include "toy/core/voice_detector.hpp"

using namespace toy;

int main(int argc, char** argv) {
    if (argc < 5) return 2;
    std::vector<int16_t> ref, mic;
    std::string err;
    if (!sim::readWav(argv[1], 16000, ref, err) || !sim::readWav(argv[2], 16000, mic, err)) {
        std::fprintf(stderr, "%s\n", err.c_str());
        return 1;
    }
    struct Mark { size_t from, to; int id; long heardMs = -1; };
    std::vector<Mark> marks;
    std::ifstream f(argv[3]);
    for (Mark m; f >> m.from >> m.to >> m.id;) marks.push_back(m);
    auto inside = [&](size_t i) { return std::any_of(marks.begin(), marks.end(), [&](const Mark& m) { return i >= m.from && i < m.to + 4800; }); };

    core::DuplexEar ear;
    core::VoiceDetector det;
    std::vector<int16_t> clean;
    double before = 0, after = 0;
    int alarms = 0;
    bool on = false;
    size_t fed = 0;
    ear.played(ref.data(), std::min<size_t>(ref.size(), 1600));  // queued ahead
    for (size_t at = 0; at + 80 <= mic.size(); at += 80) {
        if (at + 1680 <= ref.size()) ear.played(ref.data() + at + 1600, 80);
        ear.heard(mic.data() + at, 80);
        int16_t block[core::DuplexEar::kBlock];
        float floor;
        while (ear.next(block, floor)) {
            det.setEchoFloorDb(floor + 6.0f);
            det.feed(block, core::DuplexEar::kBlock);
            for (size_t i = 0; i < core::DuplexEar::kBlock; ++i) {
                const size_t j = clean.size();
                if (j > 80000 && !inside(j)) {
                    before += double(mic[j]) * mic[j];
                    after += double(block[i]) * block[i];
                }
                clean.push_back(block[i]);
            }
            fed = clean.size();
            const bool now = on ? det.quietMs() < 300 : det.runMs() >= 80;
            if (now && !on) {
                bool hit = false;
                for (Mark& m : marks)
                    if (fed >= m.from && fed < m.to + 4800) {
                        hit = true;
                        if (m.heardMs < 0) m.heardMs = static_cast<long>(fed - m.from) / 16;
                    }
                if (!hit) {
                    ++alarms;
                    std::printf("  false alarm at %.2f s\n", static_cast<double>(fed) / 16000.0);
                }
            }
            on = now;
            ear.setChildTalking(on);
        }
    }
    int noticed = 0;
    for (const Mark& m : marks) noticed += m.heardMs >= 0;
    std::printf("removed %.1f dB, delay %d samples (%s), left %.1f dB, noticed %d/%zu, false alarms %d\n",
                10 * std::log10(before / after), ear.delaySamples(), ear.located() ? "found" : "not found", ear.leftDb(), noticed,
                marks.size(), alarms);
    sim::WavWriter w;
    w.open(argv[4], 16000);
    w.write(clean.data(), clean.size());
    w.close();
    if (argc > 5) {
        auto stt = sim::SherpaRecognizer::open(argv[5], err);
        if (!stt) {
            std::fprintf(stderr, "%s\n", err.c_str());
            return 1;
        }
        for (const Mark& m : marks) {
            const size_t a = m.from > 6400 ? m.from - 6400 : 0, b = std::min(m.to + 6400, clean.size());
            auto cut = [&](const std::vector<int16_t>& v) { return std::vector<int16_t>(v.begin() + a, v.begin() + b); };
            std::printf("  %d after %4ld ms | raw: %s | clean: %s\n", m.id, m.heardMs,
                        stt->transcribe(cut(mic), 16000, brain::Lang::Ru).c_str(),
                        stt->transcribe(cut(clean), 16000, brain::Lang::Ru).c_str());
        }
    }
    return 0;
}
