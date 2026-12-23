#include "sim_actions.hpp"

namespace toy::sim {

namespace {
constexpr const char* kTalk = "TALK TO THE TOY";
constexpr const char* kGrown = "GROWN-UP";
constexpr const char* kVoice = "VOICE";
constexpr const char* kDevice = "DEVICE";
constexpr const char* kFace = "FACE";
constexpr const char* kSettings = "SETTINGS";
constexpr const char* kWindow = "WINDOW";
}  // namespace

const std::vector<ActionInfo>& simActions() {
    using K = ActionKind;
    using A = ActionId;
    static const std::vector<ActionInfo> table = {
        {A::Squeeze, kTalk, "Space / hold click", "squeeze the toy (hold to talk)", K::Do, Need::None, false},
        {A::Type, kTalk, "Enter", "type what the child says", K::Do, Need::Link, true},
        {A::Stop, kTalk, "S", "stop the toy", K::Do, Need::None, true},
        {A::Tap, kTalk, "T", "tap the toy (it giggles)", K::Do, Need::None, true},
        {A::Hold, kTalk, "H", "long press (status page)", K::Do, Need::None, true},
        {A::Shake, kTalk, "K", "shake the toy (dizzy)", K::Do, Need::None, true},
        {A::Mute, kTalk, "M", "mute switch", K::Toggle, Need::None, true},
        {A::Shutter, kTalk, "C", "camera shutter", K::Toggle, Need::None, true},
        {A::StartOver, kTalk, "F5", "start over (\"давай заново\")", K::Do, Need::Brain, true},
        {A::Band, kTalk, "B", "age band: auto, 2, 3-4 ... 9-10", K::Step, Need::Brain, true},

        {A::Memory, kGrown, "F3", "what the toy remembers", K::View, Need::Brain, true},
        {A::MemoryScroll, kGrown, "PgUp / PgDn", "scroll the memory", K::Do, Need::Brain, false},
        {A::MarkLast, kGrown, "X", "mark the toy's last line", K::View, Need::Link, true},
        {A::Marks, kGrown, "F6", "the marks (Space on/off, Del)", K::View, Need::Feedback, true},
        {A::CloudSync, kGrown, "", "send waiting marks to the cloud now", K::Do, Need::Cloud, true},
        {A::Conversation, kGrown, "L", "conversation log (mark any line)", K::View, Need::Link, true},

        {A::NextVoice, kVoice, "V", "next voice", K::Step, Need::Voices, true},
        {A::VoiceList, kVoice, "Shift+V", "voice list (drop-down)", K::View, Need::Voices, true},
        {A::Studio, kVoice, "Ctrl+V", "voice studio: details, pitch, faves", K::View, Need::Voices, true},
        {A::VoicesPage, kVoice, "F4", "voices page", K::View, Need::Voices, true},
        {A::Pitch, kVoice, "[  ]", "pitch down / up", K::Step, Need::Voices, true},

        {A::Temperature, kDevice, "Up / Down", "temperature", K::Step, Need::None, false},
        {A::Battery, kDevice, "Left / Right", "battery", K::Step, Need::None, false},
        {A::Charger, kDevice, "P", "charger on/off", K::Toggle, Need::None, true},
        {A::RoundScreen, kDevice, "R", "round / rectangular screen", K::Toggle, Need::None, true},
        {A::Preset, kDevice, "1-5", "display presets", K::Step, Need::None, true},
        {A::Zoom, kDevice, "+  -", "zoom", K::Step, Need::None, true},
        {A::Screenshot, kDevice, "F2", "screenshot", K::Do, Need::None, true},

        {A::Face, kFace, "G", "face: plush / classic / goggle eye", K::Step, Need::None, true},
        {A::EyePanel, kFace, "I", "goggle eye panel: info / text", K::Step, Need::None, true},
        {A::Mood, kFace, "F7 / Shift+F7", "next / previous mood", K::Step, Need::None, true},
        {A::Bit, kFace, "J", "next character bit (giggle, yawn...)", K::Step, Need::None, true},
        {A::Lively, kFace, "Shift+J", "lively character (idle moods, bits)", K::Toggle, Need::None, true},
        {A::Character, kFace, "F8", "3D character", K::Step, Need::None, true},
        {A::Material, kFace, "F9", "material", K::Step, Need::None, true},
        {A::Quality, kFace, "F10", "quality", K::Toggle, Need::None, true},
        {A::Drawing, kFace, "Shift+F10", "Trumbo's soft fur (graphics chip)", K::Toggle, Need::None, true},
        {A::AutoRotate, kFace, "F11", "auto-rotate", K::Toggle, Need::None, true},
        {A::Movement, kFace, "F12", "movement", K::Step, Need::None, true},
        {A::Turn, kFace, ",  .", "turn the character", K::Step, Need::None, false},

        {A::LaptopSpeaker, kSettings, "", "laptop speaker (voice on this PC)", K::Toggle, Need::Device, true},
        {A::Llm, kSettings, "", "LLM understanding", K::Toggle, Need::Llm, true},
        {A::OpenTalk, kSettings, "", "talk without a squeeze", K::Toggle, Need::OpenTalk, true},

        {A::Help, kWindow, "? or F1", "this list", K::View, Need::None, true},
        {A::Quit, kWindow, "Esc", "close a page, else quit (asks first)", K::Do, Need::None, false},
    };
    return table;
}

bool available(const ActionInfo& a, const ActionContext& c) {
    switch (a.need) {
        case Need::None: return true;
        case Need::Brain: return c.brain;
        case Need::Link: return c.link;
        case Need::Voices: return c.voices;
        case Need::Feedback: return c.feedback;
        case Need::Device: return c.device;
        case Need::Llm: return c.llm;
        case Need::Cloud: return c.cloud;
        case Need::OpenTalk: return c.openTalk;
    }
    return false;
}

}  // namespace toy::sim
