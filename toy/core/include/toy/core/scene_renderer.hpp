// Draws a DisplayScene's overlay (captions, numbers, confetti) on top of the
// eyes, laid out for the panel's size and shape.
#pragma once

#include <cstdint>
#include <vector>

#include "toy/core/brain_link.hpp"
#include "toy/hal/hal.hpp"

namespace toy::core {

constexpr uint16_t rgb565From(uint32_t rgb) {
    return static_cast<uint16_t>((((rgb >> 16) & 0xF8) << 8) | (((rgb >> 8) & 0xFC) << 3) | ((rgb & 0xFF) >> 3));
}

// Perceived brightness 0..255 of 0xRRGGBB.
int luminance(uint32_t rgb);

class SceneRenderer {
public:
    // Fraction of the height the eyes should move by for this scene.
    static float eyeShift(const DisplayScene& scene);
    void draw(std::vector<uint16_t>& fb, const hal::DisplayInfo& info, const DisplayScene& scene, bool asking,
              uint16_t accent, uint64_t nowMs) const;
};

}  // namespace toy::core
