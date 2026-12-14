// The portable toy core (ADR 0001): reflexes and device behaviour that must
// work offline and fit on an ESP32. Depends on the HAL only.
//
// This first slice covers squeeze-to-talk capture, half-duplex playback,
// physical stop, mic mute, thermal and battery rest, dimming and eye animation.
// Until the P01 client lands, a finished turn is played back to the child
// ("parrot" mode) so the whole audio path can be tried on the simulator.
#pragma once

#include <cstdint>
#include <vector>

#include "toy/core/eyes_renderer.hpp"
#include "toy/hal/hal.hpp"

namespace toy::core {

enum class Mode : uint8_t { Idle, Listening, Speaking, Resting };

const char* toString(Mode m);

struct CoreConfig {
    uint32_t maxCaptureMs = 10000;  // capture limit for one turn
    uint32_t minCaptureMs = 300;    // shorter squeezes are ignored
    float hotEnterC = 50.0f;        // rest above this temperature
    float hotExitC = 45.0f;         // resume below this temperature
    uint8_t lowBatteryPercent = 5;  // rest at or below this charge
    uint32_t dimAfterMs = 30000;    // dim the eyes after this long idle
    uint8_t dimPercent = 10;
    uint8_t volumePercent = 70;
    uint32_t frameIntervalMs = 33;  // ~30 fps eye animation
};

struct CoreStatus {
    Mode mode = Mode::Idle;
    Expression expression = Expression::Neutral;
    bool muted = false;
    bool shutterClosed = false;
    bool dimmed = false;
    bool motorEnabled = true;
    float earDegrees = 45.0f;
    uint32_t turns = 0;            // persisted turn counter
    uint32_t capturedSamples = 0;  // in the current or last turn
    uint64_t framesDrawn = 0;
};

class ToyCore {
public:
    explicit ToyCore(hal::Board& board, CoreConfig config = {});

    void begin();
    // Call often (every few ms). Never blocks.
    void tick();

    const CoreStatus& status() const { return status_; }
    // Last frame drawn, width*height RGB565 (for tests and screenshots).
    const std::vector<uint16_t>& frame() const { return frame_; }

private:
    void handleInput(const hal::InputEvent& ev, uint64_t now);
    void startListening(uint64_t now);
    void finishListening(uint64_t now);
    void startSpeaking(uint64_t now);
    void silenceAll();
    void updatePower(uint64_t now);
    void pumpMic(uint64_t now);
    bool collectMic();  // true when the capture limit is reached
    void pumpSpeaker(uint64_t now);
    void updateEar(uint64_t now);
    void drawEyes(uint64_t now);
    void wake(uint64_t now);
    void setMotor(float degrees);
    uint32_t msToSamples(uint32_t ms) const;

    hal::Board& b_;
    CoreConfig cfg_;
    CoreStatus status_;
    EyesRenderer renderer_;
    std::vector<uint16_t> frame_;
    std::vector<int16_t> capture_;
    size_t playPos_ = 0;
    uint32_t sampleRate_ = 16000;
    uint64_t lastActivityMs_ = 0;
    uint64_t lastFrameMs_ = 0;
    uint64_t nextBlinkMs_ = 0;
    uint64_t mutedFlashUntilMs_ = 0;
    float speechLevel_ = 0.0f;
    bool begun_ = false;
};

}  // namespace toy::core
