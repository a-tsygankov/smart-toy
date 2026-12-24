// Small word helpers shared by the games of Companion (companion.cpp,
// companion_leads.cpp): stems, phrases, guesses said back. Not a public header.
#pragma once

#include <initializer_list>
#include <optional>
#include <string>
#include <vector>

#include "toy/brain/companion.hpp"
#include "toy/brain/nlu.hpp"
#include "toy/brain/safety.hpp"

namespace toy::brain::games {

inline std::string t(Lang lang, const std::string& ru, const std::string& en) { return lang == Lang::Ru ? ru : en; }

// A line that ends the game and waits for nothing.
inline CompanionReply said(std::string text) {
    CompanionReply r;
    r.say = std::move(text);
    return r;
}

// Any word starts with any of the stems (stems in any case, ё or е).
inline bool hasStem(const std::vector<std::string>& ws, std::initializer_list<const char*> stems) {
    for (const auto& w : ws)
        for (const char* s : stems) {
            const std::string k = matchKey(s);
            if (w.compare(0, k.size(), k) == 0) return true;
        }
    return false;
}

inline bool hasStem(const std::vector<std::string>& ws, const std::vector<const char*>& stems) {
    for (const auto& w : ws)
        for (const char* s : stems) {
            const std::string k = matchKey(s);
            if (w.compare(0, k.size(), k) == 0) return true;
        }
    return false;
}

// " a b c " so phrases can be found with spaces around them.
inline std::string joined(const std::vector<std::string>& ws) {
    std::string s = " ";
    for (const auto& w : ws) s += w + " ";
    return s;
}

inline bool hasPhrase(const std::string& j, std::initializer_list<const char*> phrases) {
    for (const char* p : phrases)
        if (j.find(std::string(" ") + matchKey(p) + " ") != std::string::npos) return true;
    return false;
}

// Any of the words, exactly (match keys).
inline bool hasWord(const std::vector<std::string>& ws, std::initializer_list<const char*> list) {
    for (const auto& w : ws)
        for (const char* s : list)
            if (w == matchKey(s)) return true;
    return false;
}

inline bool wantsMore(const std::string& utterance, const Understanding* u) {
    if (u && u->intent == Intent::Yes) return true;
    if (u && u->intent == Intent::No) return false;
    const auto ws = words(utterance);
    if (hasStem(ws, {"ещё", "еще", "more", "again", "another"}))
        // "Ещё!", "хочу ещё одну"; "а ещё у меня есть кот" is something to tell.
        return ws.size() <= 3 || hasStem(ws, {"хочу", "хотим", "давай", "можно", "загад", "расскаж", "сыгра", "игра", "поигра", "спой",
                                              "want", "let's", "lets", "can", "play", "tell", "please", "riddle", "game", "joke"}) ||
               !hasWord(ws, {"я", "у", "мне", "мы", "мой", "моя", "i", "my", "we"});
    // "Давай!" is a yes; "давай я расскажу про собаку" is something else.
    if (hasStem(ws, {"давай"})) return ws.size() <= 4 && !hasWord(ws, {"я", "мы", "про"});
    return parseYesNo(utterance) == YesNo::Yes;
}

// "от одного до десяти" / "from one to ten" for the number game.
inline std::string upTo(Lang lang, int max) {
    switch (max) {
        case 3: return t(lang, "трёх", "three");
        case 5: return t(lang, "пяти", "five");
        case 10: return t(lang, "десяти", "ten");
        case 20: return t(lang, "двадцати", "twenty");
        case 100: return t(lang, "ста", "a hundred");
        default: return std::to_string(max);
    }
}

inline std::string itemId(const char* kind, Lang lang, size_t i) {
    return std::string(kind) + "." + toString(lang) + "." + std::to_string(i);
}

// Entries with a space are phrases, others word prefixes.
inline bool hasAny(const std::vector<std::string>& ws, const std::vector<const char*>& entries) {
    const std::string j = joined(ws);
    for (const char* e : entries) {
        const std::string k = matchKey(e);
        if (k.find(' ') != std::string::npos) {
            if (j.find(" " + k + " ") != std::string::npos) return true;
        } else {
            for (const auto& w : ws)
                if (w.compare(0, k.size(), k) == 0) return true;
        }
    }
    return false;
}

// "начинается на «т»" / "starts with T": the answer's first letter.
inline std::string firstLetter(const std::string& word) {
    std::u32string w = toU32(word);
    return w.empty() ? std::string() : toUtf8(w.substr(0, 1));
}

// A word prefix good enough to find a word in its other forms: "огурец" ->
// "огур" (огурцы), "груша" -> "груш", "apple" -> "appl" (apples).
inline std::string stemOf(const std::string& word) {
    std::u32string w = toU32(matchKey(word));
    if (w.size() >= 6) w.resize(w.size() - 2);
    else if (w.size() >= 4) w.resize(w.size() - 1);
    return toUtf8(w);
}

// The letter the next word in a chain starts with: the last letter, skipping
// ь, ъ, ы and й in Russian ("лошадь" -> "д").
inline std::string chainLetter(const std::string& word) {
    std::u32string w = toU32(matchKey(word));
    while (!w.empty()) {
        const char32_t c = w.back();
        const bool letter = (c >= U'a' && c <= U'z') || (c >= U'а' && c <= U'я') || c == U'ё';
        const bool skip = c == U'ь' || c == U'ъ' || c == U'ы' || c == U'й';
        if (letter && !skip) return toUtf8(std::u32string(1, c));
        w.pop_back();
    }
    return "";
}

inline std::string firstKeyLetter(const std::string& word) {
    const std::u32string w = toU32(matchKey(word));
    return w.empty() ? std::string() : toUtf8(w.substr(0, 1));
}

inline std::string capitalised(const std::string& s) {
    std::u32string w = toU32(s);
    if (w.empty()) return s;
    char32_t& c = w[0];
    if (c >= U'a' && c <= U'z') c = c - U'a' + U'A';
    else if (c >= U'а' && c <= U'я') c = c - U'а' + U'А';
    else if (c == U'ё') c = U'Ё';
    return toUtf8(w);
}

// "a, b и c" / "a, b and c".
inline std::string listing(Lang lang, const std::vector<std::string>& items) {
    std::string s;
    for (size_t i = 0; i < items.size(); ++i) {
        if (i) s += i + 1 == items.size() ? (lang == Lang::Ru ? " и " : " and ") : ", ";
        s += items[i];
    }
    return s;
}

// Words that only frame an answer ("это", "я беру в поход", "I'll take").
inline bool filler(const std::string& w) {
    static const char* const k[] = {"это",  "вот",   "ну",     "а",     "и",      "я",     "беру",   "возьму",
                                    "с",    "собой", "в",      "поход", "еще",    "тоже",  "город",  "животное",
                                    "мой",  "моё",   "мое",    "наверно", "наверное", "скажу", "эм", "мм",
                                    "the",  "a",     "an",     "i",     "m",      "ll",    "take",   "taking",
                                    "is",   "it",    "its",    "s",     "and",    "some",  "going",  "on",
                                    "picnic", "too", "also",   "city",  "animal", "my",    "um",     "say", "bring",
                                    "лет", "так"};
    for (const char* f : k)
        if (w == matchKey(f)) return true;
    return false;
}

// The child's guess as the toy can say it back ("Наверное, это собачка" ->
// "Собачка"): one or two words, spelled as the child's transcript has them.
// "" when the words are not a guess, or not something a toy should repeat.
// judged: a model said it was an answer, so two words are trusted.
inline std::string guessToSay(const std::string& utterance, bool judged) {
    std::vector<std::string> kept;  // original spelling (ё stays ё)
    std::string cur;
    std::vector<std::string> tokens;
    for (char32_t c : toU32(utterance + " ")) {
        const std::string one = toUtf8(std::u32string(1, c));
        if (!words(one).empty() || (c == U'-' && !cur.empty())) {
            cur += one;
        } else if (!cur.empty()) {
            tokens.push_back(cur);
            cur.clear();
        }
    }
    for (const auto& tok : tokens) {
        const std::string k = matchKey(tok);
        if (filler(k)) continue;
        const std::vector<std::string> one{k};
        if (hasWord(one, {"может", "быть", "думаю", "теперь", "знаю", "кажется", "что-то", "кто-то", "он", "она", "оно", "maybe", "think",
                          "that", "that's", "it's", "i'm", "your", "perhaps", "guess"}))
            continue;
        // Talk about the riddle, not a guess.
        if (hasWord(one, {"да", "нет", "не", "привет", "пока", "хорошо", "ладно", "что", "кто", "как", "почему", "зачем",
                          "где", "непонятно", "понятно", "сложно", "трудно", "легко", "ой", "ого", "угу", "ага", "ты",
                          "мне", "меня", "все", "всё", "yes", "no", "not", "don't", "what", "who", "why", "how", "where",
                          "hello", "hi", "okay", "ok", "hard", "easy", "you", "me", "what's"}) ||
            hasStem(one, {"подска", "помоги", "повтори", "скажи", "хочу", "понима", "help", "hint", "repeat"}))
            return "";
        kept.push_back(tok);
    }
    if (kept.empty() || kept.size() > (judged ? 2u : 1u)) return "";
    const std::string g = lower(kept.size() == 2 ? kept[0] + " " + kept[1] : kept[0]);
    if (toU32(g).size() < 2 || toU32(g).size() > 24) return "";
    if (safety::hasBlockedWord(g) || safety::hasYoungBandWord(g) || safety::asksPersonalDetails(g)) return "";
    return capitalised(g);
}

// "дай подсказку", "помоги", "hint please".
inline bool asksHint(const std::vector<std::string>& ws) {
    return hasStem(ws, {"подсказ", "подскаж", "помоги", "hint", "clue"}) || hasWord(ws, {"help"});
}

// "не знаю" asks for help first; "сдаюсь" or "скажи ответ" wants the answer.
inline bool wantsAnswer(const std::string& utterance) {
    return hasPhrase(joined(words(utterance)),
                     {"сдаюсь", "сдаюся", "скажи ответ", "какой ответ", "скажи сам", "i give up", "give up", "tell me"});
}

// "a cat" -> "cat".
inline std::string bareAnswer(const std::string& answer) {
    for (const char* a : {"a ", "an ", "the ", "your "})
        if (answer.rfind(a, 0) == 0) return answer.substr(std::string(a).size());
    return answer;
}

inline std::string ruLetters(size_t n) { return n % 10 == 1 && n != 11 ? "буква" : n % 10 >= 2 && n % 10 <= 4 && (n < 12 || n > 14) ? "буквы" : "букв"; }

inline bool saysNo(const std::string& utterance, const Understanding* u) {
    if (u) return u->intent == Intent::No;
    return parseYesNo(utterance) == YesNo::No;
}

// The child's yes or no; nullopt for "не знаю", "иногда" or anything else.
inline std::optional<bool> yesOrNo(const std::string& utterance, const Understanding* u) {
    const auto ws = words(utterance);
    if (hasStem(ws, {"иногда", "бывает", "sometimes", "maybe", "наверн", "может"}) || givesUp(utterance))
        return std::nullopt;
    if (u && (u->intent == Intent::Yes || u->intent == Intent::No)) return u->intent == Intent::Yes;
    const YesNo yn = parseYesNo(utterance);
    if (yn == YesNo::Unclear) return std::nullopt;
    return yn == YesNo::Yes;
}

}  // namespace toy::brain::games
