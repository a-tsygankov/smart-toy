#include "toy/core/duplex_ear.hpp"

#include <algorithm>
#include <cmath>

namespace toy::core {

namespace {
using Cx = std::complex<float>;

// In-place radix-2 FFT; n is a power of two. The inverse is scaled by 1/n.
void fft(std::vector<Cx>& a, bool inverse) {
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    // One table for the largest size asked for, shared by the smaller ones.
    static thread_local std::vector<Cx> table;
    if (table.size() < n / 2 || (table.size() * 2) % n != 0) {
        table.resize(n / 2);
        for (size_t k = 0; k < n / 2; ++k) {
            const double ang = -2.0 * 3.14159265358979323846 * static_cast<double>(k) / static_cast<double>(n);
            table[k] = Cx(static_cast<float>(std::cos(ang)), static_cast<float>(std::sin(ang)));
        }
    }
    const size_t full = table.size() * 2;
    for (size_t len = 2; len <= n; len <<= 1) {
        const size_t step = full / len;
        for (size_t i = 0; i < n; i += len) {
            for (size_t k = 0; k < len / 2; ++k) {
                const Cx t = table[k * step];
                const Cx b = a[i + k + len / 2];
                const float im = inverse ? -t.imag() : t.imag();
                const Cx v(b.real() * t.real() - b.imag() * im, b.real() * im + b.imag() * t.real());
                const Cx u = a[i + k];
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
            }
        }
    }
    if (inverse)
        for (Cx& v : a) v /= static_cast<float>(n);
}

// The second half of a real signal's spectrum mirrors the first.
void mirror(std::vector<Cx>& a) {
    const size_t n = a.size();
    for (size_t k = 1; k < n / 2; ++k) a[n - k] = std::conj(a[k]);
}

float toDb(double meanSquare) { return 10.0f * static_cast<float>(std::log10(meanSquare + 1e-12)); }

constexpr float kForget = 0.9995f;      // how surely the room stays as it is, per block
constexpr float kFit = 0.12f;  // a child alone reaches 0.07, the toy in the microphone 0.2 and more
constexpr float kFirstUncertainty = 1.0f;
constexpr float kRefActiveDb = -45.0f;  // played louder than this: an echo can be measured
// What is left of the echo: this percentile over the last 4 s of the toy talking.
// Long enough that a child who was not noticed does not count as echo.
constexpr size_t kDiffs = 250;
constexpr size_t kPercentile = 70;
constexpr size_t kEnough = 20;
}  // namespace

DuplexEar::DuplexEar(uint32_t sampleRate) : rate_(sampleRate ? sampleRate : 16000), minLag_(-static_cast<int>(rate_ * 15 / 100)) {
    reset();
}

void DuplexEar::reset() {
    x_.assign(kParts, std::vector<Cx>(kBins));
    w_.assign(kParts, std::vector<Cx>(kBins));
    p_.assign(kParts, std::vector<float>(kBins, kFirstUncertainty));
    noise_.assign(kBins, 0.0f);
    located_ = false;
    delay_ = 0;
    measured_ = false;
    diffs_.clear();
    rawDiffs_.clear();
    leftDb_ = rawDb_ = 6.0f;
    removedDb_ = 0.0f;
    begin();
}

void DuplexEar::begin() {
    ref_.clear();
    mic_.clear();
    done_ = 0;
    nextLocate_ = rate_ * 3 / 10;
    aligned_ = false;
    agreed_ = 0;
    head_ = 0;
    for (auto& x : x_) std::fill(x.begin(), x.end(), Cx());
    micPower_ = outPower_ = 0.0f;
    child_ = false;
}

void DuplexEar::played(const int16_t* s, size_t n) {
    for (size_t i = 0; i < n; ++i) ref_.push_back(s[i] / 32768.0f);
}

void DuplexEar::unplayed(size_t n) { ref_.resize(ref_.size() - std::min(n, ref_.size())); }

void DuplexEar::heard(const int16_t* s, size_t n) {
    for (size_t i = 0; i < n; ++i) mic_.push_back(s[i] / 32768.0f);
}

float DuplexEar::refAt(int64_t i) const {
    return i >= 0 && i < static_cast<int64_t>(ref_.size()) ? ref_[static_cast<size_t>(i)] : 0.0f;
}

// Where in what was played the newest half second of the microphone fits.
void DuplexEar::locate() {
    constexpr size_t kSize = 16384;
    const size_t len = std::min<size_t>(kSize / 2, done_);
    const int64_t from = static_cast<int64_t>(done_ - len);
    // Lag 0 of the correlation is a delay of minLag_ + kSize / 2.
    const int maxLag = minLag_ + static_cast<int>(kSize / 2);
    std::vector<Cx> m(kSize), r(kSize);
    double refEnergy = 0.0, micEnergy = 0.0;
    for (size_t i = 0; i < len; ++i) {
        const float v = mic_[static_cast<size_t>(from) + i];
        m[i] = v;
        micEnergy += static_cast<double>(v) * v;
    }
    for (size_t i = 0; i < kSize; ++i) {
        const float v = refAt(from - maxLag + static_cast<int64_t>(i));
        r[i] = v;
        refEnergy += static_cast<double>(v) * v;
    }
    if (toDb(refEnergy / static_cast<double>(kSize)) < kRefActiveDb) return;
    if (toDb(micEnergy / static_cast<double>(len)) < -60.0f) return;  // headphones, or a silent room
    fft(m, false);
    fft(r, false);
    // Whitened between 200 Hz and 6 kHz, where small speakers and voices are.
    const size_t lo = 200 * kSize / rate_, hi = std::min<size_t>(6000 * kSize / rate_, kSize / 2 - 1);
    float loudest = 0.0f;
    for (size_t k = lo; k <= hi; ++k) loudest = std::max(loudest, std::norm(r[k]));
    std::vector<Cx> c(kSize);
    float used = 0.0f;
    for (size_t k = lo; k <= hi; ++k) {
        if (std::norm(r[k]) < loudest * 1e-6f) continue;  // the toy said nothing there
        const Cx v = r[k] * std::conj(m[k]);
        const float mag = std::abs(v);
        if (mag > 1e-12f) {
            c[k] = v / mag;
            used += 1.0f;
        }
    }
    mirror(c);
    fft(c, true);
    // c[j]: the microphone's window starts j samples into the reference's.
    size_t best = 0;
    double sum = 0.0;
    for (size_t j = 0; j <= kSize / 2; ++j) {
        const float v = c[j].real();
        sum += static_cast<double>(v) * v;
        if (v > c[best].real()) best = j;
    }
    const float rms = static_cast<float>(std::sqrt(sum / (kSize / 2 + 1)));
    const float fit = c[best].real() * static_cast<float>(kSize) / std::max(2.0f * used, 1.0f);  // 1: the same sound, only moved
    if (c[best].real() < 9.0f * rms || fit < kFit) return;  // the toy's sound is not in the microphone, or not alone
    const int lag = maxLag - static_cast<int>(best);
    // The toy's sound is in the microphone whenever the toy is loud. A child's
    // first syllable fits many places, but the microphone was silent before it.
    std::vector<float> refDb, micDb;
    for (size_t i = 0; i + kBlock <= len; i += kBlock) {
        double sr = 0.0, sm = 0.0;
        for (size_t k = i; k < i + kBlock; ++k) {
            const float vr = refAt(from - lag + static_cast<int64_t>(k)), vm = mic_[static_cast<size_t>(from) + k];
            sr += static_cast<double>(vr) * vr;
            sm += static_cast<double>(vm) * vm;
        }
        refDb.push_back(toDb(sr / static_cast<double>(kBlock)));
        micDb.push_back(toDb(sm / static_cast<double>(kBlock)));
    }
    if (refDb.empty()) return;
    const float refTop = *std::max_element(refDb.begin(), refDb.end()), micTop = *std::max_element(micDb.begin(), micDb.end());
    size_t loud = 0, there = 0;
    for (size_t i = 0; i < refDb.size(); ++i) {
        if (refDb[i] < refTop - 20.0f) continue;
        ++loud;
        if (micDb[i] > micTop - 35.0f) ++there;
    }
    if (there * 4 < loud * 3) return;
    if (agreed_ && std::abs(lag - candidate_) <= 2) ++agreed_;
    else agreed_ = 1;
    candidate_ = lag;
    // One clear answer is enough to start with; a change needs two that agree.
    if (aligned_ && lag != delay_ && agreed_ < 2) return;
    if (!located_ || lag != delay_) {
        delay_ = lag;
        head_ = 0;
        // Refill the filter's past at the new place.
        std::vector<Cx> f(kFft);
        for (size_t part = 0; part < kParts; ++part) {
            const int64_t end = static_cast<int64_t>(done_) - static_cast<int64_t>(part * kBlock) - delay_ + kHeadroom;
            for (size_t i = 0; i < kFft; ++i) f[i] = refAt(end - static_cast<int64_t>(kFft) + static_cast<int64_t>(i));
            fft(f, false);
            std::copy_n(f.begin(), kBins, x_[part].begin());
        }
    }
    located_ = aligned_ = true;
}

void DuplexEar::cancel(const float* mic, float* out) {
    // The newest part of what was played, moved to where it is heard.
    head_ = (head_ + kParts - 1) % kParts;
    std::vector<Cx> f(kFft);
    const int64_t end = static_cast<int64_t>(done_ + kBlock) - delay_ + kHeadroom;
    for (size_t i = 0; i < kFft; ++i) f[i] = refAt(end - static_cast<int64_t>(kFft) + static_cast<int64_t>(i));
    fft(f, false);
    std::copy_n(f.begin(), kBins, x_[head_].begin());

    std::vector<Cx> y(kFft);
    for (size_t part = 0; part < kParts; ++part) {
        const auto& x = x_[(head_ + part) % kParts];
        const auto& w = w_[part];
        for (size_t k = 0; k < kBins; ++k) y[k] += x[k] * w[k];
    }
    mirror(y);
    fft(y, true);
    std::vector<Cx> e(kFft);
    for (size_t i = 0; i < kBlock; ++i) {
        out[i] = mic[i] - y[kBlock + i].real();
        e[kBlock + i] = out[i];
    }
    fft(e, false);

    // The Kalman step: learn fast where the echo is uncertain and strong,
    // slowly where somebody else is louder.
    std::vector<float> total(kBins);
    for (size_t part = 0; part < kParts; ++part) {
        const auto& x = x_[(head_ + part) % kParts];
        for (size_t k = 0; k < kBins; ++k) total[k] += p_[part][k] * std::norm(x[k]);
    }
    for (size_t k = 0; k < kBins; ++k) {
        noise_[k] = 0.8f * noise_[k] + 0.2f * std::norm(e[k]);
        total[k] = 0.5f * total[k] + 2.0f * noise_[k] + 1e-6f;
    }
    std::vector<Cx> g(kFft);
    for (size_t part = 0; part < kParts; ++part) {
        const auto& x = x_[(head_ + part) % kParts];
        auto& w = w_[part];
        auto& p = p_[part];
        for (size_t k = 0; k < kBins; ++k) {
            const float mu = p[k] / total[k];
            g[k] = mu * std::conj(x[k]) * e[k];
            p[k] *= std::max(0.0f, 1.0f - 0.5f * mu * std::norm(x[k]));
        }
        // Only the first half of each part is a filter; the rest would wrap around.
        mirror(g);
        fft(g, true);
        for (size_t i = 0; i < kBlock; ++i) g[kBlock + i] = Cx();
        fft(g, false);
        for (size_t k = 0; k < kBins; ++k) {
            w[k] = kForget * (w[k] + g[k]);
            p[k] = kForget * kForget * p[k] + (1.0f - kForget * kForget) * std::norm(w[k]) + 1e-9f;
        }
    }
}

// The loudest 16 ms of what can be echoing at a microphone sample.
float DuplexEar::playedDb(int64_t micPos) const {
    const int64_t block = static_cast<int64_t>(kBlock);
    // The delay is not known yet: anything played by now may be the one.
    const int64_t to = micPos - (aligned_ ? delay_ - 160 : minLag_);
    const int64_t from = to - static_cast<int64_t>(rate_) * (aligned_ ? 16 : 55) / 100;
    double best = 0.0;
    for (int64_t f = from; f < to; f += block) {
        double s = 0.0;
        for (int64_t i = f; i < f + block; ++i) s += static_cast<double>(refAt(i)) * refAt(i);
        best = std::max(best, s / static_cast<double>(block));
    }
    return toDb(best);
}

float DuplexEar::usual(std::deque<float>& diffs, float diff) {
    diffs.push_back(diff);
    if (diffs.size() > kDiffs) diffs.pop_front();
    if (diffs.size() < kEnough) return 6.0f;  // not known yet: only something very loud counts
    std::vector<float> d(diffs.begin(), diffs.end());
    const size_t at = d.size() * kPercentile / 100;
    std::nth_element(d.begin(), d.begin() + static_cast<std::ptrdiff_t>(at), d.end());
    return d[at];
}

bool DuplexEar::next(int16_t* clean, float& floorDb) {
    if (mic_.size() - done_ < kBlock) return false;
    const float* mic = mic_.data() + done_;
    float out[kBlock];
    std::copy_n(mic, kBlock, out);
    double micE = 0.0, outE = 0.0;
    for (size_t i = 0; i < kBlock; ++i) micE += static_cast<double>(mic[i]) * mic[i];
    if (located_) {
        cancel(mic, out);
        for (size_t i = 0; i < kBlock; ++i) outE += static_cast<double>(out[i]) * out[i];
        micPower_ = 0.9f * micPower_ + static_cast<float>(micE) * 0.1f;
        outPower_ = 0.9f * outPower_ + static_cast<float>(outE) * 0.1f;
        // Never make it worse: a filter that has not learned yet is not used.
        if (outPower_ > micPower_) {
            std::copy_n(mic, kBlock, out);
            outE = micE;
        }
    } else {
        outE = micE;
    }
    for (size_t i = 0; i < kBlock; ++i)
        clean[i] = static_cast<int16_t>(std::clamp(out[i] * 32768.0f, -32768.0f, 32767.0f));
    done_ += kBlock;

    const float ref = playedDb(static_cast<int64_t>(done_));
    if (ref > kRefActiveDb && !child_) {
        rawDb_ = usual(rawDiffs_, toDb(micE / kBlock) - ref);
        if (aligned_) {
            leftDb_ = usual(diffs_, toDb(outE / kBlock) - ref);
            measured_ = diffs_.size() >= kEnough;
            removedDb_ = 10.0f * std::log10((micPower_ + 1e-9f) / (std::min(outPower_, micPower_) + 1e-9f));
        }
    }
    // Until this line's delay is confirmed the filter may be off by a little,
    // which removes nothing: expect the whole echo.
    floorDb = ref + (aligned_ ? leftDb_ : rawDb_);

    if (done_ >= nextLocate_) {
        if (!child_) locate();
        nextLocate_ = done_ + (aligned_ && agreed_ >= 2 ? rate_ : rate_ * 3 / 10);
    }
    return true;
}

}  // namespace toy::core
