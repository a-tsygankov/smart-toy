#pragma once

#include <string>

#include "sim_board.hpp"
#include "sim_support.hpp"
#include "toy/brain/introduction.hpp"
#include "toy/brain/voices.hpp"
#include "toy/bridge/local_brain_link.hpp"
#include "toy/core/toy_core.hpp"

namespace toy::sim {

struct App {
    const Options& opt;
    SimBoard& sim;
    core::ToyCore& core;
    Script& script;
    MicSource& micSource;
    WavWriter& speakerWav;
    // Null in parrot mode.
    brain::IntroductionScenario* scenario = nullptr;
    bridge::LocalBrainLink* link = nullptr;
    brain::Voice* voice = nullptr;
    brain::VoiceBox* voices = nullptr;  // the voice setting (V / F4 in the window)
    const char* hearing = "typed";  // what turns the child's words into text
};

// One-line description of the toy, for --status and the window title.
// withEar=false leaves out the servo angle, which moves continuously.
std::string statusLine(App& app, bool withEar = true);
// What the brain knows: step, language and the child's profile.
std::string profileLine(App& app);
// What the toy remembers about the child, as readable text (--show-memory).
std::string memoryReport(const brain::ChildProfile& p);
// Today's local date, "2026-12-14", for dating memories.
std::string todayString();

// Prints one line of the conversation ("toy: …", "child: …") with the time.
void logSpeech(App& app, const char* who, const std::string& text);

int runHeadless(App& app);
int runWindow(App& app);  // implemented in sdl_window.cpp (needs SDL2)

}  // namespace toy::sim
