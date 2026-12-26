#include "toy/core/toy_core.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace toy::core {

const char* toString(Mode m) {
    switch (m) {
        case Mode::Idle: return "idle";
        case Mode::Listening: return "listening";
        case Mode::Thinking: return "thinking";
        case Mode::Speaking: return "speaking";
        case Mode::Resting: return "resting";
    }
    return "?";
}

namespace {
constexpr const char* kTurnsKey = "core.turns";
constexpr float kEarRest = 45.0f;
constexpr float kEarPerk = 120.0f;
constexpr uint32_t kMutedFlashMs = 1200;
}  // namespace

ToyCore::ToyCore(hal::Board& board, CoreConfig config, BrainLink* brain)
    : b_(board), cfg_(config), brain_(brain), character_(config.character), detector_(16000, config.voice), ear_(16000) {
    status_.face = cfg_.face;
    eye_.setScale(cfg_.eyeRenderScale);
}

FaceRenderer& ToyCore::face() {
    if (cfg_.face == FaceStyle::Classic) return classic_;
    if (cfg_.face == FaceStyle::Eye) return eye_;
    return plush_;
}

void ToyCore::showPanel(FacePanel p, uint32_t forMs) {
    if (p == FacePanel::Info) pageSet_ = false;
    panel_ = p;
    panelUntilMs_ = (p == FacePanel::Face || forMs == 0) ? 0 : b_.clock.nowMs() + forMs;
    status_.panel = p;
}

void ToyCore::showPage(const std::string& title, std::vector<std::string> lines, uint32_t forMs) {
    showPanel(FacePanel::Info, forMs);
    pageSet_ = true;
    pageTitle_ = title;
    pageLines_ = std::move(lines);
}

void ToyCore::showText(const std::string& utf8, uint32_t forMs) {
    panelText_ = utf8;
    showPanel(FacePanel::Text, forMs);
}

void ToyCore::showMood(Mood m, uint32_t forMs) {
    mood_ = m;
    status_.mood = m;
    moodUntilMs_ = b_.clock.nowMs() + forMs;
}

uint32_t ToyCore::msToSamples(uint32_t ms) const {
    return static_cast<uint32_t>(static_cast<uint64_t>(ms) * sampleRate_ / 1000);
}

void ToyCore::begin() {
    const uint64_t now = b_.clock.nowMs();
    sampleRate_ = b_.mic.format().sampleRate;
    detector_ = VoiceDetector(sampleRate_, cfg_.voice);
    ear_ = DuplexEar(sampleRate_);
    std::vector<uint8_t> raw;
    if (b_.storage.get(kTurnsKey, raw) && raw.size() == 4) {
        status_.turns = raw[0] | (raw[1] << 8) | (raw[2] << 16) | (static_cast<uint32_t>(raw[3]) << 24);
    }
    b_.speaker.setVolume(cfg_.volumePercent);
    b_.eyes.setBrightness(100);
    setMotor(kEarRest);
    lastActivityMs_ = now;
    nextBlinkMs_ = now + 2500;
    begun_ = true;
    if (brain_) {
        // P01 hello: the brain may open the conversation.
        brain_->begin();
        status_.mode = Mode::Thinking;
        thinkingSinceMs_ = now;
    }
    drawEyes(now);
}

void ToyCore::beginAgain() {
    if (!begun_ || !brain_) return;  // begin() is still to come
    const uint64_t now = b_.clock.nowMs();
    wake(now);
    silenceAll();
    brain_->stopped();
    status_.awaitingAnswer = false;
    status_.hasAccent = false;  // the other child's colour
    brain_->begin();
    if (status_.mode == Mode::Resting) return;
    status_.mode = Mode::Thinking;
    thinkingSinceMs_ = now;
}

void ToyCore::tick() {
    if (!begun_) begin();
    const uint64_t now = b_.clock.nowMs();

    hal::InputEvent ev{};
    while (b_.inputs.poll(ev)) handleInput(ev, now);

    updatePower(now);
    if (brain_) pumpBrain(now);
    if (status_.mode == Mode::Listening) pumpMic(now);
    if (status_.mode == Mode::Speaking && tg_.on) pumpTogether(now);
    if (status_.mode == Mode::Speaking && over_.on) pumpEar(now);
    if (status_.mode == Mode::Speaking) pumpSpeaker(now);

    // A very tired toy dozes off sooner.
    const uint32_t dimAfter = character_.sleepy() ? cfg_.dimAfterMs / 2 : cfg_.dimAfterMs;
    if (status_.mode == Mode::Idle && !status_.dimmed && now - lastActivityMs_ >= dimAfter) {
        status_.dimmed = true;
        b_.eyes.setBrightness(cfg_.dimPercent);
    }

    status_.lineCut = held_.on;
    updateEar(now);
    const bool slow = calm_ && cfg_.calmFrameIntervalMs && status_.mode == Mode::Idle && !status_.awaitingAnswer &&
                      status_.scene.kind != SceneKind::Number && status_.scene.kind != SceneKind::Celebrate &&  // these move
                      now < nextBlinkMs_;
    if (now - lastFrameMs_ >= (slow ? cfg_.calmFrameIntervalMs : cfg_.frameIntervalMs)) drawEyes(now);
}

void ToyCore::wake(uint64_t now) {
    lastActivityMs_ = now;
    if (status_.dimmed && status_.mode != Mode::Resting) {
        status_.dimmed = false;
        b_.eyes.setBrightness(100);
    }
}

void ToyCore::handleInput(const hal::InputEvent& ev, uint64_t now) {
    wake(now);
    switch (ev.kind) {
        case hal::InputKind::StopPressed:
            silenceAll();
            if (brain_) brain_->stopped();
            status_.awaitingAnswer = false;
            b_.motor.disable();
            status_.motorEnabled = false;
            status_.mode = status_.mode == Mode::Resting ? Mode::Resting : Mode::Idle;
            break;
        case hal::InputKind::MuteOn:
            status_.muted = true;
            if (tg_.on && tg_.listening) {
                // Mic off: the toy sings on at full voice, hearing nothing.
                b_.mic.stop();
                tg_.listening = status_.togetherListening = false;
                tg_.target = 1.0f;
                tg_.phase = Together::Phase::Lead;
            }
            if (over_.on && status_.mode == Mode::Speaking) closeEar();  // it talks on, deaf
            held_ = Held{};
            if (status_.mode == Mode::Listening) {
                // Drop what was captured: the child asked for the mic off.
                closeEar();
                b_.mic.stop();
                capture_.clear();
                status_.capturedSamples = 0;
                status_.mode = Mode::Idle;
                handsFree_ = status_.handsFree = false;
            }
            break;
        case hal::InputKind::MuteOff: status_.muted = false; break;
        case hal::InputKind::ShutterClosed: status_.shutterClosed = true; break;
        case hal::InputKind::ShutterOpen: status_.shutterClosed = false; break;
        case hal::InputKind::SqueezeDown:
            longPress_ = false;
            character_.squeezed(now);
            if (status_.mode == Mode::Resting) break;
            if (status_.muted) {
                mutedFlashUntilMs_ = now + kMutedFlashMs;
                if (status_.mode == Mode::Speaking) {
                    silenceAll();
                    status_.mode = Mode::Idle;
                }
                break;
            }
            if (status_.mode == Mode::Speaking) silenceAll();  // a squeeze interrupts the toy
            status_.awaitingAnswer = false;
            if (handsFree_ && status_.mode == Mode::Listening) {
                // Already listening without a squeeze: keep what was heard, the
                // release ends the turn as usual.
                handsFree_ = status_.handsFree = false;
                over_.interrupted = false;  // meant for the toy, whatever it was saying
                held_ = Held{};
                break;
            }
            startListening(now);
            break;
        case hal::InputKind::SqueezeUp:
            if (status_.mode == Mode::Listening) finishListening(now);
            break;
        case hal::InputKind::Tap:
            // The front sends squeeze down/up first; that short squeeze is ignored
            // (minCaptureMs), so the toy is idle again here unless it was busy.
            ++status_.taps;
            if (status_.mode == Mode::Resting) break;
            if (status_.mode == Mode::Listening && (!handsFree_ || detector_.started())) break;
            if (character_.tapped(now) == Bit::Giggle && status_.mode == Mode::Idle && cfg_.giggleSound) giggle(now);
            break;
        case hal::InputKind::LongPress:
            // Held without talking: a grown-up asking for the status page. While
            // listening, decide at release (the child may be talking).
            longPress_ = true;
            if (status_.mode != Mode::Listening) showPanel(FacePanel::Info, cfg_.statusPageMs);
            break;
        case hal::InputKind::Shake:
            if (status_.mode != Mode::Resting) character_.shaken(now);
            break;
        case hal::InputKind::PickedUp:
            if (status_.mode != Mode::Resting) character_.pickedUp(now);
            break;
    }
}

void ToyCore::startListening(uint64_t now) {
    closeEar();
    held_ = Held{};
    capture_.clear();
    capture_.reserve(msToSamples(cfg_.maxCaptureMs));
    status_.capturedSamples = 0;
    if (!b_.mic.start()) {
        status_.mode = Mode::Idle;
        return;
    }
    status_.mode = Mode::Listening;
    hearLevel_ = 0.0f;
    capturePeak_ = 0.0f;
    detector_.reset();
    showPanel(FacePanel::Face);  // the child wants the eye, not a panel
    (void)now;
}

void ToyCore::pumpMic(uint64_t now) {
    if (collectMic()) {
        finishListening(now);
        return;
    }
    if (!handsFree_) return;
    // Until the child starts, only the last moment is kept.
    if (!detector_.started() && capture_.size() > msToSamples(cfg_.prerollMs)) {
        capture_.erase(capture_.begin(), capture_.end() - static_cast<std::ptrdiff_t>(msToSamples(cfg_.prerollMs)));
        status_.capturedSamples = static_cast<uint32_t>(capture_.size());
    }
    // Hands-free: the child's voice starts and ends the turn, not a squeeze.
    if (!detector_.started()) {
        if (now - handsFreeSinceMs_ >= handsFreeStartMs_) endHandsFreeSilent(now);
    } else if (detector_.quietMs() >= (endQuietMs_ ? endQuietMs_ : cfg_.handsFreeEndQuietMs)) {
        finishListening(now);
    }
}

void ToyCore::startHandsFree(uint64_t now) {
    startListening(now);
    if (status_.mode != Mode::Listening) return;
    handsFree_ = status_.handsFree = true;
    handsFreeSinceMs_ = now;
    ++status_.handsFreeWindows;
}

void ToyCore::endHandsFreeSilent(uint64_t now) {
    closeEar();
    b_.mic.stop();
    capture_.clear();
    status_.capturedSamples = 0;
    handsFree_ = status_.handsFree = false;
    status_.heard = VoiceKind::Silent;
    status_.awaitingAnswer = false;
    ++status_.handsFreeSilent;
    lastActivityMs_ = now;
    if (!brain_ || idleWindow_) {
        status_.mode = Mode::Idle;
        return;
    }
    // Nobody sang: say so now, not after the long answer wait.
    brain_->noAnswer();
    status_.mode = Mode::Thinking;
    thinkingSinceMs_ = now;
}

bool ToyCore::collectMic() {
    const size_t limit = msToSamples(cfg_.maxCaptureMs);
    if (over_.on) {
        hearOver();
        return capture_.size() >= limit;
    }
    int16_t chunk[512];
    while (capture_.size() < limit) {
        const size_t want = std::min(sizeof(chunk) / sizeof(chunk[0]), limit - capture_.size());
        const size_t got = b_.mic.read(chunk, want);
        if (got == 0) break;
        int peak = 0;
        for (size_t i = 0; i < got; ++i) peak = std::max(peak, std::abs(static_cast<int>(chunk[i])));
        const float lvl = std::min(1.0f, peak / 9000.0f);
        hearLevel_ = lvl > hearLevel_ ? lvl : hearLevel_ * 0.8f + lvl * 0.2f;
        capturePeak_ = std::max(capturePeak_, lvl);
        detector_.feed(chunk, got);
        capture_.insert(capture_.end(), chunk, chunk + got);
    }
    status_.capturedSamples = static_cast<uint32_t>(capture_.size());
    return capture_.size() >= limit;
}

void ToyCore::finishListening(uint64_t now) {
    collectMic();  // collect the tail
    b_.mic.stop();
    status_.capturedSamples = static_cast<uint32_t>(capture_.size());
    TurnInfo info;
    info.handsFree = handsFree_;
    info.sang = detector_.kind() == VoiceKind::Sang;
    info.voiceMs = detector_.heardMs();
    info.interrupted = over_.interrupted;
    info.questionHeard = over_.questionHeard;
    closeEar();
    status_.heard = detector_.kind();
    if (handsFree_) status_.awaitingAnswer = false;  // this is the answer
    handsFree_ = status_.handsFree = false;
    if (capture_.size() < msToSamples(cfg_.minCaptureMs)) {
        capture_.clear();
        status_.mode = Mode::Idle;
        return;
    }
    if (longPress_ && capturePeak_ < cfg_.quietLevel) {
        // A long, silent hold is the status-page gesture, not a turn.
        capture_.clear();
        status_.mode = Mode::Idle;
        showPanel(FacePanel::Info, cfg_.statusPageMs);
        return;
    }
    character_.turnDone(now);
    ++status_.turns;
    const uint32_t t = status_.turns;
    b_.storage.put(kTurnsKey, {static_cast<uint8_t>(t), static_cast<uint8_t>(t >> 8), static_cast<uint8_t>(t >> 16),
                               static_cast<uint8_t>(t >> 24)});
    if (brain_) {
        // P01 turn.begin / PCM frames / turn.end.
        judging_ = info.interrupted;
        brain_->turn(capture_, sampleRate_, info);
        capture_.clear();
        status_.mode = Mode::Thinking;
        thinkingSinceMs_ = now;
        return;
    }
    // No brain: parrot the turn back so the audio path can be heard.
    playback_ = capture_;
    startSpeaking(now);
}

void ToyCore::pumpBrain(uint64_t now) {
    BrainReply reply;
    if (brain_->poll(reply)) {
        applyReply(reply, now);
        return;
    }
    if (status_.mode == Mode::Thinking && now - thinkingSinceMs_ >= cfg_.thinkingTimeoutMs) {
        status_.mode = Mode::Idle;  // the brain went quiet; stay usable
        lastActivityMs_ = now;
    }
    if (status_.mode == Mode::Idle && status_.awaitingAnswer && now >= answerDeadlineMs_) {
        status_.awaitingAnswer = false;
        brain_->noAnswer();
        status_.mode = Mode::Thinking;
        thinkingSinceMs_ = now;
    }
}

void ToyCore::applyReply(BrainReply& reply, uint64_t now) {
    if (judging_) {
        judging_ = false;
        extraDb_ = std::clamp(extraDb_ + (reply.falseAlarm ? cfg_.falseAlarmDb : -cfg_.falseAlarmDb), 0.0f, cfg_.falseAlarmMaxDb);
    }
    if (reply.talk == Talk::GoOn) {
        if (status_.mode == Mode::Thinking) goOn(now);
        return;
    }
    if (reply.talk == Talk::StopNow) {
        if (status_.mode != Mode::Speaking || !over_.on) return;
        holdLine();
        closeEar();
        ++status_.interruptions;
        status_.mode = Mode::Thinking;
        thinkingSinceMs_ = now;
        return;
    }
    ++status_.replies;
    status_.scene = reply.scene;
    status_.caption = reply.caption;
    if (reply.hasAccent) {
        hasAccent_ = true;
        accent_ = rgb565From(reply.accentRgb);
        accentRgb_ = reply.accentRgb;
        status_.hasAccent = true;
        status_.accentRgb = reply.accentRgb;
    }
    mood_ = reply.mood;
    status_.mood = reply.mood;
    character_.replied(reply.mood, now);
    status_.giggling = false;
    moodUntilMs_ = now + cfg_.moodLingerMs;  // extended again when the speech ends
    wake(now);
    if (status_.mode == Mode::Listening && handsFree_ && !detector_.started()) {
        // The window after a line had just opened when the answer to a word
        // said over that line came: say it.
        closeEar();
        b_.mic.stop();
        capture_.clear();
        handsFree_ = status_.handsFree = false;
        status_.mode = Mode::Thinking;
    }
    // The child is talking or the toy is resting: show the scene, skip the speech.
    if (status_.mode == Mode::Listening || status_.mode == Mode::Resting) return;
    if (status_.mode == Mode::Speaking) silenceAll();
    held_ = Held{};
    status_.awaitingAnswer = reply.expectAnswer;
    handsFreeNext_ = reply.expectAnswer && reply.handsFree && cfg_.handsFree;
    handsFreeStartMs_ = reply.handsFreeStartMs ? reply.handsFreeStartMs : cfg_.handsFreeStartMs;
    answerWaitMs_ = reply.answerTimeoutMs ? reply.answerTimeoutMs : cfg_.answerTimeoutMs;
    answerDeadlineMs_ = now + answerWaitMs_;
    playback_ = std::move(reply.pcm);
    endQuietMs_ = reply.endQuietMs;
    listenAfterMs_ = reply.expectAnswer || !cfg_.handsFree ? 0 : reply.listenAfterMs;
    phrases_ = std::move(reply.phrases);
    duplexLine_ = reply.duplex && cfg_.duplex && reply.vocal.empty() && !playback_.empty() && !status_.muted;
    if (!reply.vocal.empty()) startTogether(reply, now);
    song_ = std::move(reply.song);
    startSpeaking(now);
}

// ------------------------------------------------ singing together (ADR 0009)
void ToyCore::startTogether(BrainReply& reply, uint64_t now) {
    std::vector<int16_t>& vocal = reply.vocal;
    vocal.resize(playback_.size(), 0);
    if (!cfg_.together || status_.muted) {
        // Sing at full voice, not listening.
        for (size_t i = 0; i < playback_.size(); ++i)
            playback_[i] = static_cast<int16_t>(std::clamp(playback_[i] + static_cast<int>(vocal[i]), -32768, 32767));
        return;
    }
    tg_ = Together{};
    tg_.on = true;
    tg_.main = playback_;
    tg_.vocal = std::move(vocal);
    tg_.sung = std::move(reply.sung);
    tg_.beatMs = std::max<uint32_t>(200, reply.beatMs);
    tg_.startedMs = tg_.lastVoiceMs = tg_.lastTickMs = now;
    tg_.listening = b_.mic.start();
    detector_.reset();
    detector_.setEchoFloorDb(1000.0f);  // nothing counts as the child while the echo is measured
    status_.together = true;
    status_.togetherListening = tg_.listening;
    status_.voiceGain = 1.0f;
    status_.childSinging = false;
}

// Loudest 20 ms of what was played around the sample being heard now: the
// echo can arrive late by an unknown delay, so take the worst case.
float ToyCore::playedDb(size_t heardPos) const {
    const size_t frame = std::max<size_t>(1, msToSamples(20));
    const size_t back = msToSamples(300);
    const size_t from = heardPos > back ? heardPos - back : 0;
    const size_t to = std::min(playPos_, heardPos + msToSamples(40));
    double best = 0.0;
    for (size_t f = from; f + frame <= to; f += frame) {
        double e = 0.0;
        for (size_t i = f; i < f + frame; ++i) e += static_cast<double>(playback_[i]) * playback_[i];
        best = std::max(best, e / static_cast<double>(frame));
    }
    return 10.0f * static_cast<float>(std::log10(best / (32768.0 * 32768.0) + 1e-12));
}

void ToyCore::pumpTogether(uint64_t now) {
    const uint32_t dt = static_cast<uint32_t>(now - tg_.lastTickMs);
    tg_.lastTickMs = now;
    const size_t heardPos = playPos_ > b_.speaker.pending() ? playPos_ - b_.speaker.pending() : 0;
    while (tg_.span < tg_.sung.size() && tg_.sung[tg_.span].end <= heardPos) ++tg_.span;
    const bool inNote = tg_.span < tg_.sung.size() && tg_.sung[tg_.span].start <= heardPos;
    if (!tg_.listening) return;

    // What the mic heard since the last tick.
    const size_t frame = std::max<size_t>(1, msToSamples(20));
    const size_t firstNote = tg_.sung.empty() ? playback_.size() : tg_.sung.front().start;
    int16_t chunk[512];
    size_t got;
    while ((got = b_.mic.read(chunk, sizeof(chunk) / sizeof(chunk[0]))) > 0) {
        tg_.micSamples += got;
        int peak = 0;
        for (size_t i = 0; i < got; ++i) {
            peak = std::max(peak, std::abs(static_cast<int>(chunk[i])));
            tg_.frameEnergy += static_cast<double>(chunk[i]) * chunk[i];
            if (++tg_.frameFill < frame) continue;
            const float micDb = 10.0f * static_cast<float>(std::log10(
                                            tg_.frameEnergy / (static_cast<double>(frame) * 32768.0 * 32768.0) + 1e-12));
            tg_.frameEnergy = 0.0;
            tg_.frameFill = 0;
            const float ref = playedDb(heardPos);
            if (tg_.measuring && ref > -40.0f) tg_.echoDiffs.push_back(micDb - ref);
        }
        hearLevel_ = std::min(1.0f, peak / 9000.0f);
        if (!tg_.measuring) {
            detector_.setEchoFloorDb(playedDb(heardPos) + tg_.echoDb + cfg_.echoMarginDb);
            detector_.feed(chunk, got);
        }
    }
    // The backend cannot hear while it plays: sing alone.
    if (tg_.micSamples == 0 && now - tg_.startedMs >= cfg_.noMicMs) {
        b_.mic.stop();
        tg_.listening = status_.togetherListening = false;
        tg_.target = 1.0f;
        return;
    }
    if (tg_.measuring) {
        const size_t enough = std::max<size_t>(5, cfg_.echoCheckMs / 20);
        if (tg_.echoDiffs.size() >= enough || heardPos >= firstNote) {
            // A high percentile: better to miss a quiet child than to duck for the toy's own echo.
            if (tg_.echoDiffs.size() >= 5) {
                std::sort(tg_.echoDiffs.begin(), tg_.echoDiffs.end());
                tg_.echoDb = tg_.echoDiffs[tg_.echoDiffs.size() * 4 / 5];
                tg_.report.echoMeasured = true;
            } else {
                tg_.echoDb = 0.0f;  // nothing to measure with: assume the mic hears the toy fully
            }
            tg_.measuring = false;
            status_.echoMeasured = tg_.report.echoMeasured;
            status_.echoDb = tg_.echoDb;
            detector_.reset();
            detector_.setEchoFloorDb(playedDb(heardPos) + tg_.echoDb + cfg_.echoMarginDb);
            tg_.lastVoiceMs = now;
        }
        return;
    }

    // Is the child singing now? A run of voice starts it; 300 ms without ends it.
    if (detector_.runMs() >= 100) tg_.childOn = true;
    if (tg_.childOn && detector_.quietMs() >= 300) tg_.childOn = false;
    if (tg_.childOn) {
        tg_.lastVoiceMs = now;
        tg_.report.childSangMs += dt;
    }
    status_.childSinging = tg_.childOn;

    using P = Together::Phase;
    const uint32_t joinQuiet = std::max<uint32_t>(400, tg_.beatMs);
    switch (tg_.phase) {
        case P::Lead:
            if (tg_.childOn) {
                tg_.phase = P::Ducked;
                tg_.target = cfg_.duckGain;
                ++tg_.report.ducks;
            }
            break;
        case P::Ducked:
            // The child stopped where the song goes on: come back in, softly.
            if (!tg_.childOn && inNote && now - tg_.lastVoiceMs >= joinQuiet) {
                tg_.phase = P::Soft;
                tg_.target = cfg_.softGain;
                tg_.softSinceMs = now;
                ++tg_.report.joins;
            }
            break;
        case P::Soft:
            if (tg_.childOn) {
                tg_.phase = P::Ducked;
                tg_.target = cfg_.duckGain;
            } else if (now - tg_.softSinceMs >= 2u * tg_.beatMs) {
                tg_.phase = P::Lead;
                tg_.target = 1.0f;
            }
            break;
    }
}

void ToyCore::endTogether(bool finished) {
    if (!tg_.on) return;
    if (tg_.listening) b_.mic.stop();
    TogetherReport report = tg_.report;
    report.listened = tg_.listening;
    report.echoDb = tg_.echoDb;
    report.finished = finished;
    tg_ = Together{};
    status_.together = status_.togetherListening = status_.childSinging = false;
    status_.voiceGain = 1.0f;
    status_.lastTogether = report;
    ++status_.togetherSongs;
    if (brain_) brain_->together(report);
}

// --------------------------------------- listening while it talks (ADR 0011)
size_t ToyCore::heardPos() const {
    const size_t pending = b_.speaker.pending();
    return playPos_ > pending ? playPos_ - pending : 0;
}

bool ToyCore::questionHeardAt(size_t pos) const {
    if (phrases_.empty()) return true;
    const PhraseSpan& last = phrases_.back();
    return pos >= last.start + (last.end - last.start) * 2 / 5;
}

void ToyCore::openEar() {
    over_ = Ear{};
    capture_.clear();
    if (!b_.mic.start()) return;
    over_.on = status_.duplex = true;
    over_.openedMs = b_.clock.nowMs();
    ear_.begin();
    detector_.reset();
}

void ToyCore::closeEar() {
    if (!over_.on) return;
    b_.mic.stop();
    over_ = Ear{};
    status_.duplex = status_.childOver = false;
}

bool ToyCore::hearOver() {
    int16_t chunk[512];
    size_t got;
    while ((got = b_.mic.read(chunk, sizeof(chunk) / sizeof(chunk[0]))) > 0) {
        over_.micSamples += got;
        ear_.heard(chunk, got);
    }
    int16_t clean[DuplexEar::kBlock];
    float floorDb = 0.0f;
    bool any = false;
    while (ear_.next(clean, floorDb)) {
        any = true;
        detector_.setEchoFloorDb(floorDb + cfg_.overMarginDb + extraDb_);
        detector_.feed(clean, DuplexEar::kBlock);
        capture_.insert(capture_.end(), clean, clean + DuplexEar::kBlock);
        if (status_.mode == Mode::Listening) {
            int peak = 0;
            for (int16_t v : clean) peak = std::max(peak, std::abs(static_cast<int>(v)));
            const float lvl = std::min(1.0f, static_cast<float>(peak) / 9000.0f);
            hearLevel_ = lvl > hearLevel_ ? lvl : hearLevel_ * 0.8f + lvl * 0.2f;
            capturePeak_ = std::max(capturePeak_, lvl);
        }
    }
    status_.capturedSamples = static_cast<uint32_t>(capture_.size());
    status_.echoRemovedDb = ear_.removedDb();
    status_.echoLeftDb = ear_.leftDb();
    status_.echoDelayMs = ear_.delaySamples() * 1000 / static_cast<int>(sampleRate_);
    return any;
}

void ToyCore::pumpEar(uint64_t now) {
    hearOver();
    if (over_.micSamples == 0 && now - over_.openedMs >= cfg_.noMicMs) {
        closeEar();  // the backend cannot hear while it plays
        over_.gain = over_.target = 1.0f;
        return;
    }
    if (!over_.childOn) {
        // Nobody yet: keep only the moment before.
        const size_t keep = msToSamples(cfg_.prerollMs);
        if (capture_.size() > keep) capture_.erase(capture_.begin(), capture_.end() - static_cast<std::ptrdiff_t>(keep));
        if (detector_.runMs() >= cfg_.noticeMs) {
            over_.childOn = true;
            over_.target = cfg_.overGain;  // as people do: lower the voice first
        } else if (detector_.heardMs() > 0 && detector_.quietMs() >= cfg_.shortWordQuietMs) {
            detector_.restart();  // a click, a squeak
        }
    } else {
        const size_t pos = heardPos();
        const bool inPhrase = phrases_.empty() || std::any_of(phrases_.begin(), phrases_.end(), [pos](const PhraseSpan& p) {
                                  return pos >= p.start && pos < p.end;
                              });
        if (detector_.heardMs() >= (inPhrase ? cfg_.interruptMs : cfg_.interruptPauseMs)) {
            interrupt(now);
            return;
        }
        if (detector_.quietMs() >= cfg_.shortWordQuietMs) {
            // A short word over the talk: "да", "ого", "стоп". The brain knows
            // which; the toy talks on until it says so.
            TurnInfo info;
            info.voiceMs = detector_.heardMs();
            info.overheard = true;
            info.questionHeard = questionHeardAt(pos);
            over_.childOn = false;
            over_.target = 1.0f;
            ++status_.shortWords;
            detector_.restart();
            judging_ = true;
            if (brain_) brain_->turn(capture_, sampleRate_, info);
            capture_.clear();
        }
    }
    ear_.setChildTalking(over_.childOn);
    status_.childOver = over_.childOn;
}

void ToyCore::holdLine() {
    const size_t pos = heardPos();
    held_ = Held{};
    held_.on = true;
    held_.awaiting = status_.awaitingAnswer;
    held_.handsFreeNext = handsFreeNext_;
    // Go on from the phrase that was cut, or from the next one after a pause.
    for (const PhraseSpan& p : phrases_)
        if (pos < p.end) {
            held_.from = p.start;
            break;
        }
    over_.questionHeard = questionHeardAt(pos);
    const size_t unheard = b_.speaker.pending();
    b_.speaker.stop();
    if (over_.on) ear_.unplayed(unheard);
    held_.pcm = std::move(playback_);
    held_.phrases = std::move(phrases_);
    playback_.clear();
    phrases_.clear();
    playPos_ = 0;
    speechLevel_ = speechHiss_ = 0.0f;
}

void ToyCore::interrupt(uint64_t now) {
    holdLine();
    ++status_.interruptions;
    over_.interrupted = true;
    over_.childOn = status_.childOver = false;
    // The same capture goes on: the first word is already in it.
    status_.mode = Mode::Listening;
    handsFree_ = status_.handsFree = true;
    handsFreeSinceMs_ = now;
    handsFreeStartMs_ = std::max<uint32_t>(cfg_.handsFreeStartMs, 2000);
    idleWindow_ = false;
    hearLevel_ = capturePeak_ = 0.0f;
    longPress_ = false;
}

void ToyCore::goOn(uint64_t now) {
    lastActivityMs_ = now;
    if (!held_.on) {
        status_.mode = Mode::Idle;
        return;
    }
    Held line = std::move(held_);
    held_ = Held{};
    ++status_.wentOn;
    const auto from = static_cast<std::ptrdiff_t>(std::min(line.from, line.pcm.size()));
    playback_.assign(line.pcm.begin() + from, line.pcm.end());
    phrases_.clear();
    for (const PhraseSpan& p : line.phrases)
        if (p.start >= line.from)
            phrases_.push_back({p.start - static_cast<uint32_t>(line.from), p.end - static_cast<uint32_t>(line.from)});
    status_.awaitingAnswer = line.awaiting;
    handsFreeNext_ = line.handsFreeNext;
    duplexLine_ = !status_.muted;
    startSpeaking(now);
}

void ToyCore::giggle(uint64_t now) {
    duplexLine_ = false;
    phrases_.clear();
    song_.clear();
    synthGiggle(playback_, sampleRate_, 0x9E3779B9u * ++giggleN_, 1.0f + 0.07f * (character_.tapsInSeries() - 1));
    status_.giggling = true;
    const bool waiting = status_.awaitingAnswer;
    const uint64_t deadline = answerDeadlineMs_;
    startSpeaking(now);
    // A giggle is not a reply: a question still waits for its answer.
    status_.awaitingAnswer = waiting;
    answerDeadlineMs_ = deadline;
}

void ToyCore::startSpeaking(uint64_t now) {
    playPos_ = 0;
    speechLevel_ = 0.0f;
    if (!b_.speaker.start()) {
        status_.mode = Mode::Idle;
        return;
    }
    status_.mode = Mode::Speaking;
    if (duplexLine_) openEar();
    pumpSpeaker(now);
}

void ToyCore::pumpSpeaker(uint64_t now) {
    if (tg_.on) {
        // A song sung together: mix the toy's voice in with its gain just
        // before it is queued, and keep the queue short so a change is heard soon.
        const size_t ahead = std::max<size_t>(1, msToSamples(cfg_.aheadMs));
        const float step = 1.0f / std::max<float>(1.0f, static_cast<float>(msToSamples(cfg_.voiceRampMs)));
        while (playPos_ < playback_.size() && b_.speaker.pending() < ahead) {
            const size_t n = std::min({ahead - b_.speaker.pending(), playback_.size() - playPos_, static_cast<size_t>(320)});
            for (size_t k = playPos_; k < playPos_ + n; ++k) {
                if (tg_.gain < tg_.target) tg_.gain = std::min(tg_.target, tg_.gain + step);
                else if (tg_.gain > tg_.target) tg_.gain = std::max(tg_.target, tg_.gain - step);
                const float v = tg_.main[k] + tg_.vocal[k] * tg_.gain;
                playback_[k] = static_cast<int16_t>(std::clamp(v, -32768.0f, 32767.0f));
            }
            const size_t accepted = b_.speaker.write(playback_.data() + playPos_, n);
            playPos_ += accepted;
            if (accepted < n) break;
        }
        status_.voiceGain = tg_.gain;
    } else if (over_.on) {
        // Listening while it talks: a short queue, so that a lower voice or a
        // stop is heard at once, and the ear is told exactly what was played.
        const size_t ahead = std::max<size_t>(1, msToSamples(cfg_.talkAheadMs));
        const float step = 1.0f / std::max<float>(1.0f, static_cast<float>(msToSamples(cfg_.voiceRampMs)));
        int16_t buf[320];
        while (playPos_ < playback_.size() && b_.speaker.pending() < ahead) {
            const size_t n = std::min({ahead - b_.speaker.pending(), playback_.size() - playPos_, sizeof(buf) / sizeof(buf[0])});
            float g = over_.gain;
            for (size_t k = 0; k < n; ++k) {
                if (g < over_.target) g = std::min(over_.target, g + step);
                else if (g > over_.target) g = std::max(over_.target, g - step);
                buf[k] = static_cast<int16_t>(static_cast<float>(playback_[playPos_ + k]) * g);
            }
            const size_t accepted = b_.speaker.write(buf, n);
            over_.gain = g;
            ear_.played(buf, accepted);
            playPos_ += accepted;
            if (accepted < n) break;
        }
    } else if (playPos_ < playback_.size()) {
        const size_t accepted = b_.speaker.write(playback_.data() + playPos_, playback_.size() - playPos_);
        playPos_ += accepted;
    }
    // Loudness of what is being heard now, for the talking eyes.
    const size_t heardPos = playPos_ > b_.speaker.pending() ? playPos_ - b_.speaker.pending() : 0;
    const size_t win = std::min<size_t>(sampleRate_ / 50, playback_.size());
    if (win > 0 && heardPos < playback_.size()) {
        const size_t start = heardPos >= win ? heardPos - win : 0;
        int32_t peak = 0;
        int crossings = 0;
        for (size_t i = start; i < heardPos; ++i) {
            peak = std::max<int32_t>(peak, std::abs(playback_[i]));
            if (i > start && ((playback_[i] >= 0) != (playback_[i - 1] >= 0))) ++crossings;
        }
        speechLevel_ = std::min(1.0f, peak / 9000.0f);
        // Zero-crossing rate as a cheap brightness cue: "ee"/"s" are wide, "o"/"u" round,
        // and a very high rate with little loudness is a hiss ("s", "ш", "f"): teeth.
        if (heardPos > start) {
            const float zcr = static_cast<float>(crossings) * sampleRate_ / (2.0f * (heardPos - start));  // ~Hz
            speechBrightness_ = std::clamp((zcr - 150.0f) / 1200.0f, 0.0f, 1.0f);
            speechHiss_ = std::clamp((zcr - 1800.0f) / 1500.0f, 0.0f, 1.0f) * (1.0f - 0.5f * speechLevel_);
        }
    }
    if (playPos_ >= playback_.size() && b_.speaker.pending() == 0) {
        endTogether(true);
        b_.speaker.stop();
        status_.mode = Mode::Idle;
        speechLevel_ = 0.0f;
        speechHiss_ = 0.0f;
        lastActivityMs_ = now;
        if (status_.giggling) {
            status_.giggling = false;  // a giggle keeps the question's deadline and mood as they were
        } else {
            moodUntilMs_ = now + cfg_.moodLingerMs;  // keep the feeling on the face a little
            answerDeadlineMs_ = now + answerWaitMs_;  // the question is over; start waiting
            // A song's gap: listen at once, the child should not have to squeeze.
            const bool question = handsFreeNext_ && status_.awaitingAnswer;
            handsFreeNext_ = false;
            const uint32_t after = question ? 0 : listenAfterMs_;
            listenAfterMs_ = 0;
            if ((question || after) && !status_.muted) {
                idleWindow_ = !question;
                if (after) handsFreeStartMs_ = after;
                if (over_.on) {
                    // The mic is open already: whoever began early is heard from the start.
                    status_.mode = Mode::Listening;
                    over_.questionHeard = true;
                    if (!over_.childOn) detector_.restart();
                    over_.childOn = status_.childOver = false;
                    handsFree_ = status_.handsFree = true;
                    handsFreeSinceMs_ = now;
                    ++status_.handsFreeWindows;
                    hearLevel_ = capturePeak_ = 0.0f;
                    longPress_ = false;
                    showPanel(FacePanel::Face);
                } else {
                    startHandsFree(now);
                }
            } else {
                closeEar();
            }
        }
    }
}

float ToyCore::songBeatAt(uint64_t now) const {
    const bool gap = status_.mode == Mode::Listening && handsFree_;
    if (song_.empty() || (status_.mode != Mode::Speaking && !gap)) return -1.0f;
    // In the gap the time goes on from the end of the line.
    const size_t pending = b_.speaker.pending();
    const uint64_t ms = gap ? playback_.size() * 1000ull / sampleRate_ + (now - handsFreeSinceMs_)
                            : (playPos_ > pending ? playPos_ - pending : 0) * 1000ull / sampleRate_;
    const SungSpan* at = nullptr;
    for (const SungSpan& s : song_)
        if (ms >= s.startMs) at = &s;
    if (!at || (!gap && ms > at->endMs + 700ull)) return -1.0f;  // speech before or after the song
    return static_cast<float>(ms - at->startMs) / 60000.0f * at->bpm;
}

void ToyCore::silenceAll() {
    endTogether(false);
    closeEar();
    held_ = Held{};
    phrases_.clear();
    judging_ = false;
    listenAfterMs_ = 0;
    song_.clear();
    status_.giggling = false;
    handsFree_ = status_.handsFree = false;
    handsFreeNext_ = false;
    b_.mic.stop();
    b_.speaker.stop();
    capture_.clear();
    playback_.clear();
    playPos_ = 0;
    speechLevel_ = 0.0f;
    speechHiss_ = 0.0f;
}

void ToyCore::updatePower(uint64_t now) {
    const hal::PowerStatus p = b_.power.status();
    const bool hot = p.temperatureC >= cfg_.hotEnterC;
    const bool flat = p.batteryPercent <= cfg_.lowBatteryPercent && !p.charging;
    if (status_.mode != Mode::Resting && (hot || flat)) {
        silenceAll();
        status_.mode = Mode::Resting;
        status_.dimmed = true;
        b_.eyes.setBrightness(cfg_.dimPercent);
    } else if (status_.mode == Mode::Resting && p.temperatureC < cfg_.hotExitC &&
               (p.batteryPercent > cfg_.lowBatteryPercent || p.charging)) {
        status_.mode = Mode::Idle;
        status_.dimmed = false;
        b_.eyes.setBrightness(100);
        lastActivityMs_ = now;
    }
}

void ToyCore::setMotor(float degrees) {
    status_.earDegrees = degrees;
    status_.motorEnabled = true;
    b_.motor.setPosition(degrees);
}

void ToyCore::updateEar(uint64_t now) {
    if (!status_.motorEnabled && status_.mode == Mode::Idle) return;  // stay limp after stop
    float target = kEarRest;
    if (status_.mode == Mode::Listening) target = kEarPerk;
    if (status_.mode == Mode::Speaking) target = 90.0f + 25.0f * std::sin(static_cast<float>(now % 100000) / 160.0f);
    if (status_.mode == Mode::Resting) target = 10.0f;
    if (std::fabs(target - status_.earDegrees) >= 1.0f) setMotor(target);
}

void ToyCore::drawEyes(uint64_t now) {
    lastFrameMs_ = now;
    EyePose pose;
    if (status_.mode == Mode::Resting) {
        pose.expression = b_.power.status().temperatureC >= cfg_.hotExitC ? Expression::Hot : Expression::Sleepy;
    } else if (now < mutedFlashUntilMs_) {
        pose.expression = Expression::Muted;
    } else if (status_.mode == Mode::Listening) {
        pose.expression = Expression::Listening;
    } else if (status_.mode == Mode::Speaking) {
        pose.expression = Expression::Talking;
        pose.level = speechLevel_;
        pose.mouthWide = speechBrightness_;
    } else if (status_.mode == Mode::Thinking) {
        pose.expression = Expression::Thinking;
        pose.lookX = 0.5f * std::sin(static_cast<float>(now % 100000) / 300.0f);
    } else if (status_.dimmed) {
        pose.expression = Expression::Sleepy;
    }

    // Idle blinking and a slow glance.
    if (status_.mode == Mode::Idle) {
        if (now >= nextBlinkMs_) {
            const uint64_t into = now - nextBlinkMs_;
            const uint32_t blinkMs = character_.blinkMs();  // slower when tired
            if (into < blinkMs) {
                pose.blink = 1.0f - std::fabs(2.0f * into / blinkMs - 1.0f);
            } else {
                nextBlinkMs_ = now + 2500 + (now * 7919) % 3000;
            }
        }
        pose.lookX = 0.5f * std::sin(static_cast<float>(now % 600000) / 2300.0f);
    }

    const DisplayScene& scene = status_.scene;
    const hal::DisplayInfo info = b_.eyes.info();
    const bool resting = status_.mode == Mode::Resting;
    pose.shiftY = resting ? 0.0f : SceneRenderer::eyeShift(scene);
    if (!resting && scene.kind == SceneKind::Colour) {
        pose.background = rgb565From(scene.rgb);
        // Plush face: the whole face takes the colour, unshaded so it shows true.
        pose.customSkin = true;
        pose.skinRgb = scene.rgb;
        pose.flatSkin = true;
    } else if (hasAccent_) {
        // The plush face keeps a pastel of the child's favourite colour.
        const auto pastel = [](uint32_t c) { return (c + (255 - c) * 2 / 5) & 0xFF; };
        pose.customSkin = true;
        pose.skinRgb = (pastel(accentRgb_ >> 16) << 16) | (pastel((accentRgb_ >> 8) & 0xFF) << 8) |
                       pastel(accentRgb_ & 0xFF);
    }
    if (hasAccent_) {
        pose.customIris = true;
        pose.iris = accent_;
    }
    // The reply's mood: full while it is said and for a few seconds after, then fades.
    float moodLevel = 0.0f;
    if (status_.mode == Mode::Speaking || now < moodUntilMs_) moodLevel = 1.0f;
    else if (now < moodUntilMs_ + 800) moodLevel = 1.0f - static_cast<float>(now - moodUntilMs_) / 800.0f;
    if (status_.mode == Mode::Listening || status_.mode == Mode::Thinking) moodLevel *= 0.3f;
    status_.moodLevel = moodLevel;
    // The character: its idle mood and bits, blended with the reply's mood.
    Situation sit;
    sit.idle = status_.mode == Mode::Idle;
    sit.listening = status_.mode == Mode::Listening;
    sit.speaking = status_.mode == Mode::Speaking;
    sit.thinking = status_.mode == Mode::Thinking;
    sit.resting = status_.mode == Mode::Resting;
    sit.dimmed = status_.dimmed;
    sit.awaitingAnswer = status_.awaitingAnswer;
    sit.replyMood = moodLevel > 0.0f && !status_.giggling;
    sit.hearLevel = hearLevel_;
    character_.update(now, sit);
    const CharacterLook cl = resting ? CharacterLook{} : character_.look(now);
    pose.mood = mood_;
    pose.moodLevel = moodLevel;
    if (status_.giggling || cl.reaction || cl.moodLevel > moodLevel) {
        pose.mood = cl.mood;
        pose.moodLevel = cl.moodLevel;
    }
    if (cl.hasLook) {
        pose.lookX = cl.lookX;
        pose.lookY = cl.lookY;
    }
    pose.blink = std::max(pose.blink, cl.blink);
    // The idle drift moves a few pixels a second; a mood that comes or goes, a
    // directed look, a bit or a blink is faster.
    calm_ = status_.mode == Mode::Idle && !cl.hasLook && !cl.reaction && cl.bit == Bit::None && pose.blink <= 0.0f &&
            pose.mood != Mood::Excited && pose.mood == status_.faceMood && std::fabs(pose.moodLevel - status_.faceMoodLevel) < 0.01f &&
            panel_ == FacePanel::Face;
    status_.faceMood = pose.mood;
    status_.faceMoodLevel = pose.moodLevel;
    status_.hasLook = cl.hasLook;
    status_.lookX = cl.lookX;
    status_.lookY = cl.lookY;
    status_.bit = cl.bit;
    status_.bitPhase = cl.bitPhase;
    status_.drives = character_.drives();
    pose.nowMs = now;
    // The mouth follows the voice: opens fast, closes a little slower.
    const float target = status_.mode == Mode::Speaking ? speechLevel_ : 0.0f;
    mouthOpen_ += (target - mouthOpen_) * (target > mouthOpen_ ? 0.7f : 0.45f);
    if (mouthOpen_ < 0.01f) mouthOpen_ = 0.0f;
    pose.mouthOpen = mouthOpen_;
    status_.mouthOpen = mouthOpen_;
    status_.mouthWide = pose.mouthWide;
    const float hiss = status_.mode == Mode::Speaking ? speechHiss_ : 0.0f;
    mouthTeeth_ += (hiss - mouthTeeth_) * 0.5f;
    pose.mouthTeeth = mouthTeeth_;
    pose.hearLevel = status_.mode == Mode::Listening ? hearLevel_ : 0.0f;
    status_.hearLevel = pose.hearLevel;
    status_.songBeat = songBeatAt(now);
    // Panels (goggle eye): status or text instead of the eye, until they time out.
    if (panelUntilMs_ && now >= panelUntilMs_) showPanel(FacePanel::Face);
    if (!resting && panel_ != FacePanel::Face) {
        pose.panel = panel_;
        if (panel_ == FacePanel::Info) fillInfo(pose, now);
        else pose.panelLines = {panelText_.empty() ? status_.caption : panelText_};
    }
    status_.expression = pose.expression;
    if (!faceShown_) return;  // the moods above still go to whoever draws the toy
    if (cfg_.pictureEvery > 1 && frames_++ % cfg_.pictureEvery != 0) return;
    face().draw(frame_, info, pose);
    if (!resting && !(cfg_.face == FaceStyle::Eye && eye_.panelAmount() > 0.0f))
        sceneRenderer_.draw(frame_, info, scene, status_.awaitingAnswer && status_.mode == Mode::Idle,
                            hasAccent_ ? accent_ : rgb565(90, 200, 210), now);
    b_.eyes.present(frame_.data(), frame_.size());
    ++status_.framesDrawn;
}

void ToyCore::fillInfo(EyePose& pose, uint64_t now) {
    if (pageSet_) {
        pose.panelTitle = pageTitle_;
        pose.panelLines = pageLines_;
        return;
    }
    const hal::PowerStatus p = b_.power.status();
    pose.panelTitle = "status";
    auto& l = pose.panelLines;
    l.clear();
    l.push_back("battery " + std::to_string(p.batteryPercent) + "%" + (p.charging ? " +" : ""));
    l.push_back(std::to_string(static_cast<int>(std::lround(p.temperatureC))) + "\u00B0C  " + toString(status_.mode));
    const uint64_t s = now / 1000;
    char up[32];
    std::snprintf(up, sizeof up, "up %llu:%02llu  turns %u", static_cast<unsigned long long>(s / 60),
                  static_cast<unsigned long long>(s % 60), static_cast<unsigned>(status_.turns));
    l.push_back(up);
    if (status_.muted) l.push_back("mic off");
    if (character_.config().lively) {
        const Drives& d = character_.drives();
        const char* feel = d.energy < 0.35f ? "sleepy" : d.joy > 0.25f ? "happy" : d.joy < -0.25f ? "sad" : d.boredom > 0.6f ? "bored" : "fine";
        l.push_back(std::string("feels ") + feel + "  energy " + std::to_string(static_cast<int>(std::lround(d.energy * 100))) + "%");
    }
    for (const auto& extra : infoLines_) l.push_back(extra);
    pose.panelGauge = p.batteryPercent / 100.0f;
}

}  // namespace toy::core
