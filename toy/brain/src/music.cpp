#include "toy/brain/music.hpp"

#include "toy/brain/sing_phonemes.hpp"

#include <algorithm>
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <cstddef>
#include <sstream>

namespace toy::brain {

namespace {

constexpr double kPi = 3.14159265358979323846;

bool isVowel(char32_t c) {
    switch (c) {
        case 'a': case 'e': case 'i': case 'o': case 'u': case 'y':
        case 'A': case 'E': case 'I': case 'O': case 'U': case 'Y':
            return true;
        default: break;
    }
    // а е ё и о у ы э ю я (both cases)
    for (char32_t v : {0x430, 0x435, 0x451, 0x438, 0x43E, 0x443, 0x44B, 0x44D, 0x44E, 0x44F})
        if (c == v || c == v - 0x20 || (v == 0x451 && c == 0x401)) return true;
    return false;
}

bool isLetter(char32_t c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= 0x400 && c <= 0x4FF) || c == '\'';
}

double secondsPerBeat(float bpm) { return 60.0 / std::max(20.0f, bpm); }

// Per-frame pitch period in samples (0 = unvoiced), by normalised
// autocorrelation over 70..600 Hz, one frame per `hop` samples.
std::vector<int> pitchPeriods(const std::vector<float>& x, uint32_t rate, size_t hop) {
    const int minLag = std::max(2, static_cast<int>(rate / 600));
    const int maxLag = static_cast<int>(rate / 70);
    const size_t win = static_cast<size_t>(maxLag) * 2;
    std::vector<int> out;
    float peak = 0.0f;
    for (float v : x) peak = std::max(peak, std::fabs(v));
    for (size_t start = 0; start + win + maxLag < x.size() || start == 0; start += hop) {
        if (start + win + maxLag >= x.size()) {
            out.push_back(0);
            break;
        }
        double e0 = 0.0;
        for (size_t i = 0; i < win; ++i) e0 += static_cast<double>(x[start + i]) * x[start + i];
        const double rms = std::sqrt(e0 / win);
        if (rms < 0.04 * peak) {
            out.push_back(0);
            continue;
        }
        double best = 0.0;
        int bestLag = 0;
        for (int lag = minLag; lag <= maxLag; ++lag) {
            double c = 0.0, e1 = 0.0;
            for (size_t i = 0; i < win; ++i) {
                const double b = x[start + i + static_cast<size_t>(lag)];
                c += x[start + i] * b;
                e1 += b * b;
            }
            const double r = c / std::sqrt(e0 * e1 + 1e-12);
            // Prefer the shortest lag that is nearly as good (avoids octave errors).
            if (r > best * 1.08 || (bestLag == 0 && r > best)) {
                best = r;
                bestLag = lag;
            }
        }
        out.push_back(best > 0.5 ? bestLag : 0);
    }
    return out;
}

std::vector<float> toFloat(const std::vector<int16_t>& pcm) {
    std::vector<float> f(pcm.size());
    for (size_t i = 0; i < pcm.size(); ++i) f[i] = pcm[i] / 32768.0f;
    return f;
}

}  // namespace

int parsePitch(const std::string& s) {
    if (s.size() < 2) return -1;
    static const int base[] = {9, 11, 0, 2, 4, 5, 7};  // A B C D E F G
    const char n = static_cast<char>(std::toupper(static_cast<unsigned char>(s[0])));
    if (n < 'A' || n > 'G') return -1;
    int v = base[n - 'A'];
    size_t i = 1;
    if (s[i] == '#') {
        ++v;
        ++i;
    } else if (s[i] == 'b') {
        --v;
        ++i;
    }
    if (i >= s.size() || !std::isdigit(static_cast<unsigned char>(s[i]))) return -1;
    const int octave = s[i] - '0';
    if (i + 1 != s.size()) return -1;
    return 12 * (octave + 1) + v;
}

double midiHz(double midi) { return 440.0 * std::pow(2.0, (midi - 69.0) / 12.0); }

std::vector<Note> parseNotes(const std::string& line) {
    std::vector<Note> out;
    std::istringstream in(line);
    std::string tok;
    while (in >> tok) {
        const size_t c1 = tok.rfind(':');
        if (c1 == std::string::npos || c1 == 0) continue;
        const size_t c0 = tok.rfind(':', c1 - 1);
        if (c0 == std::string::npos) continue;
        Note n;
        std::string syl = tok.substr(0, c0);
        const std::string pitch = tok.substr(c0 + 1, c1 - c0 - 1);
        // strtof, not stof: the WebAssembly build for the Rust simulator has no exceptions.
        const std::string beats = tok.substr(c1 + 1);
        char* end = nullptr;
        n.beats = std::strtof(beats.c_str(), &end);
        if (end == beats.c_str() || !std::isfinite(n.beats)) continue;
        if (n.beats <= 0.0f) continue;
        if (pitch == "R" || pitch == "r") {
            n.midi = -1;
            n.syl.clear();
            out.push_back(n);
            continue;
        }
        n.midi = parsePitch(pitch);
        if (n.midi < 0) continue;
        if (!syl.empty() && syl[0] == '*') {
            n.gap = true;
            syl.erase(0, 1);
        }
        const size_t eq = syl.find('=');
        std::string say;
        if (eq != std::string::npos) {
            say = syl.substr(eq + 1);
            syl.erase(eq);
        }
        if (!syl.empty() && syl.back() == '-') {
            n.wordEnd = false;
            syl.pop_back();
        }
        if (!say.empty() && say.back() == '-') {
            n.wordEnd = false;
            say.pop_back();
        }
        // "_" joins words on one note ("С_днём").
        std::replace(syl.begin(), syl.end(), '_', ' ');
        std::replace(say.begin(), say.end(), '_', ' ');
        if (syl == "{name}") {
            n.slot = true;
            syl.clear();
        }
        n.syl = syl;
        n.say = say.empty() ? syl : say;
        out.push_back(n);
    }
    return out;
}

std::string lyrics(const std::vector<Note>& notes, bool hideGap) {
    std::string s;
    bool inWord = false;
    bool gapShown = false;
    for (const Note& n : notes) {
        if (n.midi < 0 || n.syl.empty()) continue;
        if (!inWord && !s.empty()) s += ' ';
        if (hideGap && n.gap) {
            if (!gapShown) s += "...";
            gapShown = true;
        } else {
            gapShown = false;
            s += n.syl;
        }
        inWord = !n.wordEnd;
    }
    return s;
}

std::vector<std::string> splitSyllables(const std::string& word) {
    const std::u32string u = toU32(word);
    // Vowel groups and where they are.
    std::vector<std::pair<size_t, size_t>> groups;  // [begin, end) of each vowel group
    for (size_t i = 0; i < u.size();) {
        if (isVowel(u[i])) {
            size_t j = i;
            // Russian: each vowel is its own syllable; English: "ea", "oo" stay together.
            const bool latin = u[i] < 0x80;
            ++j;
            while (latin && j < u.size() && isVowel(u[j]) && u[j] != 'y') ++j;
            groups.emplace_back(i, j);
            i = j;
        } else {
            ++i;
        }
    }
    // English silent final "e" ("Jane", "Mike") is not a syllable.
    if (groups.size() > 1) {
        const auto& g = groups.back();
        if (g.second == u.size() && g.second - g.first == 1 && (u[g.first] == 'e' || u[g.first] == 'E') && u[0] < 0x80)
            groups.pop_back();
    }
    if (groups.size() <= 1) return {word};
    std::vector<std::string> out;
    size_t start = 0;
    for (size_t k = 0; k + 1 < groups.size(); ++k) {
        const size_t a = groups[k].second, b = groups[k + 1].first;  // consonants between
        // One consonant goes with the next vowel; of several, the last one
        // does, and the one before it too if they start a syllable together
        // ("Ан-дрей": a stop or fricative before р or л).
        size_t cut = b > a ? b - 1 : a;
        auto sonorant = [](char32_t c) {
            return c == 0x440 || c == 0x43B || c == 0x420 || c == 0x41B || c == 'r' || c == 'l';
        };
        auto vowelLike = [](char32_t c) { return c == 0x439 || c == 0x419 || c == 0x440 || c == 0x43B || c == 0x43C ||
                                                 c == 0x43D || c == 0x420 || c == 0x41B || c == 0x41C || c == 0x41D; };
        if (b > a + 1 && sonorant(u[b - 1]) && !vowelLike(u[b - 2])) cut = b - 2;
        // English digraphs stay together ("Sa-sha", "Ka-thy").
        if (cut > a && cut < b && (u[cut] == 'h' || u[cut] == 'H') &&
            std::string("sctpwSCTPW").find(static_cast<char>(u[cut - 1])) != std::string::npos)
            --cut;
        // Russian soft and hard signs stay with the consonant before them.
        if (cut > a && (u[cut] == 0x44C || u[cut] == 0x44A || u[cut] == 0x42C || u[cut] == 0x42A)) cut = b;
        if (cut > a && (u[cut - 1] == 0x439 || u[cut - 1] == 0x419)) cut = std::max(cut, a + 1);  // й closes
        out.push_back(toUtf8(u.substr(start, cut - start)));
        start = cut;
    }
    out.push_back(toUtf8(u.substr(start)));
    return out;
}

std::vector<Note> fillSlot(const std::vector<Note>& notes, const std::string& text) {
    std::vector<std::string> sy;
    std::vector<bool> ends;
    // Split on spaces, keeping the capitalisation for captions.
    std::istringstream in(text);
    std::string w;
    while (in >> w) {
        std::string clean;
        for (char32_t c : toU32(w))
            if (isLetter(c) || c == '-') clean += toUtf8(std::u32string(1, c));
        if (clean.empty()) continue;
        const auto parts = splitSyllables(clean);
        for (size_t i = 0; i < parts.size(); ++i) {
            sy.push_back(parts[i]);
            ends.push_back(i + 1 == parts.size());
        }
    }
    std::vector<Note> out;
    for (size_t i = 0; i < notes.size();) {
        if (!notes[i].slot) {
            out.push_back(notes[i++]);
            continue;
        }
        size_t j = i;
        while (j < notes.size() && notes[j].slot) ++j;
        std::vector<Note> slot(notes.begin() + static_cast<long>(i), notes.begin() + static_cast<long>(j));
        if (sy.empty()) {
            for (Note n : slot) {
                n.slot = false;
                n.midi = -1;
                out.push_back(n);
            }
        } else if (sy.size() <= slot.size()) {
            for (size_t k = 0; k < sy.size(); ++k) {
                Note n = slot[k];
                n.slot = false;
                n.syl = n.say = sy[k];
                n.wordEnd = ends[k];
                // The last syllable holds the notes that are left.
                if (k + 1 == sy.size())
                    for (size_t r = k + 1; r < slot.size(); ++r) n.beats += slot[r].beats;
                out.push_back(n);
            }
        } else {
            for (size_t k = 0; k + 1 < slot.size(); ++k) {
                Note n = slot[k];
                n.slot = false;
                n.syl = n.say = sy[k];
                n.wordEnd = ends[k];
                out.push_back(n);
            }
            // The rest share the last note.
            const Note last = slot.back();
            const size_t rest = sy.size() - (slot.size() - 1);
            for (size_t k = slot.size() - 1; k < sy.size(); ++k) {
                Note n = last;
                n.slot = false;
                n.beats = last.beats / static_cast<float>(rest);
                n.syl = n.say = sy[k];
                n.wordEnd = ends[k];
                out.push_back(n);
            }
        }
        i = j;
    }
    return out;
}

SongPart speakPart(std::string text) {
    SongPart p;
    p.kind = SongPart::Kind::Speak;
    p.text = std::move(text);
    return p;
}

SongPart singPart(std::vector<Note> notes, float bpm, int transpose, float gain) {
    SongPart p;
    p.kind = SongPart::Kind::Sing;
    p.notes = std::move(notes);
    p.bpm = bpm;
    p.transpose = transpose;
    p.gain = gain;
    return p;
}

SongPart togetherPart(std::vector<Note> notes, float bpm, int transpose) {
    SongPart p = singPart(std::move(notes), bpm, transpose, 1.0f);
    p.together = true;
    return p;
}

SongPart humPart(std::vector<Note> notes, float bpm, int transpose, float gain) {
    SongPart p = singPart(std::move(notes), bpm, transpose, gain);
    p.kind = SongPart::Kind::Hum;
    return p;
}

std::vector<float> toneMelody(const std::vector<Note>& notes, float bpm, int transpose, uint32_t rate, float level) {
    const double spb = secondsPerBeat(bpm);
    double total = 0.0;
    for (const Note& n : notes) total += n.beats * spb;
    std::vector<float> out(static_cast<size_t>((total + 0.3) * rate), 0.0f);
    double t0 = 0.0;
    for (const Note& n : notes) {
        const double dur = n.beats * spb;
        if (n.midi >= 0) {
            const double f = midiHz(n.midi + transpose);
            const size_t start = static_cast<size_t>(t0 * rate);
            const size_t len = static_cast<size_t>((dur * 0.92 + 0.12) * rate);  // a little ring after
            const double attack = 0.02, release = std::min(0.25, dur * 0.5);
            double phase = 0.0;
            for (size_t i = 0; i < len && start + i < out.size(); ++i) {
                const double t = static_cast<double>(i) / rate;
                double env = t < attack ? t / attack : 1.0;
                const double held = dur * 0.92;
                if (t > held - release) env *= std::max(0.0, (held + 0.12 - t) / (release + 0.12));
                env *= 0.85 + 0.15 * std::exp(-t * 6.0);  // a soft pluck at the start
                phase += 2 * kPi * f / rate;
                const double v = 0.75 * std::sin(phase) + 0.18 * std::sin(2 * phase) + 0.07 * std::sin(3 * phase);
                out[start + i] += static_cast<float>(level * env * v);
            }
        }
        t0 += dur;
    }
    return out;
}

std::vector<float> singSyllable(const std::vector<int16_t>& speech, uint32_t rate, double hz, double seconds,
                                size_t& onsetSamples, bool vibrato) {
    onsetSamples = 0;
    std::vector<float> x = toFloat(speech);
    // Trim the voice's own silence before and after.
    float peak = 0.0f;
    for (float v : x) peak = std::max(peak, std::fabs(v));
    const size_t outLen = static_cast<size_t>(std::max(0.05, seconds) * rate);
    if (peak < 1e-4f) return std::vector<float>(outLen, 0.0f);
    const float thr = peak * 0.02f;
    size_t a = 0, b = x.size();
    while (a < b && std::fabs(x[a]) < thr) ++a;
    while (b > a && std::fabs(x[b - 1]) < thr) --b;
    x = std::vector<float>(x.begin() + static_cast<long>(a), x.begin() + static_cast<long>(b));

    const size_t hop = std::max<size_t>(1, rate / 200);  // 5 ms frames
    const std::vector<int> per = pitchPeriods(x, rate, hop);
    long v0 = -1, v1 = -1;
    for (size_t i = 0; i < per.size(); ++i)
        if (per[i] > 0) {
            if (v0 < 0) v0 = static_cast<long>(i);
            v1 = static_cast<long>(i);
        }
    const double target = std::max(40.0, hz);
    const double T = rate / target;

    std::vector<float> out;
    if (v0 < 0 || v1 - v0 < 2) {
        // Nothing voiced (a whisper, a click): play it as it is, then hold silence.
        out = x;
        out.resize(std::max(out.size(), outLen), 0.0f);
        return out;
    }
    const size_t nucA = static_cast<size_t>(v0) * hop;
    const size_t nucB = std::min(x.size(), static_cast<size_t>(v1 + 1) * hop);
    // Consonants: at most 150 ms before and 120 ms after the vowel.
    const size_t maxOn = rate * 150 / 1000, maxOff = rate * 80 / 1000;
    const size_t onFrom = nucA > maxOn ? nucA - maxOn : 0;
    const size_t offTo = std::min(x.size(), nucB + maxOff);
    onsetSamples = nucA - onFrom;
    const size_t coda = offTo - nucB;
    const size_t nucOut = outLen > coda / 2 + rate / 25 ? outLen - coda / 2 : rate / 25;

    // Gain: the vowel at a steady loudness whatever the voice did.
    double e = 0.0;
    for (size_t i = nucA; i < nucB; ++i) e += static_cast<double>(x[i]) * x[i];
    const double rms = std::sqrt(e / std::max<size_t>(1, nucB - nucA));
    const float g = static_cast<float>(rms > 1e-5 ? 0.22 / rms : 1.0);

    out.assign(onsetSamples + nucOut + coda + rate / 50, 0.0f);
    for (size_t i = 0; i < onsetSamples; ++i) out[i] = x[onFrom + i] * g;

    // Analysis marks across the vowel, one per period.
    std::vector<std::pair<size_t, size_t>> marks;  // position, period
    for (size_t m = nucA; m < nucB;) {
        const size_t f = std::min(per.size() - 1, m / hop);
        size_t p = per[f] > 0 ? static_cast<size_t>(per[f]) : 0;
        if (p == 0) {
            // An unvoiced frame inside the vowel: the nearest voiced period.
            for (size_t d = 1; d < per.size() && p == 0; ++d) {
                if (f >= d && per[f - d] > 0) p = static_cast<size_t>(per[f - d]);
                else if (f + d < per.size() && per[f + d] > 0) p = static_cast<size_t>(per[f + d]);
            }
            if (p == 0) p = rate / 150;
        }
        marks.emplace_back(m, p);
        m += p;
    }
    // Synthesis: grains of two analysis periods, Hann-windowed, one per
    // target period, walking through the vowel at the stretched speed.
    const size_t base = onsetSamples;
    double t = 0.0;
    while (t < static_cast<double>(nucOut)) {
        const double frac = t / nucOut;
        const double pos = nucA + frac * (nucB - nucA);
        size_t k = 0;
        double bestD = 1e300;
        for (size_t i = 0; i < marks.size(); ++i) {
            const double d = std::fabs(static_cast<double>(marks[i].first) - pos);
            if (d < bestD) {
                bestD = d;
                k = i;
            }
        }
        const size_t m = marks[k].first, P = marks[k].second;
        const float amp = static_cast<float>(std::min(2.0, T / P));
        const long centre = static_cast<long>(base + t);
        for (long i = -static_cast<long>(P); i < static_cast<long>(P); ++i) {
            const long src = static_cast<long>(m) + i;
            const long dst = centre + i;
            if (src < 0 || src >= static_cast<long>(x.size()) || dst < 0 || dst >= static_cast<long>(out.size())) continue;
            const float w = static_cast<float>(0.5 + 0.5 * std::cos(kPi * i / static_cast<double>(P)));
            out[static_cast<size_t>(dst)] += x[static_cast<size_t>(src)] * w * g * amp;
        }
        double period = T;
        const double secs = t / rate;
        if (vibrato && secs > 0.25) period = T / std::pow(2.0, 0.3 / 12.0 * std::sin(2 * kPi * 5.5 * (secs - 0.25)));
        t += period;
    }
    // The consonants after the vowel, from its end.
    const size_t codaAt = base + nucOut;
    // It fades out: what is left of the vowel there would sound at the voice's own pitch.
    for (size_t i = 0; i < coda && codaAt + i < out.size(); ++i)
        out[codaAt + i] += x[nucB + i] * g * (1.0f - static_cast<float>(i) / coda);
    // Soft edges so syllables join without clicks.
    const size_t fade = std::min<size_t>(out.size() / 4, rate / 100);
    for (size_t i = 0; i < fade; ++i) {
        out[i] *= static_cast<float>(i) / fade;
        out[out.size() - 1 - i] *= static_cast<float>(i) / fade;
    }
    return out;
}

std::vector<std::vector<int16_t>> cutSyllables(const std::vector<int16_t>& pcm, uint32_t rate, size_t n, bool loose) {
    if (n == 0 || pcm.empty()) return {};
    if (n == 1) return {pcm};
    const size_t hop = std::max<size_t>(1, rate / 100);  // 10 ms
    std::vector<float> x = toFloat(pcm);
    const std::vector<int> per = pitchPeriods(x, rate, hop);
    const size_t frames = std::min(per.size(), x.size() / hop);
    if (frames < n * 3) return {};
    std::vector<double> e(frames, 0.0);
    for (size_t f = 0; f < frames; ++f) {
        double s = 0.0;
        for (size_t i = 0; i < hop; ++i) s += static_cast<double>(x[f * hop + i]) * x[f * hop + i];
        e[f] = std::sqrt(s / hop) * (per[f] > 0 ? 1.0 : 0.25);  // vowels count, hiss hardly
    }
    // Smooth over 50 ms.
    std::vector<double> sm(frames, 0.0);
    for (size_t f = 0; f < frames; ++f) {
        double s = 0.0;
        int k = 0;
        for (long d = -2; d <= 2; ++d) {
            const long g = static_cast<long>(f) + d;
            if (g < 0 || g >= static_cast<long>(frames)) continue;
            s += e[static_cast<size_t>(g)];
            ++k;
        }
        sm[f] = s / k;
    }
    double top = 0.0;
    for (double v : sm) top = std::max(top, v);
    if (top <= 0.0) return {};
    // Peaks, strongest first, at least 70 ms apart, each with a real dip
    // (to 85 % or less) towards the next accepted peak.
    std::vector<size_t> cand;
    for (size_t f = 1; f + 1 < frames; ++f)
        if (sm[f] >= sm[f - 1] && sm[f] > sm[f + 1] && sm[f] > top * 0.08) cand.push_back(f);
    std::sort(cand.begin(), cand.end(), [&](size_t a, size_t b) { return sm[a] > sm[b]; });
    std::vector<size_t> peaks;
    for (size_t c : cand) {
        bool ok = true;
        for (size_t p : peaks) {
            const size_t lo = std::min(c, p), hi = std::max(c, p);
            if (hi - lo < (loose ? 4u : 6u)) {
                ok = false;
                break;
            }
            double dip = 1e300;
            for (size_t f = lo; f <= hi; ++f) dip = std::min(dip, sm[f]);
            if (!loose && dip > 0.93 * std::min(sm[lo], sm[hi])) {
                ok = false;
                break;
            }
        }
        if (ok) peaks.push_back(c);
        if (peaks.size() == n) break;
    }
    if (peaks.size() < n) return {};
    std::sort(peaks.begin(), peaks.end());
    std::vector<std::vector<int16_t>> out;
    size_t from = 0;
    for (size_t k = 0; k < n; ++k) {
        size_t to = frames;
        if (k + 1 < n) {
            to = peaks[k];
            for (size_t f = peaks[k]; f <= peaks[k + 1]; ++f)
                if (sm[f] < sm[to]) to = f;
        }
        const size_t a = from * hop, b = k + 1 < n ? to * hop : pcm.size();
        out.emplace_back(pcm.begin() + static_cast<long>(a), pcm.begin() + static_cast<long>(b));
        from = to;
    }
    return out;
}

std::vector<std::vector<size_t>> phrases(const std::vector<Note>& notes) {
    std::vector<std::vector<size_t>> out;
    std::vector<size_t> cur;
    for (size_t i = 0; i < notes.size(); ++i) {
        const Note& n = notes[i];
        if (n.midi < 0 || n.say.empty()) continue;
        cur.push_back(i);
        if (n.lineEnd || (n.wordEnd && cur.size() >= 10)) {
            out.push_back(cur);
            cur.clear();
        }
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

std::string Performer::key(const std::string& syl) const { return std::string(toString(lang_)) + ":" + syl; }

const std::vector<int16_t>* Performer::syllable(const std::string& syl) const {
    const std::string k = key(syl);
    for (const auto& [name, pcm] : syllables_)
        if (name == k) return &pcm;
    return nullptr;
}

const std::vector<std::vector<int16_t>>* Performer::phrase(const std::string& k) const {
    for (const auto& [name, parts] : phrases_)
        if (name == k) return &parts;
    return nullptr;
}

std::string Performer::phraseKey(const std::vector<Note>& notes, const std::vector<size_t>& idx,
                                 std::string* text) const {
    // The words as written: the voice reads "Twinkle", not "twin kul".
    std::string t;
    bool inWord = false;
    for (size_t i : idx) {
        if (!inWord && !t.empty()) t += ' ';
        t += notes[i].syl.empty() ? notes[i].say : notes[i].syl;
        inWord = !notes[i].wordEnd;
    }
    if (text) *text = t;
    return key(t) + "#" + std::to_string(idx.size());
}

void Performer::start(const Performance& p, Lang lang, uint32_t rate) {
    voice_.cancel();
    perf_ = p;
    lang_ = lang;
    if (rate != rate_ || cacheVoice_ != voice_.name()) {
        syllables_.clear();
        phrases_.clear();
    }
    // Keep the store small: a few songs' worth.
    if (syllables_.size() > 400) syllables_.erase(syllables_.begin(), syllables_.begin() + 100);
    if (phrases_.size() > 120) phrases_.erase(phrases_.begin(), phrases_.begin() + 30);
    if (rate != rate_) sung_.clear();
    if (sung_.size() > 120) sung_.erase(sung_.begin(), sung_.begin() + 30);
    rate_ = rate;
    cacheVoice_ = voice_.name();
    jobs_.clear();
    speech_.assign(perf_.size(), {});
    for (size_t i = 0; i < perf_.size(); ++i) {
        const SongPart& part = perf_[i];
        if (part.kind == SongPart::Kind::Speak) {
            if (!part.text.empty()) jobs_.push_back({Job::Kind::Speech, part.text, i, "", {}, {}, ""});
            continue;
        }
        if (part.kind != SongPart::Kind::Sing) continue;
        for (const auto& idx : phrases(part.notes)) {
            std::string text;
            const std::string k = phraseKey(part.notes, idx, &text);
            if (useSinger()) {
                Job j{Job::Kind::Sung, text, 0, "", {}, sungNotes(part.notes, idx, lang_, part.bpm, part.transpose), k};
                for (size_t n : idx) j.says.push_back(part.notes[n].say);
                j.key = sungKey(j.sung);
                if (sungPhrase(j.key)) continue;
                bool queued = false;
                for (const Job& q : jobs_) queued = queued || (q.kind == Job::Kind::Sung && q.key == j.key);
                if (!queued) jobs_.push_back(std::move(j));
                continue;
            }
            if (phrase(k)) continue;
            bool all = true;
            std::vector<std::string> says;
            for (size_t n : idx) {
                says.push_back(part.notes[n].say);
                all = all && syllable(part.notes[n].say);
            }
            if (all) continue;
            bool queued = false;
            for (const Job& j : jobs_) queued = queued || (j.kind == Job::Kind::Phrase && j.key == k);
            if (!queued) jobs_.push_back({Job::Kind::Phrase, text, 0, k, says, {}, ""});
        }
    }
    active_ = true;
    asked_ = false;
    next();
}

bool Performer::useSinger() const { return singer_ && singer_->sings(lang_); }

std::string Performer::sungKey(const std::vector<SungNote>& notes) const {
    std::string k = singer_ ? singer_->name() : "";
    char buf[48];
    for (const SungNote& n : notes) {
        k += '|';
        for (const auto& p : n.phonemes) k += p + ' ';
        std::snprintf(buf, sizeof buf, "%.2f:%.0f", n.midi, n.ms);
        k += buf;
    }
    return k;
}

const Performer::Sung* Performer::sungPhrase(const std::string& key) const {
    for (const Sung& s : sung_)
        if (s.key == key) return &s;
    return nullptr;
}

void Performer::next() {
    if (jobs_.empty()) {
        asked_ = false;
        return;
    }
    const Job& j = jobs_.front();
    singing_ = j.kind == Job::Kind::Sung;
    if (singing_) singer_->start(j.sung, rate_);
    else voice_.start(j.text, lang_, rate_);
    asked_ = true;
}

void Performer::take(const Job& job, std::vector<int16_t> pcm, size_t lead) {
    switch (job.kind) {
        case Job::Kind::Sung:
            if (!pcm.empty()) {
                sung_.push_back({job.key, std::move(pcm), lead});
            } else if (!phrase(job.phraseKey)) {
                // The singer failed: the speaking voice sings it.
                jobs_.push_back({Job::Kind::Phrase, job.text, 0, job.phraseKey, job.says, {}, ""});
            }
            break;
        case Job::Kind::Speech: speech_[job.index] = std::move(pcm); break;
        case Job::Kind::Syllable: syllables_.emplace_back(key(job.text), std::move(pcm)); break;
        case Job::Kind::Phrase: {
            auto parts = cutSyllables(pcm, rate_, job.says.size());
            if (parts.size() != job.says.size()) parts = cutSyllables(pcm, rate_, job.says.size(), true);
            if (parts.size() == job.says.size()) {
                phrases_.emplace_back(job.key, std::move(parts));
            } else {
                // No clear syllables in it: ask for them one at a time.
                for (const std::string& s : job.says) {
                    if (syllable(s)) continue;
                    bool queued = false;
                    for (const Job& j : jobs_) queued = queued || (j.kind == Job::Kind::Syllable && j.text == s);
                    if (!queued) jobs_.push_back({Job::Kind::Syllable, s, 0, "", {}, {}, ""});
                }
            }
            break;
        }
    }
}

bool Performer::poll(std::vector<int16_t>& pcm) {
    if (!active_) return false;
    while (asked_) {
        std::vector<int16_t> one;
        size_t lead = 0;
        if (singing_ ? !singer_->poll(one, lead) : !voice_.poll(one)) return false;
        const Job job = jobs_.front();
        jobs_.erase(jobs_.begin());
        take(job, std::move(one), lead);
        next();
    }
    pcm = assemble();
    active_ = false;
    return true;
}

void Performer::cancel() {
    voice_.cancel();
    if (singer_) singer_->cancel();
    active_ = false;
    asked_ = false;
    jobs_.clear();
}

std::vector<int16_t> Performer::assemble() {
    std::vector<float> mix;
    std::vector<float> vocal;  // the together parts' voice (ADR 0009)
    together_ = Together{};
    spans_.clear();
    const size_t partGap = rate_ * 150 / 1000;
    for (const SongPart& part : perf_) {
        if (!mix.empty()) mix.resize(mix.size() + partGap, 0.0f);
        if (vocal.size() < mix.size()) vocal.resize(mix.size(), 0.0f);
        const size_t at = mix.size();
        if (part.kind == SongPart::Kind::Speak) {
            const auto& s = speech_[static_cast<size_t>(&part - perf_.data())];
            mix.resize(at + s.size(), 0.0f);
            for (size_t i = 0; i < s.size(); ++i) mix[at + i] = s[i] / 32768.0f;
            continue;
        }
        const bool hum = part.kind == SongPart::Kind::Hum;
        const bool with = part.together && !hum;
        // Together: the tune leads the child when the toy's voice is down.
        size_t firstBeat = at;
        std::vector<float> line = toneMelody(part.notes, part.bpm, part.transpose, rate_,
                                             hum ? 0.32f : with ? 0.16f : (part.accompany ? 0.07f : 0.0f));
        if (!hum) {
            const double spb = secondsPerBeat(part.bpm);
            // The singer's phrases, if it sang them.
            const auto parts = phrases(part.notes);
            std::vector<const Sung*> sungParts(parts.size(), nullptr);
            // The first consonants may start before the first beat: leave room.
            size_t lead = rate_ * 150 / 1000;
            if (useSinger())
                for (size_t k = 0; k < parts.size(); ++k) {
                    sungParts[k] = sungPhrase(sungKey(sungNotes(part.notes, parts[k], lang_, part.bpm, part.transpose)));
                    if (k == 0 && sungParts[k]) lead = std::max(lead, sungParts[k]->lead);
                }
            firstBeat += lead;
            std::vector<float> voice(line.size() + lead + rate_ / 2, 0.0f);
            // Where each note's syllable comes from: its phrase, else on its own.
            std::vector<const std::vector<int16_t>*> src(part.notes.size(), nullptr);
            // Beat time of each note.
            std::vector<double> at0(part.notes.size() + 1, 0.0);
            for (size_t ni = 0; ni < part.notes.size(); ++ni) at0[ni + 1] = at0[ni] + part.notes[ni].beats * spb;
            for (size_t k = 0; k < parts.size(); ++k) {
                const auto& idx = parts[k];
                if (const Sung* sg = sungParts[k]) {
                    {
                        const long start = static_cast<long>(lead) + static_cast<long>(at0[idx.front()] * rate_) -
                                           static_cast<long>(sg->lead);
                        const size_t skip = start < 0 ? static_cast<size_t>(-start) : 0;
                        const size_t st = start < 0 ? 0 : static_cast<size_t>(start);
                        if (st + sg->pcm.size() > voice.size()) voice.resize(st + sg->pcm.size(), 0.0f);
                        for (size_t i = skip; i < sg->pcm.size(); ++i) voice[st + i - skip] += sg->pcm[i] / 32768.0f;
                        continue;
                    }
                }
                const auto* ph = phrase(phraseKey(part.notes, idx, nullptr));
                for (size_t j = 0; j < idx.size(); ++j)
                    src[idx[j]] = ph ? &(*ph)[j] : syllable(part.notes[idx[j]].say);
            }
            double t0 = 0.0;
            for (size_t ni = 0; ni < part.notes.size(); ++ni) {
                const Note& n = part.notes[ni];
                const double dur = n.beats * spb;
                const std::vector<int16_t>* said = src[ni];
                if (said) {
                    size_t onset = 0;
                    const std::vector<float> s =
                        singSyllable(*said, rate_, midiHz(n.midi + part.transpose), dur * 0.95, onset, dur > 0.6);
                    const long start = static_cast<long>(lead) + static_cast<long>(t0 * rate_) - static_cast<long>(onset);
                    if (start >= 0) {
                        const size_t st = static_cast<size_t>(start);
                        if (st + s.size() > voice.size()) voice.resize(st + s.size(), 0.0f);
                        for (size_t i = 0; i < s.size(); ++i) voice[st + i] += s[i];
                    }
                }
                t0 += dur;
            }
            if (with) {
                // The voice on its own track, the tune on the main one, and
                // where each note is sung.
                if (vocal.size() < at + voice.size()) vocal.resize(at + voice.size(), 0.0f);
                for (size_t i = 0; i < voice.size(); ++i) vocal[at + i] += voice[i] * part.gain;
                together_.beatMs = static_cast<uint32_t>(spb * 1000.0);
                bool lineStart = true;
                for (size_t ni = 0; ni < part.notes.size(); ++ni) {
                    const Note& n = part.notes[ni];
                    if (n.midi >= 0) {
                        SungWindow w;
                        w.start = static_cast<uint32_t>(at + lead + static_cast<size_t>(at0[ni] * rate_));
                        w.end = static_cast<uint32_t>(at + lead + static_cast<size_t>(at0[ni + 1] * rate_));
                        w.midi = n.midi + part.transpose;
                        w.lineStart = lineStart;
                        together_.notes.push_back(w);
                        lineStart = false;
                    }
                    if (n.lineEnd) lineStart = true;
                }
                std::vector<float> tune(line.size() + lead, 0.0f);
                for (size_t i = 0; i < line.size(); ++i) tune[lead + i] = line[i];
                line = std::move(tune);
                while (!line.empty() && std::fabs(line.back()) < 1e-4f) line.pop_back();
                if (mix.size() < at + line.size()) mix.resize(at + line.size(), 0.0f);
                for (size_t i = 0; i < line.size(); ++i) mix[at + i] += line[i] * part.gain;
                // Room for the voice's tail on the main track too.
                if (mix.size() < at + voice.size()) mix.resize(at + voice.size(), 0.0f);
                continue;
            }
            // Line up the tone with the voice's beats.
            std::vector<float> both(std::max(voice.size(), line.size() + lead), 0.0f);
            for (size_t i = 0; i < voice.size(); ++i) both[i] = voice[i];
            for (size_t i = 0; i < line.size(); ++i) both[lead + i] += line[i];
            line = std::move(both);
            // Trim the silent tail.
            while (!line.empty() && std::fabs(line.back()) < 1e-4f) line.pop_back();
        }
        mix.resize(at + line.size(), 0.0f);
        const auto ms = [&](size_t n) { return static_cast<uint32_t>(n * 1000ull / rate_); };
        spans_.push_back({ms(firstBeat), ms(mix.size()), part.bpm});
        for (size_t i = 0; i < line.size(); ++i) mix[at + i] += line[i] * part.gain;
    }
    std::vector<int16_t> out(mix.size());
    for (size_t i = 0; i < mix.size(); ++i)
        out[i] = static_cast<int16_t>(std::clamp(mix[i], -1.0f, 1.0f) * 32767.0f);
    if (!together_.notes.empty()) {
        vocal.resize(mix.size(), 0.0f);
        together_.vocal.resize(vocal.size());
        for (size_t i = 0; i < vocal.size(); ++i)
            together_.vocal[i] = static_cast<int16_t>(std::clamp(vocal[i], -1.0f, 1.0f) * 32767.0f);
    }
    return out;
}

}  // namespace toy::brain
