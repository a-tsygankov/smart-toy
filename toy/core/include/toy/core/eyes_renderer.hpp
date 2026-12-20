// The toy's face: what the core wants shown (EyePose) and the renderers that
// draw it into an RGB565 framebuffer of any size and shape.
//
// FaceRenderer is the seam between the core's face logic and the art. Every
// renderer here is portable C++17 with no platform headers, so it runs on the
// ESP32 as well as in the simulator. A richer renderer for a board with a GPU
// (a Pi with OpenGL ES, see docs/research/face-rendering.md) implements the
// same interface in its backend; the core does not change.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "toy/core/brain_link.hpp"
#include "toy/hal/hal.hpp"

namespace toy::core {

enum class Expression : uint8_t { Neutral, Listening, Talking, Muted, Sleepy, Hot, Thinking };

const char* toString(Expression e);

// What a face that has panels (the goggle eye) shows instead of itself:
// nothing (the face), system information, or text.
enum class FacePanel : uint8_t { Face, Info, Text };
const char* toString(FacePanel p);
bool parseFacePanel(const std::string& s, FacePanel& out);

struct EyePose {
    Expression expression = Expression::Neutral;
    float blink = 0.0f;  // 0 open .. 1 closed
    float lookX = 0.0f;  // -1 left .. 1 right
    float lookY = 0.0f;  // -1 up .. 1 down
    float level = 0.0f;  // 0..1, e.g. speech loudness, bounces the eyes
    float shiftY = 0.0f;  // moves both eyes by this fraction of the height (room for a caption)
    uint16_t background = 0;  // RGB565 behind the eyes (black by default)
    bool customIris = false;  // use iris below instead of the expression's colour
    uint16_t iris = 0;
    // Cartoon mouth under the eyes. While talking it opens with the voice's
    // loudness (mouthOpen) and is wider for bright sounds, rounder for dark ones
    // (mouthWide), so the face articulates in sync with the speech.
    bool mouth = true;
    float mouthOpen = 0.0f;  // 0 closed .. 1 wide open
    float mouthWide = 0.5f;  // 0 round "o" .. 1 wide "ee"
    float mouthTeeth = 0.0f; // 0..1, hissing sounds ("s", "ш", "f") show the teeth
    // How the toy feels (brain_link.hpp) and how strongly it shows: 1 while it
    // says a reply, fading to 0 a few seconds after.
    Mood mood = Mood::Neutral;
    float moodLevel = 0.0f;
    // The face's fur colour (plush face): the scene's colour, or a pastel of
    // the child's favourite colour. flatSkin: draw it unshaded (colour scene).
    bool customSkin = false;
    uint32_t skinRgb = 0;
    bool flatSkin = false;
    // Loudness 0..1 of what the toy hears while listening (the eye reacts to it).
    float hearLevel = 0.0f;
    // A panel instead of the face (faces without panels ignore it): a title,
    // lines of UTF-8 text (wrapped to fit) and a ring gauge 0..1 (<0: none).
    FacePanel panel = FacePanel::Face;
    std::string panelTitle;
    std::vector<std::string> panelLines;
    float panelGauge = -1.0f;
    uint64_t nowMs = 0;  // for animation (bounce, sparkle) and smoothing
};

constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
    return static_cast<uint16_t>(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

// Which face art the core draws.
enum class FaceStyle : uint8_t {
    Plush,    // shaded plush character with brows, cheeks and moods (default)
    Classic,  // the first flat eyes on black
    Eye,      // one big goggle eye (the minion-style toy), with info and text panels
};
const char* toString(FaceStyle s);
bool parseFaceStyle(const std::string& s, FaceStyle& out);

class FaceRenderer {
public:
    virtual ~FaceRenderer() = default;
    virtual const char* name() const = 0;
    // Resizes fb to width*height and draws a full frame.
    virtual void draw(std::vector<uint16_t>& fb, const hal::DisplayInfo& info, const EyePose& pose) = 0;
};

// The classic face: flat eyes and mouth on a plain background.
class EyesRenderer : public FaceRenderer {
public:
    const char* name() const override { return "classic"; }
    void draw(std::vector<uint16_t>& fb, const hal::DisplayInfo& info, const EyePose& pose) override {
        render(fb, info, pose);
    }
    void render(std::vector<uint16_t>& fb, const hal::DisplayInfo& info, const EyePose& pose) const;
};

}  // namespace toy::core
