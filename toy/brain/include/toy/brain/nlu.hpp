// Understanding a child's short answers in Russian or English.
//
// Rule-based on purpose: the answers in the introduction are short and the
// vocabulary is small, so rules are predictable, testable and run anywhere
// (ESP32 included). Every parser accepts both languages, because children mix
// them ("мой любимый цвет pink").
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "toy/brain/text.hpp"

namespace toy::brain {

enum class YesNo : uint8_t { Unclear, Yes, No };

YesNo parseYesNo(const std::string& utterance);

// Names tell whose they are: "меня зовут X" / "my name is X" is the child,
// "тебя зовут Y" / "your name is Y" is the toy, and a bare name or "зовут X"
// belongs to whoever was asked about. Interjections and greetings ("Ку-ку",
// "привет", "peekaboo") are never names.
//
// The child's name: "Меня зовут Маша" -> "Маша"; "my name is sam" -> "Sam";
// "меня зовут Андрюша, а тебя зовут Киса" -> "Андрюша". Empty if none.
std::string parseName(const std::string& utterance);
// The toy's name: "Я назову тебя Пушок" -> "Пушок"; "let's call you Mister
// Fluffy" -> "Mister Fluffy"; "меня зовут Андрюша" -> "" (that is the child).
std::string parseNickname(const std::string& utterance);
// Names said with an explicit owner, for corrections and asides at any step:
// "Меня зовут Андрюша, а тебя зовут Киса?" -> child "Андрюша", toy "Киса";
// "Андрюша меня зовут" -> child "Андрюша"; "давай звать тебя Пушок" -> toy
// "Пушок". A bare name claims nothing, and so does a weak "я ..." / "I'm ..."
// ("я люблю котиков" is not a name). The first claim of each kind counts.
struct NameClaims {
    std::string child;
    std::string toy;
};
NameClaims parseNameClaims(const std::string& utterance);
// "мне пять лет", "five and a half", "5" -> 5; "почти шесть", "шестой год",
// "almost six" -> 5 (the age now).
std::optional<int> parseAge(const std::string& utterance);
// Free answer for "favourite animal": drops "я люблю" / "I like" and fillers.
std::string parseFreeAnswer(const std::string& utterance);

struct Colour {
    const char* id;      // stable id stored in the profile: "blue"
    uint32_t rgb;        // shown on the display
    const char* ru;      // "синий"
    const char* ruPlural;  // "синие" (for "мои глаза теперь синие")
    const char* en;      // "blue"
};

const std::vector<Colour>& colours();
const Colour* findColour(const std::string& id);
const Colour* parseColour(const std::string& utterance);

// The other language, if the child clearly answered in it (only letters of
// one script, at least two of them).
std::optional<Lang> detectLanguage(const std::string& utterance);

// "давай заново", "start over".
bool isRestartRequest(const std::string& utterance);
// "говори по-английски", "speak russian": the language asked for.
std::optional<Lang> languageRequest(const std::string& utterance);

// Russian noun after a number: 1 год, 2 года, 5 лет.
const char* ruYears(int n);

}  // namespace toy::brain
