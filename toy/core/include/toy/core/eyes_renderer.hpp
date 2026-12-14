// Draws the toy's cartoon face (two eyes and a mouth) into an RGB565
// framebuffer of any size and shape.
#pragma once

#include <cstdint>
#include <vector>

#include "toy/hal/hal.hpp"

namespace toy::core {

enum class Expression : uint8_t { Neutral, Listening, Talking, Muted, Sleepy, Hot, Thinking };

const char* toString(Expression e);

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
};

constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
    return static_cast<uint16_t>(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

class EyesRenderer {
public:
    // Resizes fb to width*height and draws a full frame.
    void render(std::vector<uint16_t>& fb, const hal::DisplayInfo& info, const EyePose& pose) const;
};

}  // namespace toy::core
