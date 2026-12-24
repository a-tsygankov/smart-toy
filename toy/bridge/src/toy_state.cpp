#include "toy/bridge/toy_state.hpp"

#include <algorithm>
#include <cstdint>
#include <sstream>
#include <vector>

#include "toy/brain/json.hpp"
#include "toy/brain/llm.hpp"  // isoUtcNow
#include "toy/brain/memory.hpp"  // isOver
#include "toy/brain/moment.hpp"
#include "toy/brain/practice.hpp"  // addDays
#include "toy/brain/text.hpp"

namespace toy::bridge {
namespace {
namespace json = brain::json;

constexpr const char* kFormat = "smart-toy-state";
constexpr int kVersion = 1;
constexpr size_t kMaxTalkBytes = 32 * 1024;  // four exchanges and a game
constexpr size_t kMaxTextChars = 600;  // of one fact or field: far more than the toy itself keeps

std::vector<std::string> linesOf(const std::string& text) {
    std::vector<std::string> v;
    std::istringstream in(text);
    for (std::string l; std::getline(in, l);)
        if (!l.empty()) v.push_back(std::move(l));
    return v;
}

// The value of the first "key=" line.
std::string valueOf(const std::string& text, const std::string& key) {
    for (const auto& l : linesOf(text))
        if (l.rfind(key + "=", 0) == 0) return l.substr(key.size() + 1);
    return "";
}

bool isTime(const std::string& t) { return t.size() == 16 && brain::addMinutes(t, 0) == t; }
bool isDay(const std::string& d) { return !d.empty() && brain::addDays(d, 0) == d; }

bool talkGoesOn(const std::string& talk, const std::string& now) {
    const int64_t away = brain::minutesBetween(valueOf(talk, "at"), now);
    return away >= 0 && away <= brain::IntroductionScenario::kTalkKeptMinutes;
}

std::string array(const std::string& text) {
    std::string o = "[";
    for (const auto& l : linesOf(text)) o += (o.size() > 1 ? ",\n    " : "\n    ") + json::quote(brain::toUtf8(brain::toU32(l)));
    return o + (o.size() > 1 ? "\n  ]" : "]");
}

// Lines back to one text. False if it is not a list of single lines.
bool textOf(const json::Value& v, std::string& out) {
    out.clear();
    if (v.isNull()) return true;
    if (!v.isArray()) return false;
    for (const auto& l : v.items()) {
        // toUtf8(toU32()) changes a text that is not valid UTF-8.
        if (!l.isString() || l.str().find_first_of("\r\n") != std::string::npos || l.str().find('\0') != std::string::npos ||
            brain::toUtf8(brain::toU32(l.str())) != l.str())
            return false;
        out += l.str() + "\n";
    }
    return true;
}

// Whether everything in the profile is something a toy could have saved.
std::string profileProblem(const brain::ChildProfile& p) {
    const auto tooLong = [](const std::string& s) { return brain::toU32(s).size() > kMaxTextChars; };
    const auto badDay = [](const std::string& d) { return !d.empty() && !isDay(d); };
    if (p.memories.size() > brain::ChildProfile::kMaxMemories)
        return "it has more than " + std::to_string(brain::ChildProfile::kMaxMemories) + " facts";
    if (p.about.size() > brain::aboutFields().size() * brain::ChildProfile::kMaxAboutList || p.games.size() > 64)
        return "it has more than a toy can keep";
    if (p.age < 0 || p.age > 120) return "the age is " + std::to_string(p.age);
    if (tooLong(p.childName) || tooLong(p.toyName) || tooLong(p.animal)) return "a name is too long";
    if (badDay(p.ageSet) || badDay(p.birthday)) return "a date about the age is unreadable";
    if (!p.lastTalk.empty() && !isTime(p.lastTalk)) return "the time of the last talk is unreadable";
    for (const auto& m : p.memories) {
        if (tooLong(m.text)) return "a fact is too long";
        if (badDay(m.day)) return "a fact has an unreadable date: " + m.day;
    }
    for (const auto& a : p.about)
        if (tooLong(a.text) || badDay(a.day)) return "something about the child is too long or has an unreadable date";
    for (const auto& g : p.games)
        if (g.times < 0 || badDay(g.day)) return "a game has an unreadable date";
    for (const auto& f : p.fresh)
        if (tooLong(f.text)) return "a line is too long";
    return "";
}

std::string number(const char* key, int64_t n) { return std::string(",\"") + key + "\":" + std::to_string(n); }

}  // namespace

std::string writeState(const ToyState& s) {
    const std::string talk = talkGoesOn(s.talk, s.at) ? s.talk : "";
    return std::string("{\n  \"format\": ") + json::quote(kFormat) + ",\n  \"version\": " + std::to_string(kVersion) +
           ",\n  \"at\": " + json::quote(s.at) + ",\n  \"saved\": " + json::quote(s.saved) + ",\n  \"origin\": " +
           json::quote(s.origin) + ",\n  \"build\": " + json::quote(s.build) + ",\n  \"profile\": " + array(s.profile) +
           ",\n  \"talk\": " + array(talk) + ",\n  \"marks\": " + array(s.marks) + "\n}\n";
}

bool readState(const std::string& text, ToyState& out, std::string& problem) {
    const auto no = [&problem](const std::string& why) {
        problem = why;
        return false;
    };
    if (text.size() > kMaxStateBytes) return no("The file is too big to be a saved toy.");
    json::Value v;
    // Some editors put a byte order mark in front.
    if (!json::parse(text.rfind("\xEF\xBB\xBF", 0) == 0 ? text.substr(3) : text, v) || v.getString("format") != kFormat)
        return no("This is not a saved toy.");
    if (!v["version"].isNumber() || v["version"].num() < 1) return no("This is not a saved toy.");
    if (v["version"].num() > kVersion) return no("This file was saved by a newer version of the toy. Update this one first.");
    ToyState s;
    s.at = v.getString("at");
    s.saved = v.getString("saved").substr(0, 40);
    s.origin = v.getString("origin").substr(0, 40);
    s.build = v.getString("build").substr(0, 40);
    if (!isTime(s.at)) return no("The file does not say when it was saved.");
    if (!textOf(v["profile"], s.profile) || !textOf(v["talk"], s.talk) || !textOf(v["marks"], s.marks))
        return no("The file is damaged.");
    auto p = brain::ChildProfile::parse(s.profile);
    for (auto& m : p.memories)
        if (m.topic != "concern" && !brain::isMemoryTopic(m.topic)) m.topic = "other";  // a newer toy's
    if (const std::string why = profileProblem(p); !why.empty()) return no("The file cannot be used: " + why + ".");
    // Through the toy's own reader: only what it understands goes on.
    if (!s.profile.empty()) s.profile = p.serialize();
    const auto marks = brain::FeedbackBook::parse(s.marks);
    if (marks.notes().size() > brain::FeedbackBook::kMaxNotes) return no("The file cannot be used: it has too many marks.");
    s.marks = marks.empty() ? "" : marks.serialize();
    if (s.talk.size() > kMaxTalkBytes || !isTime(valueOf(s.talk, "at"))) s.talk.clear();
    if (s.profile.empty() && s.marks.empty()) return no("There is nothing in this file.");
    out = std::move(s);
    return true;
}

bool moveTime(ToyState& s, const std::string& now) {
    int days = 0;
    if (!isTime(s.at) || !isTime(now) || !brain::daysApart(s.at, now, days)) return false;
    // A time keeps its distance to the minute, a day to the day.
    const auto time = [&](std::string& t) {
        const int64_t before = brain::minutesBetween(t, s.at);
        if (before >= 0) t = brain::addMinutes(now, -before);
    };
    const auto day = [days](std::string& d) {
        if (isDay(d)) d = brain::addDays(d, days);
    };
    if (!s.profile.empty()) {
        auto p = brain::ChildProfile::parse(s.profile);
        day(p.ageSet);
        time(p.lastTalk);
        for (auto& m : p.memories) {
            m.text = brain::moveDates(m.text, m.day, days);
            day(m.day);
        }
        for (auto& a : p.about) {
            a.text = brain::moveDates(a.text, a.day, days);
            day(a.day);
        }
        for (auto& g : p.games) day(g.day);
        for (auto& f : p.fresh) day(f.day);
        for (auto& h : p.practice.hard) {
            day(h.due);
            day(h.last);
        }
        // Counts of a month go with its middle; two may meet in one.
        std::vector<brain::MathsMonth> months;
        for (auto m : p.practice.months) {
            m.month = brain::addDays(m.month + "-15", days).substr(0, 7);
            const auto it = std::find_if(months.begin(), months.end(),
                                         [&m](const brain::MathsMonth& x) { return x.month == m.month && x.op == m.op; });
            if (it == months.end()) {
                months.push_back(m);
                continue;
            }
            it->alone += m.alone;
            it->helped += m.helped;
            it->told += m.told;
        }
        p.practice.months = std::move(months);
        s.profile = p.serialize();
    }
    if (std::string at = valueOf(s.talk, "at"); !at.empty()) {
        const std::string old = "at=" + at + "\n";
        time(at);
        s.talk.replace(s.talk.find(old), old.size(), "at=" + at + "\n");
    }
    auto marks = brain::FeedbackBook::parse(s.marks);
    for (auto& n : marks.notes()) day(n.day);
    if (!marks.empty()) s.marks = marks.serialize();
    s.at = now;
    return true;
}

std::string describeState(const ToyState& s, const std::string& now) {
    const auto p = brain::ChildProfile::parse(s.profile);
    int64_t games = 0;
    for (const auto& g : p.games) games += g.times;
    return "{\"child\":" + json::quote(p.childName) + ",\"toy\":" + json::quote(p.toyName) + number("age", p.age) +
           ",\"lang\":" + json::quote(brain::toString(p.lang)) + number("facts", static_cast<int64_t>(p.memories.size())) +
           number("about", static_cast<int64_t>(p.about.size())) + number("games", games) +
           number("marks", static_cast<int64_t>(brain::FeedbackBook::parse(s.marks).notes().size())) +
           ",\"talk\":" + (talkGoesOn(s.talk, now) ? "true" : "false") + ",\"at\":" + json::quote(s.at) +
           ",\"saved\":" + json::quote(s.saved) + ",\"origin\":" + json::quote(s.origin) +
           number("minutesAgo", brain::minutesBetween(s.at, now)) + "}";
}

// ------------------------------------------------------------------ a live toy
StateDesk::StateDesk(Host host) : host_(std::move(host)) {
    // A child, or a slip of the finger, can make the toy start over (ADR 0019).
    host_.scenario.setOnForget([this] {
        const std::string now = host_.scenario.now();
        keepCopy(now.size() >= 16 ? now : brain::isoUtcNow().substr(0, 16));
    });
}

bool StateDesk::keepCopy(const std::string& now) {
    std::string profile, had;
    host_.profile.load(profile);
    const auto p = brain::ChildProfile::parse(profile);
    const bool knows = p.introduced || !p.memories.empty() || !p.about.empty() || !p.games.empty();
    if (!knows && host_.before.load(had)) return true;
    if (profile.empty() && host_.feedback.empty()) return host_.before.clear();
    return host_.before.save(save(now));
}

void StateDesk::tidy(const std::string& now) {
    std::string text, problem;
    ToyState s;
    if (!host_.before.load(text)) return;
    int days = 0;
    if (!readState(text, s, problem) || !brain::daysApart(s.saved, now, days) || days > kUndoDays) host_.before.clear();
}

std::string StateDesk::save(const std::string& now) const {
    ToyState s;
    s.at = now.substr(0, 16);
    s.saved = brain::isoUtcNow();
    s.origin = host_.origin;
    s.build = host_.build;
    host_.profile.load(s.profile);
    host_.talk.load(s.talk);
    if (!host_.feedback.empty()) s.marks = host_.feedback.serialize();
    return writeState(s);
}

std::string StateDesk::put(const ToyState& s) {
    const auto keep = [](brain::ProfileStore& store, const std::string& text) {
        return text.empty() ? store.clear() : store.save(text);
    };
    if (!keep(host_.profile, s.profile) || !keep(host_.talk, s.talk) || !keep(host_.marks, s.marks))
        return "The toy could not save it. Is the disk full?";
    host_.feedback = brain::FeedbackBook::parse(s.marks);
    return "";
}

std::string StateDesk::load(const std::string& text, bool asIfNow, const std::string& now) {
    ToyState s, old;
    std::string problem;
    if (!readState(text, s, problem)) return problem;
    if (asIfNow && !moveTime(s, now.substr(0, 16))) return "The dates in this file could not be moved.";
    host_.profile.load(old.profile);
    host_.talk.load(old.talk);
    if (!host_.feedback.empty()) old.marks = host_.feedback.serialize();
    if (!keepCopy(now)) return "The toy could not keep a copy of itself first. Is the disk full?";
    if (const std::string why = put(s); !why.empty()) {
        put(old);
        return why;
    }
    return "";
}

std::string StateDesk::undo(const std::string& now) {
    std::string text, problem;
    ToyState s;
    if (!host_.before.load(text)) return "There is nothing to go back to.";
    if (!readState(text, s, problem)) return problem;
    ToyState old;
    host_.profile.load(old.profile);
    const std::string present = old.profile.empty() && host_.feedback.empty() ? "" : save(now);
    if (const std::string why = put(s); !why.empty()) return why;
    if (present.empty() || !host_.before.save(present)) host_.before.clear();
    return "";
}

std::string StateDesk::undoable(const std::string& now) const {
    std::string text, problem;
    ToyState s;
    return host_.before.load(text) && readState(text, s, problem) ? describeState(s, now) : "";
}

std::string StateDesk::stats(const std::string& now) const {
    std::string text;
    host_.profile.load(text);
    const auto p = brain::ChildProfile::parse(text);
    const std::string today = now.substr(0, 10);
    int real = 0, imagined = 0, past = 0, over = 0, kept = 0, concerns = 0, week = 0, fields = 0;
    std::string first;
    const auto seen = [&](const std::string& day) {
        if (isDay(day) && (first.empty() || day < first)) first = day;
        int days = 0;
        return isDay(day) && brain::daysApart(day, today, days) && days >= 0 && days < 7;
    };
    std::vector<std::pair<std::string, int>> topics;
    for (const auto& m : p.memories) {
        week += seen(m.day);
        if (m.topic == "concern") {
            ++concerns;
            continue;
        }
        kept += m.kept;
        if (m.past) ++past;
        else if (m.world != brain::World::Real) ++imagined;
        else if (brain::isOver(m, today)) ++over;
        else ++real;
        const auto it = std::find_if(topics.begin(), topics.end(), [&m](const auto& t) { return t.first == m.topic; });
        if (it == topics.end()) topics.emplace_back(m.topic, 1);
        else ++it->second;
    }
    for (const auto& a : p.about) week += seen(a.day);
    for (const auto& f : brain::aboutFields()) fields += !p.aboutOf(f.id).empty();
    std::stable_sort(topics.begin(), topics.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
    std::string byTopic, games;
    for (const auto& [topic, n] : topics) byTopic += (byTopic.empty() ? "[" : ",[") + json::quote(topic) + "," + std::to_string(n) + "]";
    auto played = p.games;
    std::stable_sort(played.begin(), played.end(), [](const auto& a, const auto& b) { return a.times > b.times; });
    for (const auto& g : played) games += (games.empty() ? "[" : ",[") + json::quote(g.id) + "," + std::to_string(g.times) + "]";
    int alone = 0, helped = 0, told = 0;
    for (const auto& m : p.practice.months) {
        alone += m.alone;
        helped += m.helped;
        told += m.told;
    }
    return "{\"since\":" + json::quote(first) + ",\"lastTalk\":" + json::quote(p.lastTalk) + number("facts", static_cast<int64_t>(p.memories.size())) +
           number("most", static_cast<int64_t>(brain::ChildProfile::kMaxMemories)) + number("real", real) + number("imagined", imagined) +
           number("past", past) + number("over", over) + number("kept", kept) + number("concerns", concerns) + number("week", week) +
           number("about", static_cast<int64_t>(p.about.size())) + number("fields", fields) +
           number("fieldsAll", static_cast<int64_t>(brain::aboutFields().size())) + ",\"topics\":[" + byTopic + "],\"games\":[" + games + "]" +
           number("sumsAlone", alone) + number("sumsHelped", helped) + number("sumsTold", told) +
           number("sumsWaiting", static_cast<int64_t>(p.practice.hard.size())) + number("marks", static_cast<int64_t>(host_.feedback.notes().size())) +
           number("bytes", static_cast<int64_t>(text.size())) + "}";
}

std::string StateDesk::command(const json::Value& m, const std::string& now, bool& changed) {
    const std::string what = m.getString("do"), text = m.getString("text");
    const bool asIfNow = m["asIfNow"].boolean();
    std::string problem, answer, about;
    changed = false;
    if (what == "save") {
        answer = save(now);
    } else if (what == "look") {
        ToyState s;
        if (readState(text, s, problem)) about = describeState(s, now);
    } else if (what == "load") {
        problem = load(text, asIfNow, now);
        changed = problem.empty();
    } else if (what == "undo") {
        problem = undo(now);
        changed = problem.empty();
    } else if (what == "undoable") {
        about = undoable(now);
    } else if (what == "stats") {
        about = stats(now);
    } else if (what == "forget") {
        host_.scenario.reset();
        changed = true;
    } else {
        problem = "unknown request " + what;
    }
    return std::string("\"ok\":") + (problem.empty() ? "true" : "false") + ",\"text\":" + json::quote(problem.empty() ? answer : problem) +
           ",\"about\":" + (about.empty() ? "null" : about);
}

}  // namespace toy::bridge
