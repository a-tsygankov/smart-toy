// What the toy remembers about the child after the introduction.
#pragma once

#include <string>
#include <vector>

#include "toy/brain/text.hpp"

namespace toy::brain {

// Something the child told the toy that is worth remembering ("Has a toy
// dinosaur called Rex"), picked out by the LLM, or a concern the child raised
// (topic "concern", the child's own words) for a grown-up to look at.
struct Memory {
    std::string day;    // "2026-12-14" (when it was said)
    std::string topic;  // one of memoryTopics(), or "concern"
    std::string text;   // one short sentence, in the language it was said in
};

// A line a model wrote ahead of time for this child, waiting to be said once
// (wording.hpp, ADR 0012).
struct FreshLine {
    std::string id;     // freshName(): "hello_morning"
    Lang lang = Lang::Ru;
    std::string day;    // when it was written
    std::string text;
};

// family, friends, pets, likes, dislikes, activities, plans, feelings, other
const std::vector<const char*>& memoryTopics();
bool isMemoryTopic(const std::string& topic);

struct ChildProfile {
    Lang lang = Lang::Ru;
    std::string childName;   // "Маша"
    std::string toyName;     // the nickname the child gave the toy: "Пушок"
    int age = 0;             // 0: unknown
    std::string ageSet;      // the day the age was said ("2026-12-14"), so it can grow up
    std::string bandOverride;  // an age band a grown-up pinned ("3-4"), or "" (age.hpp)
    std::string colourId;    // nlu.hpp colour id: "blue"
    std::string animal;      // free answer, as said: "котики"
    bool introduced = false; // the whole introduction was finished once
    // Set by a grown-up in the parent app, never asked of the child.
    std::string birthday;    // "2021-05-17" (or ""): the age follows it when set
    // Topics the toy must not bring up ("смерть", "dinosaurs"), for the whole
    // family: they survive "start over" like the grown-up's marks.
    std::vector<std::string> avoidTopics;
    std::string lastTalk;    // "2026-12-23T08:10", local: when the child last spoke (to within minutes)
    std::vector<FreshLine> fresh;  // oldest first, at most kMaxFresh
    static constexpr size_t kMaxFresh = 24;
    std::vector<Memory> memories;  // oldest first, at most kMaxMemories

    static constexpr size_t kMaxMemories = 60;
    static constexpr size_t kMaxAvoidTopics = 20;

    // Adds a memory unless the same (or a near copy) is already known. When
    // full, the oldest non-concern memory goes. Returns true if added.
    bool remember(const Memory& m);

    // Line-based "key=value" UTF-8 text, stable across versions (unknown keys ignored).
    std::string serialize() const;
    static ChildProfile parse(const std::string& text);
};

// Where the profile lives. The simulator and the boards keep it in HAL Storage;
// the house keeps it in its database.
class ProfileStore {
public:
    virtual ~ProfileStore() = default;
    virtual bool load(std::string& text) = 0;
    virtual bool save(const std::string& text) = 0;
    virtual bool clear() = 0;
};

class MemoryProfileStore : public ProfileStore {
public:
    bool load(std::string& text) override {
        if (text_.empty()) return false;
        text = text_;
        return true;
    }
    bool save(const std::string& text) override {
        text_ = text;
        return true;
    }
    bool clear() override {
        text_.clear();
        return true;
    }

private:
    std::string text_;
};

}  // namespace toy::brain
