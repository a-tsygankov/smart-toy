// The running game, saved and picked up again after a restart (ADR 0017).
#include <algorithm>
#include <cstdlib>
#include <map>
#include <sstream>

#include "toy/brain/companion.hpp"

namespace toy::brain {
namespace {

std::string flat(std::string v) {
    for (char& c : v)
        if (c == '\n' || c == '\r') c = ' ';
    return v;
}

// A whole number between low and high; false for anything else.
bool number(const std::multimap<std::string, std::string>& kv, const char* key, long low, long high, long& out) {
    const auto it = kv.find(key);
    if (it == kv.end() || it->second.empty()) return false;
    char* end = nullptr;
    const long v = std::strtol(it->second.c_str(), &end, 10);
    if (*end || v < low || v > high) return false;
    out = v;
    return true;
}

}  // namespace

std::string Companion::checkpoint() const {
    const char* kind = nullptr;
    switch (game_) {
        case Game::Riddle: kind = "riddle"; break;
        case Game::Number: kind = "number"; break;
        case Game::Animal: kind = "animal"; break;
        case Game::Word:
            if (word_ && word_->engine != WordEngine::Move && word_->engine != WordEngine::Freeze) kind = "word";
            break;
        case Game::Lead:
            if (lead_ != LeadKind::Song) kind = "lead";
            break;
        default: break;  // a song or a tune starts anew
    }
    if (!kind) return "";
    std::ostringstream o;
    auto put = [&o](const char* k, const std::string& v) {
        if (!v.empty()) o << k << "=" << flat(v) << "\n";
    };
    auto num = [&o](const char* k, long v) { o << k << "=" << v << "\n"; };
    put("kind", kind);
    put("lang", toString(lang_));
    if (game_ == Game::Word) put("word", word_->id);
    num("item", static_cast<long>(item_));
    num("target", target_);
    num("tries", tries_);
    num("clue", clue_);
    num("first_clue", firstClue_);
    num("level", level_);
    num("own_max", ownMax_);
    num("round", round_);
    num("step", step_);
    num("low", low_);
    num("high", high_);
    num("trait", trait_);
    num("asked", static_cast<long>(asked_));
    num("lead", static_cast<long>(lead_));
    num("lead_step", static_cast<long>(leadStep_));
    if (leadWord_) put("lead_word", leadWord_->id);
    put("lead_text", leadText_);
    put("lead_guesses", leadGuesses_);
    put("rules", ownRules_);
    put("letter", letter_);
    put("question", question_);
    put("sum", sumCaption_);
    if (game_ == Game::Word && word_->engine == WordEngine::Maths && sum_.op) {
        put("sum_key", sum_.key());
        num("sum_flags", (again_ ? 1 : 0) + (hinted_ ? 2 : 0));
    }
    if (homeworking()) {
        put("work", work_.key());
        num("work_own", workOwn_ ? 1 : 0);
    }
    put("source", source_);
    for (const auto& s : said_) put("said", s);
    for (const auto& s : list_) put("list", s);
    for (const size_t a : alive_) num("alive", static_cast<long>(a));
    return o.str();
}

bool Companion::restore(const std::string& text) {
    std::multimap<std::string, std::string> kv;
    std::istringstream in(text);
    for (std::string l; std::getline(in, l);)
        if (const auto eq = l.find('='); eq != std::string::npos) kv.emplace(l.substr(0, eq), l.substr(eq + 1));
    auto str = [&kv](const char* k) {
        const auto it = kv.find(k);
        return it == kv.end() ? std::string() : it->second;
    };
    static const std::map<std::string, Game> kGames = {{"riddle", Game::Riddle}, {"number", Game::Number},
                                                       {"animal", Game::Animal}, {"word", Game::Word},
                                                       {"lead", Game::Lead}};
    const auto kind = kGames.find(str("kind"));
    Lang lang;
    if (kind == kGames.end() || !parseLang(str("lang"), lang)) return false;
    const Game game = kind->second;

    // Everything is read and checked before anything is changed.
    const WordGame* word = nullptr;
    long items = 1;
    if (game == Game::Riddle) items = static_cast<long>(riddles(lang).size());
    if (game == Game::Animal) items = static_cast<long>(animalPuzzles(lang).size());
    if (game == Game::Word) {
        word = findWordGame(str("word"));
        if (!word || word->engine == WordEngine::Move || word->engine == WordEngine::Freeze) return false;
        items = word->engine == WordEngine::Maths || word->engine == WordEngine::Homework ? 1 : static_cast<long>(wordItems(*word, lang).size());
    }
    const bool usesItem = game == Game::Riddle || game == Game::Animal || (word && word->engine != WordEngine::Maths && word->engine != WordEngine::Homework);
    long item = 0, target, tries, clue, firstClue, level, ownMax, round, step, low, high, trait, asked, lead, leadStep;
    if ((usesItem && !number(kv, "item", 0, items - 1, item)) || !number(kv, "target", -1000000, 1000000, target) ||
        !number(kv, "tries", 0, 1000, tries) || !number(kv, "clue", 0, 100, clue) ||
        !number(kv, "first_clue", 0, 100, firstClue) || !number(kv, "level", -1, 1, level) ||
        !number(kv, "own_max", 0, 1000000, ownMax) || !number(kv, "round", 0, 1000, round) ||
        !number(kv, "step", 0, 1000, step) || !number(kv, "low", 0, 1000000, low) ||
        !number(kv, "high", 0, 1000000, high) ||
        !number(kv, "trait", -1, static_cast<long>(animalTraits().size()) - 1, trait) ||
        !number(kv, "asked", 0, 0x7FFFFFFFL, asked) ||
        !number(kv, "lead", 0, static_cast<long>(LeadKind::Move), lead) ||
        !number(kv, "lead_step", 0, static_cast<long>(LeadStep::Reveal), leadStep))
        return false;
    if (game == Game::Animal) {
        const long clues = static_cast<long>(animalPuzzles(lang)[static_cast<size_t>(item)].clues.size());
        if (clue >= clues || firstClue > clue) return false;
    }
    if (game == Game::Lead && static_cast<LeadKind>(lead) == LeadKind::Song) return false;
    const WordGame* leadWord = str("lead_word").empty() ? nullptr : findWordGame(str("lead_word"));
    if (!str("lead_word").empty() && !leadWord) return false;
    if (game == Game::Lead && str("question").empty()) return false;
    if (word && word->engine == WordEngine::Chain && str("letter").empty()) return false;
    std::vector<size_t> alive;
    for (auto [it, end] = kv.equal_range("alive"); it != end; ++it) {
        const long a = std::strtol(it->second.c_str(), nullptr, 10);
        if (!word || a < 0 || a >= items) return false;
        alive.push_back(static_cast<size_t>(a));
    }
    if (word && word->engine == WordEngine::Guesser && alive.empty()) return false;
    // The sum asked; a talk saved before ADR 0018 has none, and it is not noted.
    std::optional<Sum> sum;
    long sumFlags = 0;
    if (word && word->engine == WordEngine::Maths && !str("sum_key").empty()) {
        sum = Sum::parse(str("sum_key"));
        if (!sum || sum->answer() != target || !number(kv, "sum_flags", 0, 3, sumFlags)) return false;
    }
    std::optional<Exercise> work;
    long workOwn = 0;
    if (word && word->engine == WordEngine::Homework) {
        work = Exercise::parse(str("work"));
        if (step > 2 || (step > 0 && !work) || str("question").empty() || !number(kv, "work_own", 0, 1, workOwn)) return false;
    }
    const std::string source = str("source");
    if (blocked_.count(source)) return false;  // a grown-up marked it meanwhile

    game_ = lastGame_ = game;
    lang_ = lang;
    word_ = word;
    if (word) lastWord_ = word;
    item_ = static_cast<size_t>(item);
    target_ = static_cast<int>(target);
    tries_ = static_cast<int>(tries);
    clue_ = static_cast<int>(clue);
    firstClue_ = static_cast<int>(firstClue);
    level_ = static_cast<int>(level);
    ownMax_ = static_cast<int>(ownMax);
    round_ = static_cast<int>(round);
    step_ = static_cast<int>(step);
    low_ = static_cast<int>(low);
    high_ = static_cast<int>(high);
    trait_ = static_cast<int>(trait);
    asked_ = static_cast<uint32_t>(asked);
    lead_ = static_cast<LeadKind>(lead);
    leadStep_ = static_cast<LeadStep>(leadStep);
    leadWord_ = leadWord;
    leadText_ = str("lead_text");
    leadGuesses_ = str("lead_guesses");
    ownRules_ = str("rules");
    letter_ = str("letter");
    question_ = str("question");
    sumCaption_ = str("sum");
    sum_ = sum.value_or(Sum{});
    work_ = work.value_or(Exercise{});
    workOwn_ = workOwn != 0;
    again_ = sumFlags & 1;
    hinted_ = sumFlags & 2;
    sumsAsked_.clear();
    if (again_) sumsAsked_.insert(sum_.key());
    source_ = source.empty() ? "script" : source;
    said_.clear();
    list_.clear();
    for (auto [it, end] = kv.equal_range("said"); it != end; ++it) said_.insert(it->second);
    for (auto [it, end] = kv.equal_range("list"); it != end; ++it) list_.push_back(it->second);
    alive_ = std::move(alive);
    silences_ = 0;
    setBand(childBand_);  // with the level the child asked for
    return true;
}

}  // namespace toy::brain
