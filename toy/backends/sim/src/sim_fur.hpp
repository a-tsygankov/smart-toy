#pragma once
// Trumbo's layered fur in the desktop simulator, drawn by the PC's graphics
// chip with OpenGL 3.3. It draws in a hidden window of its own and hands back
// pixels, so the simulator's window keeps its SDL renderer. Same shaders as the
// browser: CMake takes them out of web/public/fur.js.

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "../../shared/trumbo_coat.hpp"

namespace toy::sim {

class FurRenderer {
public:
    // Null, with the reason, when this PC cannot do it.
    // TOY_SIM_SOFTWARE_GL=1 lets OpenGL without a chip do it too, for tests.
    static std::unique_ptr<FurRenderer> create(std::string& why);
    ~FurRenderer();
    FurRenderer(const FurRenderer&) = delete;
    FurRenderer& operator=(const FurRenderer&) = delete;

    struct Look {
        int size = 480;         // of the picture, in pixels
        float sharp = 1.5f;     // drawn this much larger, then made smaller
        float layers = 1.0f;    // share of the coat's layers
    };
    // RGBA rows from the top, size x size; null when drawing failed. dt: seconds since the last picture.
    const std::vector<uint8_t>* draw(const companion3d::TrumboRig& rig, companion3d::CoatHand& hand,
                                     const companion3d::State& state, const Look& look, float dt);
    std::string chip() const;  // the driver's name for it

private:
    FurRenderer();
    struct Gl;
    std::unique_ptr<Gl> gl_;
};

// Less detail on a slow PC: first layers, then pixels, then the processor. More again after a while of quick pictures.
class FurPace {
public:
    // ms a picture took. True when it should be given up.
    bool drawn(float ms);
    float layers() const;
    float pixels() const;
    int step() const { return step_; }
    void reset() { *this = {}; }

private:
    int step_ = 0, count_ = 0, slow_ = 0, quick_ = 0;
    float total_ = 0;
};

}  // namespace toy::sim
