// What the child meant: the result of analysing one transcribed turn.
//
// An Understander (an LLM chain, see llm.hpp) turns the child's words plus
// the conversation context into an Understanding. The scenario stays in charge
// of the flow: it takes the facts and intent from here, checks them, and falls
// back to its own rule-based parsers (nlu.hpp) for anything missing. With no
// Understander, or when it fails, the toy behaves exactly as the offline
// script.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "toy/brain/age.hpp"
#include "toy/brain/feedback.hpp"
#include "toy/brain/mood.hpp"
#include "toy/brain/nlu.hpp"
#include "toy/brain/profile.hpp"
#include "toy/brain/text.hpp"

namespace toy::brain {

enum class Intent : uint8_t {
    Answer,        // answers the question that was asked
    Yes,           // agrees / confirms
    No,            // disagrees, possibly with a correction in the facts
    Restart,       // wants to start the introduction over
    SwitchLang,    // asks the toy to speak another language (see Understanding::lang)
    Chat,          // says something else (a story, a question, off topic)
    Unclear,       // nothing usable
};

const char* toString(Intent i);
bool parseIntent(const std::string& s, Intent& out);

// What the child asks the toy to do after the introduction (companion.hpp).
// Word games (companion.hpp wordGames()): Eat «съедобное — несъедобное»,
// Silly «бывает — не бывает», Rhyme «доскажи словечко», Babies «чей малыш»,
// Opposites «скажи наоборот», Diminutive «назови ласково», Plural «один —
// много», Colour «какого цвета»; phase 2: Story «сказка с вопросами»,
// Pretend «понарошку», Choose «что лучше», WhatIf «что было бы, если»,
// Build «сочиним сказку»; phase 3: Chain «слова по цепочке», Cities
// «Города», Three «назови три», Picnic «я беру в поход»; phase 4: Odd «что
// лишнее», Quiz «викторина», Sounds «слово на звук», Maths «посчитаем»;
// the held games: Twenty «двадцать вопросов» (the toy guesses), AskMe
// «спроси и угадай» (the child asks), Rule «тайное правило», Spell «как пишется».
enum class Activity : uint8_t {
    None, Joke, Play, Riddle, Number, Animal, Stop,
    Eat, Silly, Rhyme, Babies, Opposites, Diminutive, Plural, Colour,
    Story, Pretend, Choose, WhatIf, Build,
    Chain, Cities, Three, Picnic,
    Odd, Quiz, Sounds, Maths,
    Sing, GuessTune,  // songs (songs.hpp): sing anything, guess the toy's tune
    Twenty, AskMe, Rule, Spell,
    ShowMe, Copy, Freeze,  // movement (phase 5): «покажи носик», «повторяй за мной», «замри»
    Homework              // help with a sum from school (homework.hpp)
};
const char* toString(Activity a);
bool parseActivity(const std::string& s, Activity& out);

// What the child wants to do with the game itself (ADR 0013): lead it ("моя
// очередь, я загадаю"), hand it back ("теперь ты"), another item, a different
// game, harder, easier, a hint, or a rule of their own.
enum class Wish : uint8_t { None, Lead, ToyLeads, Another, Other, Harder, Easier, Hint, OwnRule };
const char* toString(Wish w);
bool parseWish(const std::string& s, Wish& out);

// One line of recent conversation. Only the last few are kept, for half a day.
struct Exchange {
    std::string child;
    std::string toy;
};

// What the analyser is told about the moment.
struct DialogueContext {
    std::string step;          // Step name: "ask_age", "done", ...
    std::string question;      // what the toy just asked ("" in free talk)
    std::string pending;       // name or nickname waiting for a yes/no
    Lang lang = Lang::Ru;
    ChildProfile profile;      // what is known so far
    std::vector<Exchange> recent;  // last few exchanges, oldest first
    // A game in progress (companion.hpp): "riddle", "number", "animal" or "".
    std::string gameKind;
    std::string gameQuestion;  // what the toy asked
    std::string gameAnswer;    // expected answer, for judging (never said early)
    std::string gameNote;      // where the game is, for the model ("the child is asking their riddle now")
    std::string gameRules;     // rules the child made up for this game, in their words
    // How to talk to this child (age.hpp) and what a grown-up asked the toy
    // not to say again (feedback.hpp: active notes for this child, newest first).
    AgeBand band = AgeBand::ThreeFour;
    int age = 0;               // today's age, 0 if unknown
    std::string today;         // "2026-12-24", or "" if the host has no clock
    std::vector<FeedbackNote> notes;
    // "Wednesday morning, 08:10" (moment.hpp), or "" if the host has no clock.
    std::string moment;
    // Something the toy does not know yet and may ask about now, in English
    // ("favourite food"), or "".
    std::string couldAsk;
};

// A line the scenario would like in fresh words (ADR 0012): which one, what it
// is for, and how many.
struct LineOrder {
    std::string id;    // freshName() in wording.hpp: "hello_morning"
    std::string what;  // for the prompt, in English
    int count = 1;
};
struct WrittenLine {
    std::string id;
    std::string text;  // not checked yet: the scenario does that
};

struct Understanding {
    Intent intent = Intent::Unclear;
    // Facts the child just gave (empty / nullopt: not given in this turn).
    std::string childName;
    std::string toyName;
    std::optional<int> age;
    std::string colourId;  // one of colours()[i].id
    std::string animal;
    std::optional<Lang> lang;  // the language asked for (SwitchLang) or spoken
    // A short, warm reaction to what the child said, already safety-checked;
    // in free talk (step done) the whole reply. May be empty.
    std::string reaction;
    // The child said something a grown-up should hear about (hurt, scared,
    // someone being unkind). The toy answers gently and logs it.
    bool concern = false;
    // After the introduction: a joke, a game, or stop the game.
    Activity activity = Activity::None;
    // What the child wants to do with the game; with Lead, activity names what
    // the child will ask or tell (a riddle, a joke, ...).
    Wish wish = Wish::None;
    // During a game: whether the child's answer is right (nullopt: not an answer).
    std::optional<bool> correct;
    // New things worth remembering from this turn (day left empty; the
    // scenario dates them). At most three, already safety-checked.
    std::vector<Memory> memories;
    // The profile's fields that fill up in talk (aboutFields()), and what the
    // toy remembered that is not true any more (ADR 0017).
    std::vector<About> about;
    std::vector<Memory> outdated;
    // How the toy should feel saying the reaction (its face); nullopt: not given.
    std::optional<Mood> mood;
    // Where this came from, for logs: "groq/openai/gpt-oss-20b".
    std::string source;
    // Why there is no reaction, for diagnosis: "the model gave none", "dropped:
    // ..." (a safety or age check, or a line a grown-up marked). "" when there is one.
    std::string noReaction;
};

class Understander {
public:
    virtual ~Understander() = default;
    virtual const char* name() const = 0;
    // Blocks for up to the implementation's time budget. nullopt: offline,
    // every provider failed, or the answer did not pass the checks.
    virtual std::optional<Understanding> understand(const DialogueContext& ctx, const std::string& utterance) = 0;
    // Writes lines ahead of time, for later: nobody is waiting, so it may be
    // slow and may return nothing. Must not hold up understand().
    virtual std::vector<WrittenLine> write(const DialogueContext&, const std::vector<LineOrder>&) { return {}; }
    // What went wrong in the last understand() that gave nothing, for logs:
    // "groq is rate-limited; gemini did not answer (timeout)".
    virtual std::string lastProblem() const { return ""; }
};

}  // namespace toy::brain
