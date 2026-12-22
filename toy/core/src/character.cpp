#include "toy/core/character.hpp"

#include <algorithm>
#include <cmath>

namespace toy::core {

namespace {
constexpr float kPi = 3.14159265f;

float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

// 0 -> 1 -> 0 over t in [a, b].
float pulse(float t, float a, float b) {
    if (t <= a || t >= b) return 0.0f;
    return 1.0f - std::fabs(2.0f * (t - a) / (b - a) - 1.0f);
}
}  // namespace

const char* toString(Bit b) {
    switch (b) {
        case Bit::None: return "none";
        case Bit::Giggle: return "giggle";
        case Bit::Yawn: return "yawn";
        case Bit::LookAround: return "look_around";
        case Bit::Wiggle: return "wiggle";
        case Bit::Sigh: return "sigh";
        case Bit::Startle: return "startle";
        case Bit::Dizzy: return "dizzy";
        case Bit::DoubleBlink: return "double_blink";
    }
    return "?";
}

bool parseBit(const std::string& s, Bit& out) {
    for (int i = 0; i < kBitCount; ++i) {
        const auto b = static_cast<Bit>(i);
        if (s == toString(b)) {
            out = b;
            return true;
        }
    }
    return false;
}

Character::Character(CharacterConfig cfg, uint32_t seed) : cfg_(cfg), rng_(seed ? seed : 1u) {}

uint32_t Character::rand() {
    // xorshift32: small, deterministic, the same on every board.
    rng_ ^= rng_ << 13;
    rng_ ^= rng_ >> 17;
    rng_ ^= rng_ << 5;
    return rng_;
}

uint32_t Character::duration(Bit b) {
    switch (b) {
        case Bit::None: return 0;
        case Bit::Giggle: return 1100;
        case Bit::Yawn: return 2400;
        case Bit::LookAround: return 2600;
        case Bit::Wiggle: return 1400;
        case Bit::Sigh: return 1800;
        case Bit::Startle: return 900;
        case Bit::Dizzy: return 2200;
        case Bit::DoubleBlink: return 600;
    }
    return 0;
}

uint32_t Character::blinkMs() const {
    if (!cfg_.lively) return 140;
    return 140 + static_cast<uint32_t>(160.0f * (1.0f - d_.energy));
}

void Character::interact(uint64_t now) {
    lastInteractionMs_ = now;
    d_.boredom = 0.0f;
}

void Character::play(Bit b, uint64_t now) {
    bit_ = b;
    bitStartMs_ = now;
    nextBitMs_ = 0;  // the next idle bit counts from the end of this one
}

void Character::squeezed(uint64_t now) {
    interact(now);
    if (!cfg_.lively) return;
    d_.excitement = clamp01(d_.excitement + 0.15f);
    if (bit_ != Bit::Giggle && bit_ != Bit::Dizzy) bit_ = Bit::None;  // attention to the child
}

Bit Character::tapped(uint64_t now) {
    interact(now);
    if (!cfg_.lively) return Bit::None;
    if (taps_ == 0 || now - lastTapMs_ > cfg_.tapWindowMs) taps_ = 0;
    ++taps_;
    lastTapMs_ = now;
    d_.joy = std::clamp(d_.joy + 0.12f, -1.0f, 1.0f);
    d_.excitement = clamp01(d_.excitement + 0.2f);
    d_.energy = clamp01(d_.energy - 0.003f);
    if (cfg_.tapsToDizzy && taps_ >= cfg_.tapsToDizzy) {
        taps_ = 0;
        play(Bit::Dizzy, now);
        return Bit::Dizzy;
    }
    play(Bit::Giggle, now);
    return Bit::Giggle;
}

void Character::shaken(uint64_t now) {
    interact(now);
    if (!cfg_.lively) return;
    d_.excitement = clamp01(d_.excitement + 0.3f);
    play(Bit::Dizzy, now);
}

void Character::pickedUp(uint64_t now) {
    interact(now);
    if (!cfg_.lively) return;
    d_.excitement = clamp01(d_.excitement + 0.25f);
    play(Bit::Startle, now);
}

void Character::replied(Mood m, uint64_t now) {
    interact(now);
    float joy = 0.0f, excite = 0.0f;
    switch (m) {
        case Mood::Happy: joy = 0.2f; break;
        case Mood::Excited: joy = 0.25f; excite = 0.35f; break;
        case Mood::Caring: joy = 0.1f; break;
        case Mood::Sad: joy = -0.3f; break;
        case Mood::Surprised: excite = 0.2f; break;
        case Mood::Curious: joy = 0.05f; break;
        case Mood::Sleepy:
        case Mood::Neutral: break;
    }
    d_.joy = std::clamp(d_.joy + joy, -1.0f, 1.0f);
    d_.excitement = clamp01(d_.excitement + excite);
}

void Character::turnDone(uint64_t now) {
    interact(now);
    d_.energy = clamp01(d_.energy - cfg_.energyPerTurn);
}

Bit Character::pickIdleBit() {
    // Weights from the drives; a fresh, content toy mostly blinks and glances.
    const float tired = clamp01((0.55f - d_.energy) / 0.55f);
    const float bored = d_.boredom;
    float w[kBitCount] = {};
    w[static_cast<int>(Bit::DoubleBlink)] = 2.0f;
    w[static_cast<int>(Bit::LookAround)] = 2.0f + 4.0f * bored;
    w[static_cast<int>(Bit::Wiggle)] = bored > 0.3f ? 3.0f * bored * d_.energy : 0.0f;
    w[static_cast<int>(Bit::Sigh)] = bored > 0.7f && d_.joy < 0.3f ? 2.0f * bored : 0.0f;
    w[static_cast<int>(Bit::Yawn)] = 8.0f * tired * tired;
    w[static_cast<int>(Bit::Giggle)] = d_.joy > 0.4f ? 1.5f * d_.joy : 0.0f;  // a happy toy giggles to itself
    float total = 0.0f;
    for (float x : w) total += x;
    float r = static_cast<float>(rand() % 10000) / 10000.0f * total;
    for (int i = 0; i < kBitCount; ++i) {
        if (r < w[i]) return static_cast<Bit>(i);
        r -= w[i];
    }
    return Bit::DoubleBlink;
}

void Character::update(uint64_t now, const Situation& s) {
    if (!started_) {
        started_ = true;
        lastMs_ = now;
        lastInteractionMs_ = now;
    }
    const float dt = static_cast<float>(std::min<uint64_t>(now - lastMs_, 1000));
    lastMs_ = now;
    s_ = s;
    if (!cfg_.lively) {
        bit_ = Bit::None;
        return;
    }

    // Drives.
    if (s.resting || s.dimmed) d_.energy += dt / (cfg_.restMinutes * 60000.0f);
    else d_.energy -= dt / (cfg_.awakeMinutes * 60000.0f);
    d_.energy = clamp01(d_.energy);
    d_.excitement *= std::exp(-dt / 8000.0f);
    d_.joy *= std::exp(-dt / 90000.0f);
    if (!s.idle || s.awaitingAnswer) lastInteractionMs_ = now;  // busy with the child
    if (s.dimmed || s.resting) {
        d_.boredom = 0.0f;  // dozing, not bored
    } else {
        const uint64_t alone = now - lastInteractionMs_;
        const float span = static_cast<float>(std::max<uint32_t>(1, cfg_.boredFullMs - cfg_.boredAfterMs));
        d_.boredom = alone <= cfg_.boredAfterMs ? 0.0f : clamp01(static_cast<float>(alone - cfg_.boredAfterMs) / span);
    }

    // Listening: notice silence.
    if (s.listening) {
        if (!wasListening_) listenSinceMs_ = lastHeardMs_ = now;
        if (s.hearLevel > 0.15f) lastHeardMs_ = now;
    }
    wasListening_ = s.listening;

    // Bits.
    if (bit_ != Bit::None && now - bitStartMs_ >= duration(bit_)) bit_ = Bit::None;
    const bool canIdle = s.idle && !s.dimmed && !s.resting && !s.replyMood;
    if (!canIdle) {
        nextBitMs_ = 0;
        return;
    }
    if (bit_ != Bit::None) return;
    if (nextBitMs_ == 0) {
        const uint32_t span = cfg_.bitMaxGapMs > cfg_.bitMinGapMs ? cfg_.bitMaxGapMs - cfg_.bitMinGapMs : 1;
        nextBitMs_ = now + cfg_.bitMinGapMs + rand() % span;
        return;
    }
    if (now < nextBitMs_) return;
    // Waiting for an answer: only a gentle blink, nothing that pulls attention away.
    play(s.awaitingAnswer ? Bit::DoubleBlink : pickIdleBit(), now);
}

CharacterLook Character::look(uint64_t now) const {
    CharacterLook l;
    if (!cfg_.lively) return l;

    // The idle mood from the situation and the drives, strongest first.
    if (s_.listening) {
        const uint64_t quiet = now - std::max(listenSinceMs_, lastHeardMs_);
        if (quiet >= cfg_.silentListenMs) {
            // Held but silent: a curious tilt, "go on?"
            l.mood = Mood::Curious;
            l.moodLevel = std::min(0.75f, 0.3f + static_cast<float>(quiet - cfg_.silentListenMs) / 2000.0f);
            l.hasLook = true;
            l.lookX = 0.15f;
            l.lookY = -0.05f;
        }
    } else if (s_.idle && s_.awaitingAnswer) {
        // Waits for the answer: looks at the child, expectant.
        l.mood = Mood::Curious;
        l.moodLevel = 0.45f;
        l.hasLook = true;
        l.lookX = 0.0f;
        l.lookY = -0.05f;
    } else if (s_.idle && !s_.dimmed && !s_.resting) {
        if (d_.energy < 0.35f) {
            l.mood = Mood::Sleepy;
            l.moodLevel = 0.15f + 0.7f * (0.35f - d_.energy) / 0.35f;
        } else if (d_.excitement > 0.5f) {
            l.mood = Mood::Excited;
            l.moodLevel = d_.excitement - 0.3f;
        } else if (d_.joy > 0.25f) {
            l.mood = Mood::Happy;
            l.moodLevel = 0.6f * d_.joy;
        } else if (d_.joy < -0.25f) {
            l.mood = Mood::Sad;
            l.moodLevel = -0.5f * d_.joy;
        } else if (d_.boredom > 0.6f) {
            l.mood = Mood::Curious;
            l.moodLevel = 0.3f;
        }
    }

    if (bit_ == Bit::None) return l;
    const float t = clamp01(static_cast<float>(now - bitStartMs_) / static_cast<float>(duration(bit_)));
    l.bit = bit_;
    l.bitPhase = t;
    switch (bit_) {
        case Bit::None: break;
        case Bit::Giggle:
            l.reaction = true;
            l.mood = Mood::Happy;
            l.moodLevel = 1.0f;
            l.hasLook = true;
            l.lookX = 0.1f * std::sin(t * 2.0f * kPi * 6.0f);
            l.lookY = -0.12f;
            break;
        case Bit::Yawn:
            if (t < 0.35f) {
                l.mood = Mood::Sleepy;
                l.moodLevel = t / 0.35f;
                l.blink = 0.35f * t / 0.35f;
            } else if (t < 0.78f) {
                l.mood = Mood::Sleepy;
                l.moodLevel = 1.0f;
                l.blink = 0.55f;
            } else {
                l.mood = Mood::Surprised;  // pops back awake
                l.moodLevel = 0.6f * (1.0f - t) / 0.22f;
            }
            l.hasLook = true;
            l.lookY = -0.25f;
            break;
        case Bit::LookAround:
            l.mood = Mood::Curious;
            l.moodLevel = std::max(l.moodLevel, 0.5f);
            l.hasLook = true;
            l.lookX = t < 0.3f ? -0.8f : (t < 0.65f ? 0.8f : 0.0f);
            l.lookY = -0.1f;
            break;
        case Bit::Wiggle:
            l.mood = Mood::Excited;
            l.moodLevel = 0.9f * std::sin(kPi * t);
            l.hasLook = true;
            l.lookY = -0.15f;
            break;
        case Bit::Sigh:
            l.mood = Mood::Sad;
            l.moodLevel = 0.45f * std::sin(kPi * t);
            l.hasLook = true;
            l.lookY = 0.4f * std::sin(kPi * t);
            break;
        case Bit::Startle:
            l.reaction = true;
            l.mood = Mood::Surprised;
            l.moodLevel = t < 0.5f ? 1.0f : 2.0f * (1.0f - t);
            break;
        case Bit::Dizzy: {
            l.reaction = true;
            l.mood = Mood::Surprised;
            l.moodLevel = 0.4f;
            const float a = t * 2.0f * kPi * 3.0f;
            const float r = 0.65f * std::sin(kPi * t);  // the circles grow, then settle
            l.hasLook = true;
            l.lookX = r * std::cos(a);
            l.lookY = 0.7f * r * std::sin(a);
            break;
        }
        case Bit::DoubleBlink:
            l.blink = std::max(pulse(t, 0.0f, 0.3f), pulse(t, 0.45f, 0.75f));
            break;
    }
    return l;
}

void synthGiggle(std::vector<int16_t>& out, uint32_t sampleRate, uint32_t seed, float pitch) {
    // Three or four "hee" syllables, each a falling voiced tone with a few
    // harmonics and a soft attack, each a little lower and quieter. Lengths,
    // gaps and pitch vary with the seed so no two giggles are the same.
    uint32_t r = seed ? seed : 1u;
    auto next = [&r]() {
        r ^= r << 13;
        r ^= r >> 17;
        r ^= r << 5;
        return static_cast<float>(r % 1000) / 1000.0f;
    };
    out.clear();
    const int syllables = 3 + static_cast<int>(next() * 2.0f);
    const float sr = static_cast<float>(sampleRate);
    float phase = 0.0f;
    for (int k = 0; k < syllables; ++k) {
        const float lenS = 0.085f + 0.03f * next();
        const float gapS = 0.05f + 0.03f * next();
        const float f0 = pitch * (560.0f - 40.0f * k + 60.0f * next());
        const float amp = 7000.0f * (1.0f - 0.12f * k);
        const size_t n = static_cast<size_t>(lenS * sr);
        for (size_t i = 0; i < n; ++i) {
            const float x = static_cast<float>(i) / static_cast<float>(n);
            const float f = f0 * (1.15f - 0.3f * x);  // each "hee" falls
            phase += 2.0f * kPi * f / sr;
            if (phase > 2.0f * kPi) phase -= 2.0f * kPi;
            const float env = std::min(1.0f, x * 8.0f) * (1.0f - x) * (1.0f - x);
            const float v = std::sin(phase) + 0.45f * std::sin(2.0f * phase) + 0.2f * std::sin(3.0f * phase);
            out.push_back(static_cast<int16_t>(std::clamp(amp * env * v / 1.4f, -32000.0f, 32000.0f)));
        }
        out.insert(out.end(), static_cast<size_t>(gapS * sr), 0);
    }
}

}  // namespace toy::core
