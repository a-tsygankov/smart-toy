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
// "я девочка Маша" -> "Маша"; "Меня Машей зовут" -> "Маша";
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
// "almost six", "I'll be six" -> 5 (the age now). A number next to "мне",
// "лет", "years" or "I'm" wins over others ("у меня два брата и мне пять" -> 5).
std::optional<int> parseAge(const std::string& utterance);
// The number a child gives as an answer: "сто двадцать" -> 120, "минус пять" ->
// -5, "ну семь... нет, восемь" -> 8, "три плюс четыре будет семь" -> 7. The
// last number that is not part of the sum itself. Nothing for two numbers with
// "или" / "or", or for a fraction: better ask again than hear a wrong one.
std::optional<int> parseNumberAnswer(const std::string& utterance);

// Every whole number in what was said, each with its words [from, to). Splits
// "twenty-eight" in ws into two words.
struct SpokenNumber {
    int value;
    size_t from, to;
};
std::vector<SpokenNumber> spokenNumbers(std::vector<std::string>& ws);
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
// "не красный, а синий" -> blue (a colour after "не" / "not" is skipped);
// "как небо", "the colour of grass" -> light blue, green (by association,
// only when no colour word was said).
const Colour* parseColour(const std::string& utterance);

// The other language, if the child clearly answered in it (only letters of
// one script, at least two of them).
std::optional<Lang> detectLanguage(const std::string& utterance);

// Asks how a word is said in a language ("а как будет penguin по-русски?"):
// not a wish to speak it.
bool asksForWord(const std::string& utterance);

// "давай заново", "start over".
bool isRestartRequest(const std::string& utterance);
// "говори по-английски", "speak russian": the language asked for.
std::optional<Lang> languageRequest(const std::string& utterance);

// How sure the rules are about an answer (ADR 0006). Sure: act on it without
// asking an LLM. Guess: something was found, but other words are not
// explained, so an LLM should look when one is available. None: nothing usable.
enum class Certainty : uint8_t { None, Guess, Sure };
const char* toString(Certainty c);

// True when every word of the utterance is a word of `answer`, a lead-in
// phrase word ("меня", "зовут", "call"), a filler, a yes or no, or one of
// `extra`. "Я Маша" is explained by "Маша"; "я девочка Маша" is not.
bool explainedBy(const std::string& utterance, const std::string& answer,
                 std::initializer_list<const char*> extra = {});
// How sure the rules are of an age, a colour and an animal in this answer.
Certainty ageCertainty(const std::string& utterance);
Certainty colourCertainty(const std::string& utterance);
Certainty animalCertainty(const std::string& utterance);

// The child asks the toy something back ("а тебя как зовут?", "what's yours?").
bool isQuestionBack(const std::string& utterance);
// "не знаю", "не скажу", "I'm not telling": no answer, on purpose or not.
bool isNonAnswer(const std::string& utterance);
// "придумай сам", "you choose": the child wants the toy to pick its own name.
bool asksToyToChoose(const std::string& utterance);
// "хочу в туалет", "I need the potty": the child has to go somewhere.
bool isNeed(const std::string& utterance);
// The favourite animal: "у меня есть собака Шарик" -> "собака", "ну наверное
// лиса, а может волк" -> "лиса"; "" for non-answers, needs and questions back.
std::string parseAnimal(const std::string& utterance);
// A Russian name said in the instrumental back to its base form ("Машей" ->
// "Маша", "Пушистиком" -> "Пушистик", "Сергеем" -> "Сергей"); other words
// are returned unchanged.
std::string nominative(const std::string& word);

// Russian noun after a number: 1 год, 2 года, 5 лет.
const char* ruYears(int n);

// Small things a child says at any moment, whatever the toy just asked
// (ADR 0012). Only when they are the whole utterance: "привет, я Маша" is an
// answer. allowed: names that may be said along ("пока, Киса!").
enum class TalkAct : uint8_t {
    None,
    Repeat,       // "что?", "повтори", "не слышу", "say that again"
    Wait,         // "подожди", "сейчас", "hold on"
    Hello,        // "привет", "доброе утро"
    Bye,          // "пока", "мне пора"
    GoodNight,    // "спокойной ночи", "я пошла спать"
    Thanks,
    HowAreYou,    // "как дела?", "а как у тебя дела?"
    Love,         // "я тебя люблю"
    AskToyName,   // "как тебя зовут?"
    AskOwnName,   // "как меня зовут?"
};
const char* toString(TalkAct a);
TalkAct talkAct(const std::string& utterance, const std::string& allowed = "");

// A real question to the toy ("почему небо синее?", "ты умеешь летать?"), as
// opposed to an answer said unsurely.
bool asksQuestion(const std::string& utterance);
// The next part of a tale: "а дальше?", "продолжай", "ты же рассказывал про
// тучку", "and then?", "go on".
bool asksToGoOn(const std::string& utterance);
// A tale, or its next part.
bool asksForTale(const std::string& utterance);
// "может быть", "наверное", "maybe", "not sure".
bool isMaybe(const std::string& utterance);
// "потом", "не сейчас", "later".
bool isLater(const std::string& utterance);
// "сам выбери", "всё равно", "любую", "whatever you like".
bool leavesChoice(const std::string& utterance);

// How the child says they are: "хорошо", "не очень", "мне снился кошмар".
enum class Feeling : uint8_t { Unclear, Good, Bad };
Feeling parseFeeling(const std::string& utterance);

// The child's own age said along with something else ("меня зовут Маша, мне
// пять"): only right after "мне" / "I'm".
std::optional<int> ageClaim(const std::string& utterance);

}  // namespace toy::brain
