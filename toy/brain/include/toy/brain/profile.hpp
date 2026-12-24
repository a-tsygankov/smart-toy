// What the toy remembers about the child after the introduction.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "toy/brain/practice.hpp"
#include "toy/brain/text.hpp"

namespace toy::brain {

// Where a fact is true (ADR 0017). "My dinosaur flew to the moon" is worth
// remembering, but not as something that happened.
//   Real:    the child's life, as the child tells it.
//   Pretend: a role or a make-believe game ("I am the doctor").
//   Story:   a tale the child and the toy tell or make up.
//   Dream:   the child dreamt it.
//   Unsure:  it could be either ("a dragon lives in our cellar").
enum class World : uint8_t { Real, Pretend, Story, Dream, Unsure };
const char* toString(World w);
bool parseWorld(const std::string& s, World& out);

// Something the child told the toy that is worth remembering ("Has a toy
// dinosaur called Rex"), picked out by the LLM, or a concern the child raised
// (topic "concern", the child's own words) for a grown-up to look at.
struct Memory {
    std::string day;    // "2026-12-14" (when it was said)
    std::string topic;  // one of memoryTopics(), or "concern"
    std::string text;   // one short sentence, in the language it was said in
    World world = World::Real;
    bool kept = false;  // a grown-up confirmed it: never replaced or dropped
    bool past = false;  // was true, is not any more
};

// The part of the profile that fills up in talk and games, not in the
// introduction: favourites, people, plans. Always about real life.
struct AboutField {
    const char* id;     // "fav_food"
    const char* what;   // for a model and a grown-up: "favourite food"
    bool list;          // several values (pets) or one that replaces the last
    bool ask;           // the toy may ask about it when the talk allows
};
const std::vector<AboutField>& aboutFields();
const AboutField* findAboutField(const std::string& id);
struct About {
    std::string id;
    std::string text;   // a few words: "пицца", "собака Рекс"
    std::string day = {};
    bool kept = false;  // set by a grown-up: the toy does not change it
};

// How often a game was played ("riddle", "story"; GameState::kind).
struct GamePlayed {
    std::string id;
    int times = 0;
    std::string day;    // the last time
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
    std::vector<About> about;      // oldest first; aboutFields()
    std::vector<GamePlayed> games;
    Practice practice;             // how the sums went (ADR 0018)
    // Set by a grown-up and not to be changed by talk: "child_name", "age",
    // "toy_name", "colour", "animal".
    std::vector<std::string> locked;
    // factPrint() of facts a grown-up deleted: not learned again.
    std::vector<std::string> forgotten;

    static constexpr size_t kMaxMemories = 300;
    static constexpr size_t kMaxAboutList = 6;   // values of one list field
    static constexpr size_t kMaxForgotten = 200;
    static constexpr size_t kMaxAvoidTopics = 20;

    // Adds a memory unless the same (or a near copy) is already known or a
    // grown-up deleted it. When full, what is no longer true goes first, then
    // the oldest imaginary, then the oldest real one; what a grown-up kept and
    // concerns go last. Returns true if something changed.
    bool remember(const Memory& m);
    // The fact is not true any more: kept, but marked so. An imaginary one is
    // dropped. False if unknown, kept by a grown-up, or a concern.
    bool outdate(const Memory& m);
    // Sets a field, or adds to a list one. False if nothing changed or a
    // grown-up set it.
    bool tell(const About& a);
    // Values of a field, oldest first.
    std::vector<std::string> aboutOf(const std::string& id) const;
    void played(const std::string& game, const std::string& day);
    // The games played most, at least twice each.
    std::vector<std::string> likedGames(size_t max) const;
    bool isLocked(const std::string& key) const;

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
