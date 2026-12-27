// The plush face: a soft, shaded character for the toy's round screen.
//
// The whole panel is the toy's furry face, lit like a ball. Big glossy eyes
// with lids, brows, cheeks, a little nose and a mouth that follows the voice.
// The mood (brain_link.hpp) and the core's expression set where the brows,
// lids and mouth want to be; the face eases towards that, so expressions blend
// instead of jumping. Speech moves the mouth directly (open, wide or round,
// teeth on hissing sounds).
//
// Portable C++17, one pass over the pixels with no extra buffers: every pixel
// is shaded from a handful of analytic shapes (ellipses, capsules, lid and lip
// curves) with anti-aliased edges, then dithered to RGB565. Sized for an ESP32
// driving a 240x240 GC9A01 as well as for the simulator.
#pragma once

#include "toy/core/eyes_renderer.hpp"

namespace toy::core {

// Where the face parts want to be. All values are unitless (see plush_face.cpp).
struct FaceShape {
    float eyeScale = 1.0f;   // eye size
    float lidUpper = 0.0f;   // 0 open .. 1 the upper lid covers the eye
    float lidLower = 0.0f;   // 0 .. 1 the lower lid (cheeks) pushes up: a smiling eye
    float lidTilt = 0.0f;    // >0 the outer ends of the upper lids droop (sad, sleepy)
    float pupil = 1.0f;      // pupil size
    float browRaise = 0.0f;  // -1 low .. 1 high
    float browAngle = 0.0f;  // >0 inner ends up (worried, sad), <0 inner ends down
    float browAsym = 0.0f;   // 0..1 one brow up (curious, thinking)
    float smile = 0.45f;     // -1 frown .. 1 big smile
    float mouthOpen = 0.0f;  // resting openness (surprise "o", listening)
    float mouthRound = 0.0f; // 0 wide .. 1 round
    float blush = 0.25f;     // cheek blush
    float tilt = 0.0f;       // head tilt, radians
    float lookX = 0.0f;
    float lookY = 0.0f;
    float sparkle = 0.0f;    // star catchlights (excited)
    float bounce = 0.0f;     // happy hop
    float sweat = 0.0f;      // a sweat drop (too hot)
};

// The shape for a mood on its own, at full strength.
FaceShape moodShape(Mood m);

class PlushFaceRenderer : public FaceRenderer {
public:
    const char* name() const override { return "plush"; }
    void draw(std::vector<uint16_t>& fb, const hal::DisplayInfo& info, const EyePose& pose) override;

    // Ease from one expression to the next (default). Off: every frame shows
    // its target exactly (stills for docs and tests).
    void setSmoothing(bool on) { smooth_ = on; }
    // The shape this pose asks for, before easing.
    static FaceShape target(const EyePose& pose);
    const FaceShape& current() const { return cur_; }

private:
    FaceShape cur_;
    bool smooth_ = true;
    bool started_ = false;
    uint64_t lastMs_ = 0;
    // Small quick looks to the side, like the goggle eye's.
    float glanceX_ = 0.0f, glanceY_ = 0.0f;
    uint64_t nextGlanceMs_ = 0;
    uint32_t glances_ = 0;
};

}  // namespace toy::core
