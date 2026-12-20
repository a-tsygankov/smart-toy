// Talking to the child's age (ADR 0003): one table of age bands that the
// prompt, the reply check and the choice of jokes and games all read, so
// "what is right for a five-year-old" lives in one place.
//
// Bands: 2, 3-4, 5-6, 7-8, 9-10+. Unknown age uses 3-4. A grown-up can pin a
// band (ChildProfile::bandOverride) whatever the age says. Bands change style
// and difficulty only; the safety checks are the same for every band, and
// young bands get a few more words refused (scary or sad ones).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "toy/brain/profile.hpp"

namespace toy::brain {

enum class AgeBand : uint8_t { Two, ThreeFour, FiveSix, SevenEight, NinePlus };

// "2", "3-4", "5-6", "7-8", "9-10"
const char* toString(AgeBand b);
bool parseAgeBand(const std::string& s, AgeBand& out);
const std::vector<AgeBand>& allAgeBands();

// 0 (unknown) -> 3-4; 1-2 -> 2; 11 and up -> 9-10.
AgeBand bandForAge(int age);

struct BandRules {
    AgeBand band;
    int minAge, maxAge;           // ages the band covers
    size_t maxSentences;          // in one reply (a model's joke may use two)
    size_t maxWords;              // per sentence
    size_t maxLongWords;          // per reply; "long" = longWordSyllables or more
    size_t longWordSyllablesRu, longWordSyllablesEn;
    bool youngWords;              // refuse the young-band word list (scary, sad)
    int numberMax;                // guess the number: 1..numberMax
    int numberTries;              // guesses before the toy tells the number
    int animalClues;              // clues in "guess the animal" (easiest are kept)
    const char* style;            // how to talk, for the prompt (English)
    const char* jokes;            // what kind of joke, for the prompt
    const char* exampleRu;        // a good reply at this age
    const char* exampleEn;
};

const BandRules& rules(AgeBand b);

// Rounds in one go of a word game before the toy asks "ещё?" (games plan §2):
// 3, 5, 6, 8, 10 from the youngest band up.
int gameRounds(AgeBand b);

// What the toy brings up when the child does not lead, for the prompt (games
// plan §5). English, like the rest of the prompt.
struct BandTopics {
    const char* offer;  // topics to offer, with a sample question
    const char* avoid;  // topics to steer away from
};
const BandTopics& topics(AgeBand b);

// The child's age today: from the birthday a grown-up set when there is one,
// else the stored age plus whole years since it was said (ChildProfile::ageSet).
// today: "2026-12-14"; empty or unknown dates keep the stored age.
int currentAge(const ChildProfile& p, const std::string& today);
// The band to talk in: the grown-up's pinned band, else the one for the age.
AgeBand bandFor(const ChildProfile& p, const std::string& today);

// Today is the child's birthday (month and day of ChildProfile::birthday).
bool isBirthday(const ChildProfile& p, const std::string& today);

// Whole years from one "YYYY-MM-DD" day to another (0 if either is unreadable).
int yearsBetween(const std::string& from, const std::string& to);

// Vowel groups in a word: a syllable count good enough for "is this a long word".
size_t syllables(const std::string& word);

}  // namespace toy::brain
