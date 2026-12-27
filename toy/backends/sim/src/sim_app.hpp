#pragma once

#include <functional>
#include <string>

#include "sim_board.hpp"
#include "sim_cloud_marks.hpp"
#include "sim_conversation.hpp"
#include "sim_device.hpp"
#include "sim_support.hpp"
#include "toy/brain/feedback.hpp"
#include "toy/brain/introduction.hpp"
#include "toy/brain/voices.hpp"
#include "toy/bridge/local_brain_link.hpp"
#include "toy/bridge/toy_state.hpp"
#include "toy/core/toy_core.hpp"

namespace toy::sim {

class PageLog;  // sim_page.hpp
class ModelSwitch;  // sim_models.hpp
class PerfLog;  // sim_perf.hpp
class ScenarioPage;  // sim_scenarios.hpp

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
    // Saves the toy's state to a file and takes one (the page's Memory sheet).
    bridge::StateDesk* state = nullptr;
    // Sends new marks to the hosted simulator's D1 database; null when off (--cloud-marks).
    CloudMarks* cloudMarks = nullptr;
    // The run's conversation, for the window's log (L). Fed by logSpeech.
    Conversation* conversation = nullptr;
    // The same and the brain's notes, for the page (sim_page.hpp).
    PageLog* pageLog = nullptr;
    // What the toy costs this computer; null when off (--perf-log).
    PerfLog* perf = nullptr;
    // Changes the models while the toy runs; null with --llm off or without HTTPS.
    ModelSwitch* models = nullptr;
    // The LLM chain in use (null without keys), for the menu's LLM toggle.
    brain::Understander* llm = nullptr;
    // The same chain, for its health and its last requests (null without keys).
    brain::LlmChain* chain = nullptr;
    // Written conversations played against chosen models, for the page.
    ScenarioPage* scenarios = nullptr;
    // Asks the providers whether they answer, on a thread; null without keys.
    std::function<void()> checkLlm = {};
    // Everything logged, for a mark's context.
    Trail* trail = nullptr;
    // The PC microphone's level now (0..1) and whether it and the speaker opened (the window sets them).
    float micLevel = 0.0f;
    // Typed words came while the microphone was off: it is off again after them.
    bool muteAgain = false;
    bool micOpen = false, speakerOpen = false;
    // Whether the link uses it now (the menu's LLM toggle); false without keys.
    bool llmOn = false;
    // Talking without a squeeze (ADR 0011): possible here, and on now.
    bool canOpenTalk = false, openTalk = false;
    // Device mode: an ESP32 front end is the mic, speaker, face and buttons.
    DevicePump* device = nullptr;
    // True while a device is attached (the PC mic and speaker stand aside).
    bool deviceActive() const { return device && device->active(); }
    // The speaker is behind a network link, real or simulated.
    bool farSpeaker() const { return device && (device->active() || device->simulatedLink()); }
};

// Talking without a squeeze on or off, from the toy's next line on.
void setOpenTalk(App& app, bool on);
// One-line description of the toy, for --status and the window title.
// withEar=false leaves out the servo angle, which moves continuously.
std::string statusLine(App& app, bool withEar = true);
// What the brain knows: step, language and the child's profile.
std::string profileLine(App& app);
// What the toy remembers about the child, as readable text (--show-memory).
// "  [story]" after a memory that is not simply true, or "".
std::string memoryNote(const brain::Memory& m);
// "Маша and Киса, 12 facts, 2 marks" for a state file.
std::string stateLine(const std::string& file, const std::string& now);
std::string memoryReport(const brain::ChildProfile& p);
// The grown-up's marks, readable (--show-memory, F6).
std::string feedbackReport(const brain::FeedbackBook& book);
// Marks the toy's last line. spec: "reason[|note[|better line]]", reason as in
// feedback.hpp ("too_hard", "scary", ... or "too hard"). Saves the notes.
// Returns false with a message if there is nothing to mark or the reason is unknown.
bool markLast(App& app, const std::string& spec, std::string& message);
// Marks one of the toy's recent lines by its id (LocalBrainLink::said), with
// the child and band it was said to. Fails with "that line is too old to mark"
// once it has left the link's history.
bool markSaid(App& app, uint32_t id, const std::string& spec, std::string& message);
// A mark or a comment from the page's form.
struct MarkRequest {
    uint32_t saidId = 0;  // the toy's line it is about, or the one nearest to it; 0: none
    std::string category, note, better;
    std::string line, source;  // the line's words and where they came from (sendComment)
    std::string shotThen, shotNow, shotWindow;  // JPEG data URLs or ""
    std::string page;     // JSON: the page's own state
};
// markSaid with the pictures.
bool markLine(App& app, const MarkRequest& r, std::string& message);
// A remark the toy does not learn from: only sent to the feedback database.
// kind: comment | general | mark (a line the toy no longer remembers).
bool sendComment(App& app, const std::string& kind, const MarkRequest& r, std::string& message);
void saveFeedback(App& app);
// The commit this toy-sim was built from ("" when unknown).
const char* simBuildSha();

// Today's local date, "2026-12-14", for dating memories.
std::string todayString();
// Local time as "2026-12-23T08:10".
std::string localTimeString();

// Prints one line of the conversation ("toy: …", "child: …") with the time.
void logSpeech(App& app, const char* who, const std::string& text);

int runHeadless(App& app);
// The page, or the classic window.
int runWindow(App& app);  // implemented in sdl_window.cpp (needs SDL2)

}  // namespace toy::sim
