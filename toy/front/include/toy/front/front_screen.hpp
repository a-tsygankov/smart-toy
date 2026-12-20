// Draws what the front end shows: the face from FrontSession::face(), animated
// on the device (blinks, idle gaze, mouth from the audio being played), the
// scene and caption over it, text pages, and the device's own status screens
// when there is no laptop session.
//
// Face art comes from the core's portable FaceRenderer seam, so the simulator
// and the device draw the same characters. A new character (the minion eye)
// is registered with addStyle() under the name the laptop sends in eye.style.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "toy/core/eyes_renderer.hpp"
#include "toy/core/scene_renderer.hpp"
#include "toy/front/discovery.hpp"
#include "toy/front/front_session.hpp"

namespace toy::front {

// Blinks and idle gaze, deterministic for a given seed (tests use fixed seeds).
class EyeAnimator {
public:
    explicit EyeAnimator(uint32_t seed = 1) : rng_(seed ? seed : 1) {}
    // Fills blink, lookX/lookY and the mouth into pose.
    // ownGaze off: only the laptop's look is passed on (a renderer that
    // darts its own gaze, like the goggle eye, does the rest).
    void animate(core::EyePose& pose, const FaceState& face, float level, float brightness, bool speaking,
                 uint64_t nowMs, bool ownGaze = true);

private:
    uint32_t rand();
    uint32_t rng_;
    uint64_t nextBlinkMs_ = 0;
    bool doubleBlink_ = false;
    uint64_t nextGlanceMs_ = 0;
    float gazeX_ = 0, gazeY_ = 0, targetX_ = 0, targetY_ = 0;
    float mouthOpen_ = 0;
    uint64_t lastMs_ = 0;
};

class FrontScreen {
public:
    static constexpr uint64_t kCaptionPageMs = 2500;
    // The lines of a wrapped caption shown elapsedMs after it appeared: three
    // at a time, "..." while more follow, then the last page stays.
    static std::vector<std::string> captionPage(const std::vector<std::string>& wrapped, uint64_t elapsedMs);

    // scale: draw at panel/scale and let the board enlarge each pixel
    // (2 on the 466x466 AMOLED: a quarter of the pixels to shade).
    explicit FrontScreen(hal::DisplayInfo panel, int scale = 1);

    // Registers a face renderer by style name. Built in, default first:
    // "eye" (the goggle eye for the minion toy), "plush", "classic".
    void addStyle(const std::string& name, std::unique_ptr<core::FaceRenderer> r);
    std::vector<std::string> styles() const;

    // Draws a full frame into fb, sized info().width * info().height.
    void draw(std::vector<uint16_t>& fb, const FrontSession& s, const Playout& p, uint64_t nowMs);
    // Loudness 0..1 of what the microphone hears now (the eye reacts while listening).
    void setHearLevel(float level) { hearLevel_ = level; }
    // The brightness the panel should have now (0..100), from the face state.
    int brightness(const FrontSession& s) const;
    // The size drawn (the panel divided by the scale).
    const hal::DisplayInfo& info() const { return info_; }
    int scale() const { return scale_; }

    // The simulator picker (front link v1 §3): a title, one row per simulator
    // heard (kPickerRows at a time from firstRow), the linked one marked, and
    // a footer line. A tap on a row picks that simulator.
    static constexpr int kPickerRows = 4;
    void drawPicker(std::vector<uint16_t>& fb, const SimList& list, const std::string& linkedKey,
                    const std::string& footer, size_t firstRow = 0);
    // The list index of the row at panel pixel (x, y) (touch coordinates, the
    // panel's own size), or -1 outside the rows.
    int pickerRowAt(const SimList& list, int panelX, int panelY, size_t firstRow = 0) const;

private:
    core::FaceRenderer& renderer(const std::string& style);
    void drawPage(std::vector<uint16_t>& fb, const std::string& title, const std::vector<std::string>& lines);
    // Up to three lines at a time; a longer caption pages through itself
    // (kCaptionPageMs a page, then holds the last page).
    void drawCaption(std::vector<uint16_t>& fb, const std::string& text, bool top, uint64_t nowMs);
    std::string captionText_;
    uint64_t captionSince_ = 0;
    void drawMicDot(std::vector<uint16_t>& fb);

    hal::DisplayInfo info_;
    int scale_ = 1;
    std::vector<std::pair<std::string, std::unique_ptr<core::FaceRenderer>>> styles_;
    core::SceneRenderer scene_;
    EyeAnimator anim_;
    float hearLevel_ = 0.0f;
};

}  // namespace toy::front
