// The toy's state as one file: saved from one toy, read by another (ADR 0019,
// docs/protocols/toy-state-v1.md). What it holds is what the toy keeps about the
// child: the profile with every memory, game and date, the talk of the moment
// and the grown-up's marks. No files and no clock here: the host gives the time.
#pragma once

#include <cstddef>
#include <string>

#include "toy/brain/feedback.hpp"
#include "toy/brain/introduction.hpp"
#include "toy/brain/json.hpp"
#include "toy/brain/profile.hpp"

namespace toy::bridge {

struct ToyState {
    std::string at;      // the toy's local time when it was saved, "2026-12-24T12:05"
    std::string saved;   // real UTC time ("" when unknown)
    std::string origin;  // "web", "desktop", "story"
    std::string build;
    // As kept under brain.profile, brain.talk and brain.feedback.
    std::string profile, talk, marks;
};

constexpr size_t kMaxStateBytes = 900 * 1024;

// The file. A talk too old to go on with at `at` is left out.
std::string writeState(const ToyState& s);
// Reads one and checks all of it. False with a sentence for a person when it
// is no such file, or something in it cannot be right; out is then untouched.
bool readState(const std::string& text, ToyState& out, std::string& problem);
// Moves every date so that the state looks saved at `now`: "three days ago"
// stays three days ago. Birthdays stay. False if a time is unreadable.
bool moveTime(ToyState& s, const std::string& now);
// What is in it, for a person to decide, as JSON: child, toy, age, lang,
// facts, about, games, marks, talk (the last exchanges will go on at `now`),
// at, saved, origin, minutesAgo (-1: from later than now).
std::string describeState(const ToyState& s, const std::string& now);

// A live toy: saves its state, takes another one, and gives the earlier one back.
class StateDesk {
public:
    struct Host {
        brain::IntroductionScenario& scenario;
        brain::FeedbackBook& feedback;
        brain::ProfileStore& profile;
        brain::ProfileStore& talk;
        brain::ProfileStore& marks;
        brain::ProfileStore& before;  // the toy as it was before an import or a "start over", for undo()
        std::string origin, build;
    };
    // How long undo() stays possible.
    static constexpr int kUndoDays = 7;

    explicit StateDesk(Host host);
    ~StateDesk() { host_.scenario.setOnForget({}); }
    StateDesk(const StateDesk&) = delete;
    StateDesk& operator=(const StateDesk&) = delete;

    // Call once the clock is known: drops an old copy kept for undo().
    void tidy(const std::string& now);
    std::string save(const std::string& now) const;
    // Replaces everything the toy knows. "" when done, else why not, and then
    // nothing has changed. The host then makes the toy begin again.
    std::string load(const std::string& text, bool asIfNow, const std::string& now);
    // The toy as it was before the last load() or before it forgot the child;
    // the present one is kept in its place, so this can be undone too. "" when done.
    std::string undo(const std::string& now);
    // describeState() of that toy, or "" when there is none.
    std::string undoable(const std::string& now) const;
    // What the toy knows, in numbers, as JSON (docs/protocols/toy-state-v1.md).
    std::string stats(const std::string& now) const;
    // What a page asks: do = save, look (what is in this file), load, undo,
    // undoable, stats, forget (start over: the page has asked the person); text = the file; asIfNow. Returns the fields of the answer:
    // "ok":…,"text":…(the file, or why not),"about":…(describeState, or null).
    // changed: the toy is to begin again.
    std::string command(const brain::json::Value& m, const std::string& now, bool& changed);

private:
    std::string put(const ToyState& s);
    // Keeps the present toy for undo(). A toy that has only just met somebody
    // does not push out a copy that knows more. False when it cannot be kept.
    bool keepCopy(const std::string& now);
    Host host_;
};

}  // namespace toy::bridge
