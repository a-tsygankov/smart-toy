// Turns raw touch-screen and key presses into the link's input kinds.
//
// The round screen sits behind the toy's goggle, so the whole glass is one big
// button:
//   press               -> squeeze_down (push to talk starts at once)
//   release             -> squeeze_up, plus tap (< tapMaxMs) or nothing
//   held >= longPressMs -> long_press (once, while still held)
//   two taps < doubleTapMs apart -> stop (silence everything)
// The BOOT key is a physical stop on its own (see FrontSession::input).
#pragma once

#include <cstdint>
#include <vector>

namespace toy::front {

enum class Input : uint8_t {
    SqueezeDown, SqueezeUp, Stop, MuteOn, MuteOff, Tap, LongPress, Shake, Pickup
};
const char* toString(Input i);

class Gestures {
public:
    struct Timing {
        uint32_t tapMaxMs = 350;
        uint32_t longPressMs = 900;
        uint32_t doubleTapMs = 400;
    };
    Gestures() = default;
    explicit Gestures(Timing t) : t_(t) {}

    // Touch state sampled by the board (pressed or not). Appends events.
    void touch(bool pressed, uint64_t nowMs, std::vector<Input>& out);

private:
    Timing t_;
    bool down_ = false;
    bool longSent_ = false;
    uint64_t downAt_ = 0;
    uint64_t lastTapAt_ = 0;
    bool haveTap_ = false;
};

}  // namespace toy::front
