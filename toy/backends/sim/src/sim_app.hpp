#pragma once

#include <string>

#include "sim_board.hpp"
#include "sim_device.hpp"
#include "sim_support.hpp"
#include "toy/brain/feedback.hpp"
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
    brain::ProfileStore* favouritesStore = nullptr;  // saved voice setups (Ctrl+V in the window)
    const char* hearing = "typed";  // what turns the child's words into text
    // A grown-up's marks on the toy's lines (X / F6 in the window, "mark" in scripts).
    brain::FeedbackBook* feedback = nullptr;
    brain::ProfileStore* feedbackStore = nullptr;
    // Device mode: an ESP32 front end is the mic, speaker, face and buttons.
    DevicePump* device = nullptr;
    // True while a device is attached (the PC mic and speaker stand aside).
    bool deviceActive() const { return device && device->active(); }
    // The device plays the toy's voice (attached, and not --laptop-speaker).
    bool deviceSpeaker() const { return deviceActive() && !device->laptopSpeaker(); }
};

// One-line description of the toy, for --status and the window title.
// withEar=false leaves out the servo angle, which moves continuously.
std::string statusLine(App& app, bool withEar = true);
// What the brain knows: step, language and the child's profile.
std::string profileLine(App& app);
// What the toy remembers about the child, as readable text (--show-memory).
std::string memoryReport(const brain::ChildProfile& p);
// The grown-up's marks, readable (--show-memory, F6).
std::string feedbackReport(const brain::FeedbackBook& book);
// Marks the toy's last line. spec: "reason[|note[|better line]]", reason as in
// feedback.hpp ("too_hard", "scary", ... or "too hard"). Saves the notes.
// Returns false with a message if there is nothing to mark or the reason is unknown.
bool markLast(App& app, const std::string& spec, std::string& message);
void saveFeedback(App& app);

// Today's local date, "2026-12-14", for dating memories.
std::string todayString();

// Prints one line of the conversation ("toy: …", "child: …") with the time.
void logSpeech(App& app, const char* who, const std::string& text);

int runHeadless(App& app);
int runWindow(App& app);  // implemented in sdl_window.cpp (needs SDL2)

}  // namespace toy::sim
