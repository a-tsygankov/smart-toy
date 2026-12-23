#pragma once

// Everything the simulator window can do from a key, in one table: the F1
// help, the Menu button and the key handler all read it, so they never drift
// apart. No SDL here, so it is unit-tested (tests/sim_ui_tests.cpp).

#include <vector>

namespace toy::sim {

// What a menu row does to the menu: View opens a page and closes the menu,
// Do runs once and closes it, Toggle and Step change a setting and keep the
// menu open (so several can be changed in a row).
enum class ActionKind { Do, View, Toggle, Step };

// What a row needs to work; without it the row is dimmed and does nothing.
enum class Need { None, Brain, Link, Voices, Feedback, Device, Llm, Cloud, OpenTalk };

enum class ActionId {
    Squeeze, Type, Stop, Tap, Hold, Shake, Mute, Shutter, StartOver, Band,
    Memory, MemoryScroll, MarkLast, Marks, CloudSync, Conversation,
    NextVoice, VoiceList, Studio, VoicesPage, Pitch,
    Temperature, Battery, Charger, RoundScreen, Preset, Zoom, Screenshot,
    Face, EyePanel, Mood, Bit, Lively, Character, Material, Quality, Drawing, AutoRotate, Movement, Turn,
    LaptopSpeaker, Llm, OpenTalk,
    Help, Quit,
};

struct ActionInfo {
    ActionId id;
    const char* group;  // "TALK TO THE TOY", "GROWN-UP"...
    const char* keys;   // "Shift+V", "" when no key
    const char* label;  // "voice list (drop-down)"
    ActionKind kind;
    Need need;
    bool inMenu;        // false: gestures (hold, scroll) that only make sense as keys
};

// In help order, grouped.
const std::vector<ActionInfo>& simActions();

// What this run has (a brain, a link, voices...), for available().
struct ActionContext {
    bool brain = false;
    bool link = false;
    bool voices = false;
    bool feedback = false;
    bool device = false;
    bool llm = false;
    bool openTalk = false;  // something here understands speech without a squeeze
    bool cloud = false;  // marks go to the D1 database (--cloud-marks)
};

bool available(const ActionInfo& a, const ActionContext& c);

}  // namespace toy::sim
