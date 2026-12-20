#include "toy/front/gestures.hpp"

namespace toy::front {

const char* toString(Input i) {
    switch (i) {
        case Input::SqueezeDown: return "squeeze_down";
        case Input::SqueezeUp: return "squeeze_up";
        case Input::Stop: return "stop";
        case Input::MuteOn: return "mute_on";
        case Input::MuteOff: return "mute_off";
        case Input::Tap: return "tap";
        case Input::LongPress: return "long_press";
        case Input::Shake: return "shake";
        case Input::Pickup: return "pickup";
    }
    return "?";
}

void Gestures::touch(bool pressed, uint64_t now, std::vector<Input>& out) {
    if (pressed && !down_) {
        down_ = true;
        longSent_ = false;
        downAt_ = now;
        out.push_back(Input::SqueezeDown);
        return;
    }
    if (pressed && down_) {
        if (!longSent_ && now - downAt_ >= t_.longPressMs) {
            longSent_ = true;
            out.push_back(Input::LongPress);
        }
        return;
    }
    if (!pressed && down_) {
        down_ = false;
        out.push_back(Input::SqueezeUp);
        if (now - downAt_ <= t_.tapMaxMs) {
            if (haveTap_ && downAt_ - lastTapAt_ <= t_.doubleTapMs) {
                haveTap_ = false;
                out.push_back(Input::Stop);
            } else {
                haveTap_ = true;
                lastTapAt_ = now;
                out.push_back(Input::Tap);
            }
        } else {
            haveTap_ = false;
        }
    }
}

}  // namespace toy::front
