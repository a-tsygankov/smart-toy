// What the toy does with a child it already knows: jokes, games and talk.
//
// Runs after the introduction. Games keep their own state here, so they work
// the same offline (keyword rules, built-in riddles and jokes) and online (the
// LLM names the activity the child asked for, judges answers loosely and may
// write a fresh joke; see Understanding::activity and ::correct).
//
// Games: riddles (загадки), guess my number, guess the animal from clues,
// word games (wordGames() below, docs/research/games-and-topics.md), and songs
// (songs.hpp, docs/research/singing-games.md): finish the line, echo songs,
// a lullaby, a birthday or name song, and guess the toy's tune.
// The child's age band (age.hpp) picks which jokes and riddles fit, the
// number range (1-3 for a two-year-old up to 1-100 from nine) and how many
// clues are given. Items a grown-up marked (feedback.hpp) are never picked.
//
// Item ids ("riddle.ru.3") are positions in the lists below: add new items at
// the end of a list so stored marks keep pointing at the same item. "хватит" / "stop" ends a game; "сдаюсь" / "I give up" reveals the
// answer. In riddles the toy says the child's guess back and gives two clues,
// the second one clearer the younger the child is; "не знаю" gets a clue too.
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "toy/brain/age.hpp"
#include "toy/brain/music.hpp"
#include "toy/brain/songs.hpp"
#include "toy/brain/text.hpp"
#include "toy/brain/understanding.hpp"
#include "toy/brain/wording.hpp"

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
    int minAge = 2;   // youngest age it suits
    int maxAge = 99;  // oldest age it suits
};
const std::vector<Riddle>& riddles(Lang lang);

struct AnimalPuzzle {
    const char* answer;
    std::vector<const char*> stems;
    std::vector<const char*> clues;  // easiest last
};
const std::vector<AnimalPuzzle>& animalPuzzles(Lang lang);

struct Joke {
    const char* text;
    int minAge = 2;
    int maxAge = 99;
};
const std::vector<Joke>& jokes(Lang lang);

// Word games (docs/research/games-and-topics.md, phase 1): short games of a
// few rounds, one item per round, each a content list per language.
//   YesNo:     the toy says a word or a claim, the child says yes or no
//              («Съедобное — несъедобное», «Бывает — не бывает»).
//   Gap:       the toy says a line without its last word, the child fills it
//              («Доскажи словечко», folk and traditional nursery rhymes).
//   Transform: the toy gives a word, the child changes it (opposites, baby
//              animals, «назови ласково», «один — много»).
//   Colour:    the screen fills with a colour, the child names it.
//   Story:     the toy tells a short story (or plays pretend) and asks a
//              question at each step; every answer is welcome (phase 2).
//   Open:      a question with no right answer ("что лучше…", "что было
//              бы, если…"); the toy reacts and tells its own choice.
//   Builder:   a story made together, one sentence each.
//   Chain:     words in turn, each starting with the last letter of the one
//              before (animals, cities); items are the toy's vocabulary.
//   Three:     "name three fruits"; steps are words of the category.
//   Picnic:    «я беру в поход…»: a list that grows, said again each turn.
//   Letter:    a word that starts with a sound (answer = the letter).
//   Maths:     sums made up for the band as it goes (no items).
// Transform answers written in digits ("8") are compared as numbers.
// Story, Open and Builder use the model's reaction to the child's words when
// there is one, and fixed lines offline.
// Item ids are "<game id>.<lang>.<index>" ("eat.ru.3"), so a grown-up's mark
// blocks one item; add new items at the end of a list.
// Guesser: the toy asks yes/no questions about the child's animal; Hider: the
// child asks about the toy's; Rule: things fit a secret rule or not; Spell:
// one of two spellings, shown on the screen.
enum class WordEngine : uint8_t {
    YesNo, Gap, Transform, Colour, Story, Open, Builder, Chain, Three, Picnic, Letter, Maths,
    Guesser, Hider, Rule, Spell,
    Move, Freeze  // movement on trust: the toy waits and praises; Freeze sings a line first
};

struct WordItem {
    const char* prompt;              // what the toy says
    const char* answer;              // YesNo: said after the answer ("Яблоко едят!"); else the word expected
    std::vector<const char*> stems = {};  // accepted answers (Gap, Transform), matched as word prefixes
    bool yes = false;                // YesNo: the right answer
    int minAge = 2;
    int maxAge = 99;
    // Story: one line per step, each ending in a question (answer = the
    // ending). Builder: the toy's own next sentences when offline (answer =
    // the ending). Open: unused (answer = the toy's own choice).
    std::vector<const char*> steps = {};
    // Rule: the rule ("start:к", "has:р", "end:y", "double"); Spell: the caption ("м?локо").
    const char* spec = "";
    uint32_t traits = 0;  // Guesser and Hider: animalTraits() bits
};

// What the toy can ask, and answer, about an animal in twenty questions.
struct AnimalTrait {
    const char* questionRu;  // "Оно умеет летать?"
    const char* questionEn;
    std::vector<const char*> wordsRu, wordsEn;  // a child's question about it ("лета", "fly"); phrases allowed
};
const std::vector<AnimalTrait>& animalTraits();

struct WordGame {
    const char* id;  // "eat"
    Activity activity;
    WordEngine engine;
    int minAge, maxAge;                 // ages it is offered to (a child can still ask for it)
    const char* nameRu;                 // in offers: "«съедобное — несъедобное»"
    const char* nameEn;
    const char* introRu;                // the rule in one sentence
    const char* introEn;
    const char* askRu;                  // YesNo: asked after each word ("Едят?"); empty for others
    const char* askEn;
    std::vector<const char*> yesWords;  // YesNo: answers meaning yes, beyond "да"/"yes" (stems or phrases)
    std::vector<const char*> noWords;   // checked first: "несъедоб", "не бывает"
    std::vector<WordItem> ru, en;       // Colour: empty, the items are colours()
};
const std::vector<WordGame>& wordGames();
const WordGame* findWordGame(Activity a);
const WordGame* findWordGame(const std::string& id);
// Items of a game in a language (Colour games build theirs from colours()).
const std::vector<WordItem>& wordItems(const WordGame& g, Lang lang);

// Whether an item made for ages minAge..maxAge suits a band.
bool fits(AgeBand band, int minAge, int maxAge);

// What the toy says, before the scenario adds colours and language.
struct CompanionReply {
    std::string say;
    bool expectAnswer = false;
    enum class Show : uint8_t { Eyes, Caption, Number, Celebrate, Colour } show = Show::Eyes;
    std::string caption;
    int number = 0;
    uint32_t rgb = 0;  // Show::Colour
    // Where the words came from: "riddle.ru.3", "joke.en.1", "animal.ru.0",
    // "song.ru.2", "game.number", "llm:<provider/model>" (a model's joke) or "script".
    std::string source;
    // Sung or hummed: how to say it (say then holds the words, for captions
    // and marks). Empty: just say `say`.
    Performance perform;
    // How long to wait for the child after this reply (0: the toy's default).
    uint32_t answerWaitMs = 0;
    // A song's gap (ADR 0009): the toy listens without a squeeze, and if no
    // voice starts within handsFreeStartMs it sings the words itself at once.
    bool handsFree = false;
    uint32_t handsFreeStartMs = 0;
};

// The game in progress, for the LLM ("toy asked a riddle, answer: ёлка").
struct GameState {
    std::string kind;      // "riddle", "number", "animal", a word game id ("eat"), "song", "tune", or "" (none)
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
    // Offers one song (a lullaby at night, a birthday song); a "да" sings it.
    std::string offerSong(Lang lang, SongAsk song);

    // Where the wording of the toy's own lines comes from (the scenario's, so
    // greetings and games share it); null: the plain wordings.
    void setWording(Wording* w) { wording_ = w; }

    // The child's age band (default 5-6) and the built-in items a grown-up
    // marked (feedback.hpp), set by the scenario before each turn.
    void setBand(AgeBand band) { band_ = band; }
    AgeBand band() const { return band_; }
    void setBlocked(std::set<std::string> ids) { blocked_ = std::move(ids); }
    // The toy can listen without a squeeze in a song's gaps (a real mic on the
    // core, ADR 0009). Off: the child squeezes to sing, as before.
    void setHandsFree(bool on) { handsFree_ = on; }
    // The core heard singing (held notes) in the turn about to be handled:
    // it counts as filling a gap even when the words were not recognised.
    void setHeardSinging(bool sang) { heardSinging_ = sang; }
    bool singing() const { return game_ == Game::Song; }
    // How the last song sung together went (the core's report, ADR 0009): if
    // the toy could not listen while it sang, later "sing together" requests
    // become finish-the-line songs, which only need listening in turns.
    void setTogetherHeard(bool listened) { togetherWorks_ = listened; }
    bool togetherWorks() const { return togetherWorks_; }

    // A guessing game is running (a riddle, a number or an animal).
    bool playing() const {
        return game_ == Game::Riddle || game_ == Game::Number || game_ == Game::Animal || game_ == Game::Word ||
               game_ == Game::Song || game_ == Game::Tune;
    }
    // Waiting for "ещё?" or for the child to pick a game.
    bool choosing() const { return game_ == Game::AskMore || game_ == Game::Choosing; }
    GameState state() const;
    // After free talk in the middle of a game: back to the game question.
    std::string reminder(Lang lang) const;
    void stop() { game_ = Game::None; }

private:
    // The praise for a right answer, worded only when it is said.
    using Well = std::function<std::string()>;
    std::string line(Line l, Lang lang, const Slots& slots = {}) const;

    enum class Game : uint8_t { None, Riddle, Number, Animal, AskMore, Choosing, Joke, Word, Song, Tune };
    // What an offer or "давай поиграем" names: a classic game or a word game.
    struct Choice {
        Game game;
        const WordGame* word = nullptr;
    };

    std::optional<CompanionReply> play(const std::string& utterance, const Understanding* u, Lang lang,
                                       const std::string& childName);
    // Picks an item index of kind ("riddle", "joke", "animal") that fits the
    // band and is not blocked, avoiding recent ones.
    size_t pickItem(const char* kind, Lang lang, size_t count, const std::vector<std::pair<int, int>>& ages,
                    std::vector<size_t>& used);
    int numberMax() const { return rules(band_).numberMax; }
    CompanionReply startRiddle(Lang lang, const std::string& lead);
    std::optional<CompanionReply> riddleTurn(const std::string& utterance, const Understanding* u, Lang lang,
                                             const Well& well);
    std::string riddleClue(size_t n) const;
    CompanionReply startNumber(Lang lang, const std::string& lead);
    CompanionReply startAnimal(Lang lang, const std::string& lead);
    CompanionReply joke(Lang lang, const Understanding* u);
    CompanionReply askMore(Lang lang, const std::string& lead, Game again);
    CompanionReply start(Game g, Lang lang, const std::string& lead);
    CompanionReply start(const Choice& c, Lang lang, const std::string& lead);
    CompanionReply startWord(const WordGame& g, Lang lang, const std::string& lead);
    // The next item of the running word game, after lead ("Правильно!").
    CompanionReply nextWordItem(Lang lang, const std::string& lead);
    std::optional<CompanionReply> playWord(const std::string& utterance, const Understanding* u, Lang lang,
                                           const Well& well);
    // Story, Open and Builder: every answer is welcome.
    std::optional<CompanionReply> playTalk(const std::string& utterance, const Understanding* u, Lang lang,
                                           const Well& well);
    bool talkGame() const;
    std::optional<CompanionReply> playChain(const std::string& utterance, const Understanding* u, Lang lang,
                                            const Well& well);
    std::optional<CompanionReply> playThree(const std::string& utterance, const Understanding* u, Lang lang,
                                            const Well& well);
    std::optional<CompanionReply> playPicnic(const std::string& utterance, Lang lang, const Well& well);
    // The toy's word for the chain starting with letter, not said yet ("" if none).
    std::string chainWord(const std::string& letter);
    std::string picnicList(Lang lang) const;
    std::optional<CompanionReply> playLetter(const std::string& utterance, const Understanding* u, Lang lang,
                                             const Well& well);
    std::optional<CompanionReply> playMaths(const std::string& utterance, const Understanding* u, Lang lang,
                                            const Well& well);
    // Makes up the next sum for the band: question_, caption_ and target_.
    void makeSum(Lang lang);
    std::string wordQuestion(Lang lang) const;
    // Twenty questions, the secret rule and spelling.
    CompanionReply guesserNext(Lang lang, const std::string& lead);
    std::optional<CompanionReply> playGuesser(const std::string& utterance, const Understanding* u, Lang lang,
                                              const Well& well);
    std::optional<CompanionReply> playHider(const std::string& utterance, const Understanding* u, Lang lang,
                                            const Well& well);
    std::optional<CompanionReply> playRule(const std::string& utterance, const Understanding* u, Lang lang,
                                           const Well& well);
    CompanionReply moveItem(Lang lang, const std::string& lead);
    CompanionReply freezeItem(Lang lang, const std::string& lead);
    std::optional<CompanionReply> playMove(Lang lang, const Well& well);
    std::optional<CompanionReply> playSpell(const std::string& utterance, const Understanding* u, Lang lang,
                                            const Well& well);
    // Games that suit the band, riddles first; the offer names a few of them.
    std::vector<Choice> choices(Lang lang) const;
    std::string choiceName(const Choice& c, Lang lang) const;
    std::string listChoices(Lang lang, size_t n);
    // Songs (companion_songs.cpp).
    CompanionReply startSong(const SongRequest& req, Lang lang, const std::string& lead);
    CompanionReply startTune(Lang lang, const std::string& lead);
    std::optional<CompanionReply> songTurn(const std::string& utterance, const Understanding* u, Lang lang);
    std::optional<CompanionReply> tuneTurn(const std::string& utterance, const Understanding* u, Lang lang,
                                           const Well& well);
    CompanionReply songNoAnswer(Lang lang);
    int pickSong(Lang lang, uint8_t uses);
    CompanionReply continueSong(Lang lang, size_t from, Performance perf);
    CompanionReply songDone(Lang lang, Performance perf, const std::string& lead);
    SongPart sing(const Song& s, std::vector<Note> notes, float gain = 1.0f) const;
    uint32_t gapWaitMs() const;
    uint32_t gapStartMs(const Song& s) const;
    uint32_t next(uint32_t n);
    size_t pick(size_t count, std::vector<size_t>& used);

    uint32_t rng_;
    Wording* wording_ = nullptr;
    Game game_ = Game::None;
    Game lastGame_ = Game::None;  // what "ещё" repeats
    Lang lang_ = Lang::Ru;        // language the current game was started in
    size_t item_ = 0;             // riddle or animal index
    int target_ = 0;              // number game
    int tries_ = 0;
    int clue_ = 0;
    int firstClue_ = 0;           // younger children get only the easiest clues
    int silences_ = 0;
    AgeBand band_ = AgeBand::FiveSix;
    // Songs.
    std::string childName_;
    SongRequest lastSong_;
    bool echo_ = false;       // the song in progress is an echo song (else gaps)
    size_t song_ = 0;         // index in songs(lang_)
    size_t line_ = 0;         // the line waiting for the child
    int songSilences_ = 0;    // gaps nobody sang, in a row
    bool handsFree_ = false;     // setHandsFree
    bool heardSinging_ = false;  // setHeardSinging
    bool togetherWorks_ = true;  // setTogetherHeard
    std::vector<size_t> usedSongs_;
    std::set<std::string> blocked_;
    std::string source_ = "script";  // the item being played or told
    std::vector<size_t> usedRiddles_, usedAnimals_, usedJokes_;
    const WordGame* word_ = nullptr;     // the word game running or last played
    const WordGame* lastWord_ = nullptr;
    int round_ = 0;                      // items played in this go of the word game
    int step_ = 0;                       // Story and Builder: the step reached; Open: asked "why"
    size_t ack_ = 0;                     // rotates the fixed "Интересно!" lines
    std::string letter_;                 // Chain: the letter the next word starts with
    std::set<std::string> said_;         // Chain: words said (match keys); Three: category words named
    std::vector<std::string> list_;      // Picnic: the things packed, in order
    std::string question_, sumCaption_;  // Maths: the question and "3 + 4 = ?"
    std::vector<std::vector<size_t>> usedWords_;  // per word game
    std::vector<Choice> offered_;        // what the last offer named; "да" picks one
    std::vector<size_t> alive_;          // Guesser: animals that still fit the answers
    uint32_t asked_ = 0;                 // Guesser: traits asked about
    int trait_ = -1;                     // Guesser: the trait just asked (-1: a guess)
    bool trick_ = false;                 // Move (copy): said without «пожалуйста»
    size_t danceLine_ = 0;               // Freeze: the next line of song_ to sing
    bool danceSong_ = false;             // Freeze: song_ holds the song being danced to
};

}  // namespace toy::brain
