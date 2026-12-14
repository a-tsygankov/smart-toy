#include "toy/brain/mood.hpp"

#include "toy/brain/introduction.hpp"
#include "toy/brain/text.hpp"
#include "toy/brain/understanding.hpp"

namespace toy::brain {

const char* toString(Mood m) {
    switch (m) {
        case Mood::Neutral: return "neutral";
        case Mood::Happy: return "happy";
        case Mood::Excited: return "excited";
        case Mood::Sad: return "sad";
        case Mood::Surprised: return "surprised";
        case Mood::Curious: return "curious";
        case Mood::Sleepy: return "sleepy";
        case Mood::Caring: return "caring";
    }
    return "?";
}

bool parseMood(const std::string& s, Mood& out) {
    for (int i = 0; i <= static_cast<int>(Mood::Caring); ++i) {
        if (s == toString(static_cast<Mood>(i))) {
            out = static_cast<Mood>(i);
            return true;
        }
    }
    return false;
}

namespace {

bool hasAny(const std::string& text, std::initializer_list<const char*> needles) {
    for (const char* n : needles)
        if (text.find(n) != std::string::npos) return true;
    return false;
}

}  // namespace

Mood guessMood(const Reply& r, const Understanding* u) {
    if (r.concern || (u && u->concern)) return Mood::Caring;
    if (u && u->mood) return *u->mood;
    if (u && u->correct) return *u->correct ? Mood::Excited : Mood::Curious;
    const std::string s = lower(r.say);
    if (hasAny(s, {"ого", "ух ты", "вау", "wow", "whoa"})) return Mood::Surprised;
    if (hasAny(s, {"жаль", "грустн", "ой-ой", "sorry", "sad", "oh no"})) return Mood::Caring;
    if (hasAny(s, {"спать", "спокойной ночи", "засыпа", "sleep", "good night", "yawn"})) return Mood::Sleepy;
    if (r.scene.kind == SceneKind::Celebrate) return Mood::Excited;
    // The last sentence decides: a question is curious, an exclamation happy.
    const size_t end = s.find_last_not_of(" \t\r\n\"»)");
    if (end != std::string::npos && s[end] == '?') return Mood::Curious;
    if (s.find('!') != std::string::npos) return Mood::Happy;
    return Mood::Neutral;
}

}  // namespace toy::brain
