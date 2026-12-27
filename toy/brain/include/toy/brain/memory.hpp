// Finding the right memory, and filling the profile from talk (ADR 0017).
//
// The profile (profile.hpp) keeps hundreds of facts; a model sees about twenty
// of them each turn. relevantMemories() picks those that fit what is being
// talked about, in Russian and English and across the two ("собака", "собаку",
// "пёс" and "dog" meet), and fills the rest with the newest ones.
#pragma once

#include <optional>
#include <string>
#include <vector>

#include "toy/brain/profile.hpp"
#include "toy/brain/text.hpp"
#include "toy/brain/understanding.hpp"  // Exchange

namespace toy::brain {

// What the talk is about right now, the most important first.
struct RecallQuery {
    std::string said;     // the child's words
    std::string around;   // the toy's question, the last exchanges, the game
    bool imagining = false;  // a story or pretend play is running
    std::string today = {};  // "2026-12-24": what is over by then waits to be asked about
};

constexpr size_t kMemoriesShown = 20;

// How long a feeling or an illness counts as how the child is now, and a plan
// without a date as still to come: a month, or a year when it names a season, a
// birthday or the like.
constexpr int kFeelingDays = 7;
constexpr int kPlanDays = 30;
constexpr int kFarPlanDays = 365;
// It was so when it was said, but its time has passed by today: a feeling of
// last week, a plan whose day is gone. The toy keeps it and finds it when the
// talk is about it, and does not bring it up by itself. Worked out from the day
// it was said; nothing is written. False for what a grown-up kept.
bool isOver(const Memory& m, const std::string& today);

// Indexes into profile.memories, best first, at most max. Never a concern.
// What is no longer true, and what is not real, comes only when the talk is
// about it (or, for the imaginary, a couple of the newest). onlyMatching:
// leave out the ones that are merely new.
std::vector<size_t> relevantMemories(const ChildProfile& p, const RecallQuery& q, size_t max = kMemoriesShown,
                                     bool onlyMatching = false);

// "2026-12-20 pets: Есть собака Рекс.", "2026-12-20 pretend, pets: ...",
// "2026-12-20 no longer true, pets: ...": a memory as a model reads it.
// With today, "2026-12-01 over, plans: ..." when its time has passed.
std::string describeMemory(const Memory& m, const std::string& today = {});

// Whether two words are likely forms of one ("собака", "собаку"). Match keys.
bool sameWord(const std::u32string& a, const std::u32string& b);

// Games whose answers are made up: what is said in them is not about the
// child's real life unless a model says so. Kinds as in GameState::kind.
bool isImagining(const std::string& gameKind);
// The world such a game plays in (Pretend or Story).
World worldOf(const std::string& gameKind);

// Offline: "моя любимая еда — пицца", "I want to be a doctor when I grow up",
// "я боюсь темноты". Only plain statements about the child.
// A saved fact said to the child it is about: "У него есть кот" -> "У тебя есть
// кот", "Любит кашу" -> "Ты любишь кашу", "Has a cat" -> "You have a cat".
// "" when that cannot be told by its words, such as "Его брат в школе".
std::string toldToChild(const std::string& fact, const std::string& childName, Lang lang);
// A first letter in capitals, the rest as it is.
std::string upperFirst(const std::string& s);

std::vector<About> aboutFromWords(const std::string& utterance);

// "Тири заболел", "my dog is sick", "Тири выздоровел": a pet of the child's
// (one the toy knows, or "мой кот") that is ill or well again. Never a person:
// their health is not written down.
struct PetHealth {
    bool ill = false;
    std::string text;               // "Кот Тири заболел." ("" when well again)
    std::vector<std::string> pet;   // the words it goes by, as match keys
};
std::optional<PetHealth> petHealth(const ChildProfile& p, const std::string& utterance);
// Whether a memory says that this pet is ill (any pet when the list is empty).
bool saysIll(const Memory& m, const std::vector<std::string>& pet = {});
// "Болел на прошлой неделе", "Бабушка заболела": models save it now and then,
// though they are told not to. Not about a pet.
bool tellsPersonsIllness(const ChildProfile& p, const std::string& fact);

// Offline: the child asks what the toy remembers ("ты помнишь, как зовут мою
// собаку?", "do you remember my dog?").
bool asksMemory(const std::string& utterance);

// The child asks about their own life ("do you remember my dinosaur?") and
// nothing in the profile or in this talk is about that. Careful: false when
// the question names nothing, or when anything might be the answer.
bool nothingKnownAbout(const ChildProfile& p, const std::vector<Exchange>& recent, const std::string& question);
// A reply to such a question that says the toy remembers ("Yes, I remember
// Rex!") although no known fact is in it. Small models do that.
bool claimsUnknownMemory(const ChildProfile& p, const std::vector<Exchange>& recent, const std::string& question,
                         const std::string& reply);

// What a deleted fact leaves behind, so that the toy does not learn it again
// from the same words: a number, not the words. The parent app counts the same
// way (web/public/parent/model.js).
std::string factPrint(const std::string& text);

}  // namespace toy::brain
