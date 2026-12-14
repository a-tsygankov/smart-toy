#include "toy/brain/voice_effects.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace toy::brain {

namespace {

constexpr double kPi = 3.14159265358979323846;

// WSOLA: output is `alpha` times longer, pitch unchanged. Each output frame
// is taken from near its nominal input position, at the offset that best
// continues the previous frame, and overlap-added with a Hann window.
std::vector<float> stretch(const std::vector<float>& in, uint32_t rate, double alpha) {
    const size_t n = std::max<size_t>(64, rate * 30 / 1000);  // 30 ms frames
    const size_t hs = n / 2;                                  // synthesis hop
    const double ha = hs / alpha;                             // analysis hop
    const long tol = static_cast<long>(rate * 8 / 1000);      // search +-8 ms
    const size_t outLen = static_cast<size_t>(in.size() * alpha);
    std::vector<float> out(outLen + n, 0.0f), norm(outLen + n, 0.0f), win(n);
    for (size_t i = 0; i < n; ++i) win[i] = static_cast<float>(0.5 - 0.5 * std::cos(2 * kPi * i / n));

    const long last = static_cast<long>(in.size()) - static_cast<long>(n);
    if (last <= 0) return in;
    long prev = 0;  // input start of the previous frame
    for (size_t k = 0;; ++k) {
        const size_t s = k * hs;
        if (s >= outLen) break;
        const long nominal = static_cast<long>(std::lround(k * ha));
        long best = std::clamp(nominal, 0L, last);
        if (k > 0) {
            // The input that naturally follows the previous frame.
            const long natural = prev + static_cast<long>(hs);
            double bestScore = -1e300;
            for (long d = -tol; d <= tol; d += 2) {
                const long c = std::clamp(nominal + d, 0L, last);
                if (natural + static_cast<long>(n) > static_cast<long>(in.size())) break;
                double score = 0.0;
                for (size_t i = 0; i < n; i += 2)
                    score += static_cast<double>(in[static_cast<size_t>(c) + i]) * in[static_cast<size_t>(natural) + i];
                if (score > bestScore) {
                    bestScore = score;
                    best = c;
                }
            }
        }
        for (size_t i = 0; i < n; ++i) {
            out[s + i] += win[i] * in[static_cast<size_t>(best) + i];
            norm[s + i] += win[i];
        }
        prev = best;
    }
    out.resize(outLen);
    for (size_t i = 0; i < outLen; ++i)
        if (norm[i] > 1e-3f) out[i] /= norm[i];
    return out;
}

// Resamples to `len` samples with a windowed-sinc low-pass, so shrinking
// (raising the pitch) does not alias.
std::vector<float> resampleTo(const std::vector<float>& in, size_t len) {
    std::vector<float> out(len, 0.0f);
    if (in.empty() || len == 0) return out;
    const double step = static_cast<double>(in.size()) / len;  // input samples per output sample
    const double cutoff = 0.45 / std::max(1.0, step);          // cycles per input sample
    const int half = static_cast<int>(std::ceil(8.0 * std::max(1.0, step)));
    for (size_t i = 0; i < len; ++i) {
        const double t = i * step;
        const long c = static_cast<long>(t);
        double acc = 0.0, wsum = 0.0;
        for (long k = c - half + 1; k <= c + half; ++k) {
            if (k < 0 || k >= static_cast<long>(in.size())) continue;
            const double d = t - k;
            const double sinc = d == 0.0 ? 2 * cutoff : std::sin(2 * kPi * cutoff * d) / (kPi * d);
            const double w = 0.5 + 0.5 * std::cos(kPi * d / half);
            acc += in[static_cast<size_t>(k)] * sinc * w;
            wsum += sinc * w;
        }
        out[i] = static_cast<float>(wsum != 0.0 ? acc / wsum : 0.0);
    }
    return out;
}

}  // namespace

std::vector<int16_t> shiftPitch(const std::vector<int16_t>& pcm, uint32_t sampleRate, double semitones) {
    if (std::fabs(semitones) < 0.01 || sampleRate == 0 || pcm.size() < sampleRate / 10) return pcm;
    const double ratio = std::pow(2.0, semitones / 12.0);
    std::vector<float> x(pcm.size());
    for (size_t i = 0; i < pcm.size(); ++i) x[i] = pcm[i] / 32768.0f;
    const std::vector<float> y = resampleTo(stretch(x, sampleRate, ratio), pcm.size());
    std::vector<int16_t> out(y.size());
    for (size_t i = 0; i < y.size(); ++i)
        out[i] = static_cast<int16_t>(std::lround(std::clamp(y[i], -1.0f, 32767.0f / 32768.0f) * 32768.0f));
    return out;
}

}  // namespace toy::brain
