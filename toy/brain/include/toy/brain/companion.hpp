// What the toy does with a child it already knows: jokes, games and talk.
//
// Runs after the introduction. Games keep their own state here, so they work
// the same offline (keyword rules, built-in riddles and jokes) and online (the
// LLM names the activity the child asked for, judges answers loosely and may
// write a fresh joke; see Understanding::activity and ::correct).
//
// Games: riddles (загадки), guess my number 1-10, guess the animal from
// clues. "хватит" / "stop" ends a game; "не знаю" / "I give up" reveals the
// answer.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "toy/brain/text.hpp"
#include "toy/brain/understanding.hpp"

namespace toy::brain {

// Offline: what the child asks for ("расскажи шутку" -> Joke). choosing: the
// toy has just offered games, so a bare "загадки" or "число" picks one.
Activity activityRequest(const std::string& utterance, bool choosing = false);
// "не знаю", "сдаюсь", "I give up", "tell me".
bool givesUp(const std::string& utterance);

struct Riddle {
    const char* question;
    const char* answer;              // said when revealed
    std::vector<const char*> stems;  // accepted answers, matched as word prefixes
    const char* hint;
};
const std::vector<Riddle>& riddles(Lang lang);

struct AnimalPuzzle {
    const char* answer;
    std::vector<const char*> stems;
    std::vector<const char*> clues;  // easiest last
};
const std::vector<AnimalPuzzle>& animalPuzzles(Lang lang);

const std::vector<const char*>& jokes(Lang lang);

// What the toy says, before the scenario adds colours and language.
struct CompanionReply {
    std::string say;
    bool expectAnswer = false;
    enum class Show : uint8_t { Eyes, Caption, Number, Celebrate } show = Show::Eyes;
    std::string caption;
    int number = 0;
};

// The game in progress, for the LLM ("toy asked a riddle, answer: ёлка").
struct GameState {
    std::string kind;      // "riddle", "number", "animal", or "" (none)
    std::string question;  // what the toy asked last
    std::string answer;    // the expected answer (never said to the child early)
};

class Companion {
public:
    explicit Companion(uint32_t seed = 1) : rng_(seed ? seed : 1) {}

    // Handles one turn if it is about a joke or a game; nullopt otherwise
    // (free talk is then up to the LLM or the scenario's scripted line).
    std::optional<CompanionReply> turn(const std::string& utterance, const Understanding* u, Lang lang,
                                       const std::string& childName);
    // Silence after a game question: ask again once, then stop the game.
    std::optional<CompanionReply> noAnswer(Lang lang);
    // The invitation at the end of a greeting; a "да" then starts a game.
    std::string offer(Lang lang);

    // A guessing game is running (a riddle, a number or an animal).
    bool playing() const { return game_ == Game::Riddle || game_ == Game::Number || game_ == Game::Animal; }
    GameState state() const;
    // After free talk in the middle of a game: back to the game question.
    std::string reminder(Lang lang) const;
    void stop() { game_ = Game::None; }

private:
    enum class Game : uint8_t { None, Riddle, Number, Animal, AskMore, Choosing, Joke };

    CompanionReply startRiddle(Lang lang, const std::string& lead);
    CompanionReply startNumber(Lang lang, const std::string& lead);
    CompanionReply startAnimal(Lang lang, const std::string& lead);
    CompanionReply joke(Lang lang, const Understanding* u);
    CompanionReply askMore(Lang lang, const std::string& lead, Game again);
    CompanionReply start(Game g, Lang lang, const std::string& lead);
    uint32_t next(uint32_t n);
    size_t pick(size_t count, std::vector<size_t>& used);

    uint32_t rng_;
    Game game_ = Game::None;
    Game lastGame_ = Game::None;  // what "ещё" repeats
    Lang lang_ = Lang::Ru;        // language the current game was started in
    size_t item_ = 0;             // riddle or animal index
    int target_ = 0;              // number game
    int tries_ = 0;
    int clue_ = 0;
    int silences_ = 0;
    std::vector<size_t> usedRiddles_, usedAnimals_, usedJokes_;
};

}  // namespace toy::brain
