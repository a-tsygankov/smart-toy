// The goggle eye: one big cartoon eye for the round display that sits behind
// the toy's goggle ring (the minion-style plush the display is mounted in).
//
// The whole round panel is the eyeball, as the toy shows it through its
// goggle: a white ball, a brown iris with a black pupil and one catchlight,
// a yellow upper lid and a yellow lower lid with a dark lash line. There is
// no brow and no mouth, so the eye carries every feeling with its lids, its
// pupil and where it looks:
//
//   - moods (brain_link.hpp) and the core's expressions set where the lids,
//     pupil and gaze want to be; the eye eases there, like the plush face;
//   - it blinks (the core's blink) and darts its gaze around on its own when
//     smoothing is on (saccades), so it looks alive while idle;
//   - it reacts to sound: the pupil throbs and the iris rim glows with the
//     toy's own voice while talking and with the child's voice while listening.
//
// Panels: besides the eye, the same character can show system information or
// text. The eye opens wide and "dives into" its pupil until the pupil fills
// the panel, and the text appears inside it, in the iris colour; going back
// is the same in reverse. Long text scrolls.
//
// Portable C++17 with no platform headers and no frame-sized scratch buffers,
// one analytic pass over the pixels like PlushFaceRenderer, so it stays in the
// core and runs on the ESP32 as well as in the simulator (setScale(2) draws a
// quarter of the pixels for a 466x466 panel). On a rectangular
// panel the goggle ring is drawn around the ball; on the round panel the real
// goggle ring is the toy's own plastic, so none is drawn.
#pragma once

#include "toy/core/eyes_renderer.hpp"

namespace toy::core {

// Where the eye's parts want to be. Unitless; see goggle_eye.cpp.
struct GoggleEyeShape {
    float lidUpper = 0.10f;   // 0: upper lid off the ball top .. 1: down to the middle
    float lidLower = 0.18f;   // 0: lower lid at the ball bottom .. 1: up to the middle
    float lowerCurve = 0.0f;  // 0 the usual cup .. 1 a smiling arch (happy eye)
    float upperCurve = 1.0f;  // how much the upper lid droops at its sides (sad > 1)
    float slant = 0.0f;       // tilts the upper lid: >0 lower on the right (curious, sceptical)
    float iris = 1.0f;        // iris size
    float pupil = 1.0f;       // pupil size
    float lookX = 0.0f;       // -1 left .. 1 right
    float lookY = 0.0f;       // -1 up .. 1 down
    float sparkle = 0.0f;     // star catchlights (excited)
    float glow = 0.0f;        // iris rim glow (sound)
    float red = 0.0f;         // reddened white (too hot)
    float grey = 0.0f;        // washed-out iris (mic muted)
    float tear = 0.0f;        // a wet line on the lower lid (sad)
    float bounce = 0.0f;      // happy hop
};

GoggleEyeShape goggleEyeMoodShape(Mood m);

class GoggleEyeRenderer : public FaceRenderer {
public:
    const char* name() const override { return "eye"; }
    void draw(std::vector<uint16_t>& fb, const hal::DisplayInfo& info, const EyePose& pose) override;

    // Ease between expressions and panels and dart the gaze around (default).
    // Off: every frame shows its target exactly (stills for docs and tests).
    void setSmoothing(bool on) { smooth_ = on; }
    // Draw at 1/scale of the panel's resolution and enlarge (2: a quarter of
    // the pixels). For a 466x466 panel on an ESP32-S3; 1 (default) is full detail.
    void setScale(int scale) { scale_ = scale < 1 ? 1 : scale; }
    static GoggleEyeShape target(const EyePose& pose);
    const GoggleEyeShape& current() const { return cur_; }
    // 0 the eye .. 1 a panel fills the display.
    float panelAmount() const { return zoom_; }

private:
    void render(std::vector<uint16_t>& fb, const hal::DisplayInfo& info, const EyePose& pose);
    void drawPanel(std::vector<uint16_t>& fb, const hal::DisplayInfo& info, float cx, float cy, float R,
                   uint64_t nowMs) const;

    struct Column {
        float upperY, upperInv, lowerY, lowerInv;
    };
    std::vector<Column> cols_;
    int scale_ = 1;
    std::vector<uint16_t> small_;  // the reduced frame when scale_ > 1  // the lid edges per column (one row of floats, not a frame)
    GoggleEyeShape cur_;
    bool smooth_ = true;
    bool started_ = false;
    uint64_t lastMs_ = 0;
    // Panel: what is (or was last) shown, kept while the eye zooms back out.
    float zoom_ = 0.0f;
    FacePanel shownPanel_ = FacePanel::Face;
    std::string shownTitle_;
    std::vector<std::string> shownLines_;
    float shownGauge_ = -1.0f;
    uint64_t panelSinceMs_ = 0;
    // Saccades: a small gaze offset that jumps every second or two.
    float sacX_ = 0.0f, sacY_ = 0.0f;
    uint64_t nextSaccadeMs_ = 0;
    uint32_t saccadeN_ = 0;
};

}  // namespace toy::core
