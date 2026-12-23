#include "toy/bridge/diagnostics.hpp"

#include <cstdio>

#include "toy/brain/json.hpp"

namespace toy::bridge {

namespace json = brain::json;

namespace {

class Object {
public:
    Object& raw(const char* k, const std::string& v) {
        if (s_.size() > 1) s_ += ",";
        s_ += json::quote(k) + ":" + v;
        return *this;
    }
    Object& add(const char* k, const std::string& v) { return raw(k, json::quote(v)); }
    Object& flag(const char* k, bool v) { return raw(k, v ? "true" : "false"); }
    Object& num(const char* k, double v) {
        char buf[32];
        std::snprintf(buf, sizeof buf, "%.6g", v);
        return raw(k, buf);
    }
    std::string str() const { return s_ + "}"; }

private:
    std::string s_ = "{";
};

}  // namespace

std::string profileJson(const brain::ChildProfile& p, const std::string& band) {
    std::string memories = "[", avoid = "[";
    int concerns = 0;
    for (const auto& m : p.memories) {
        if (m.topic == "concern") {
            ++concerns;
            continue;
        }
        if (memories.size() > 1) memories += ",";
        memories += Object().add("day", m.day).add("topic", m.topic).add("text", m.text).add("world", brain::toString(m.world))
                        .flag("past", m.past).flag("kept", m.kept).str();
    }
    for (const auto& a : p.avoidTopics) avoid += (avoid.size() > 1 ? "," : "") + json::quote(a);
    std::string about = "[", games = "[";
    for (const auto& a : p.about)
        about += (about.size() > 1 ? "," : "") + Object().add("field", a.id).add("text", a.text).add("day", a.day).flag("kept", a.kept).str();
    for (const auto& g : p.games)
        games += (games.size() > 1 ? "," : "") + Object().add("game", g.id).num("times", g.times).add("day", g.day).str();
    return Object()
        .add("lang", brain::toString(p.lang))
        .add("child", p.childName)
        .add("toy", p.toyName)
        .num("age", p.age)
        .add("ageSet", p.ageSet)
        .add("birthday", p.birthday)
        .add("band", band)
        .add("bandOverride", p.bandOverride)
        .add("colour", p.colourId)
        .add("animal", p.animal)
        .flag("introduced", p.introduced)
        .raw("avoid", avoid + "]")
        .raw("about", about + "]")
        .raw("games", games + "]")
        .raw("memories", memories + "]")
        .num("concerns", concerns)
        .str();
}

std::string coreJson(const core::CoreStatus& s, const hal::PowerStatus& power, const hal::DisplayInfo& display) {
    return Object()
        .add("mode", core::toString(s.mode))
        .flag("muted", s.muted)
        .flag("shutterClosed", s.shutterClosed)
        .flag("motorEnabled", s.motorEnabled)
        .flag("awaitingAnswer", s.awaitingAnswer)
        .num("turns", s.turns)
        .num("replies", s.replies)
        .num("capturedSamples", s.capturedSamples)
        .num("hearLevel", static_cast<double>(s.hearLevel))
        .flag("handsFree", s.handsFree)
        .num("handsFreeWindows", s.handsFreeWindows)
        .num("handsFreeSilent", s.handsFreeSilent)
        .num("framesDrawn", static_cast<double>(s.framesDrawn))
        .add("face", core::toString(s.face))
        .add("mood", core::toString(s.mood))
        .raw("display", Object().num("width", display.width).num("height", display.height)
                            .flag("round", display.shape == hal::DisplayShape::Round).str())
        .raw("power", Object().num("battery", power.batteryPercent).flag("charging", power.charging)
                          .num("temperatureC", static_cast<double>(power.temperatureC)).str())
        .str();
}

}  // namespace toy::bridge
