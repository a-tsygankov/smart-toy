#include "toy/brain/overheard.hpp"

#include <algorithm>
#include <initializer_list>
#include <vector>

namespace toy::brain {

const char* toString(Overheard o) {
    switch (o) {
        case Overheard::Nothing: return "nothing";
        case Overheard::Echo: return "echo";
        case Overheard::GoOn: return "go on";
        case Overheard::Hush: return "hush";
        case Overheard::Turn: return "turn";
    }
    return "?";
}

namespace {
bool in(const std::string& w, std::initializer_list<const char*> list) {
    return std::any_of(list.begin(), list.end(), [&](const char* s) { return w == s; });
}

// Said while listening, asking for nothing.
bool listeningSound(const std::string& w) {
    return in(w, {"ага", "угу", "мгм", "хм", "мм", "ммм", "м", "ну", "ой", "ах", "ух", "ого", "ух-ты", "ты", "вау", "хаха",
                  "ха", "хаха-ха", "ха-ха", "ха-ха-ха", "хи-хи", "хихи", "а", "о", "э", "эм", "круто", "здорово", "класс",
                  "uh", "huh", "uh-huh", "mhm", "mm", "mmm", "hmm", "hm", "um", "oh", "ah", "wow", "ha", "haha", "ha-ha",
                  "cool", "yay", "ooh"});
}
bool agreement(const std::string& w) {
    return in(w, {"да", "хорошо", "ладно", "ок", "окей", "понятно", "конечно", "yes", "yeah", "yep", "ok", "okay", "sure", "right"});
}
bool hush(const std::string& w) {
    return in(w, {"подожди", "погоди", "постой", "помолчи", "молчи", "замолчи", "тихо", "тише", "тсс", "wait", "quiet", "hush",
                  "shh", "shush"});
}
bool halt(const std::string& w) { return in(w, {"стоп", "стой", "хватит", "перестань", "stop", "enough"}); }
// Around them: "ну подожди, пожалуйста", "подожди, я хочу сказать", "be quiet", "hold on a minute".
bool aroundHush(const std::string& w) {
    return in(w, {"ну", "пожалуйста", "минуту", "минутку", "секунду", "чуть-чуть", "немножко", "немного", "я", "хочу", "скажу",
                  "сказать", "теперь", "же", "ка", "ты", "please", "be", "a", "minute", "second", "i", "want", "to", "say",
                  "something", "talk", "talking", "let", "me", "now", "just"});
}

// All of the child's words, in order, are in what the toy was saying.
bool ownWords(const std::vector<std::string>& heard, const std::string& saying, size_t atLeast) {
    if (heard.size() < atLeast) return false;
    const std::vector<std::string> said = words(saying);
    size_t best = 0;
    for (size_t from = 0; from < said.size(); ++from) {
        size_t matched = 0;
        size_t at = from;
        for (const std::string& h : heard) {
            // One word may be missing or misheard in between.
            for (size_t k = at; k < std::min(said.size(), at + 2); ++k)
                if (said[k] == h) {
                    ++matched;
                    at = k + 1;
                    break;
                }
        }
        best = std::max(best, matched);
    }
    return best * 10 >= heard.size() * 8;
}
}  // namespace

Overheard judgeOverheard(const std::string& text, const OverheardMoment& m) {
    const std::vector<std::string> w = words(text);
    if (w.empty()) return Overheard::Nothing;
    const bool answerable = m.asked && m.questionHeard;
    if (std::all_of(w.begin(), w.end(), [&](const std::string& s) { return listeningSound(s) || agreement(s); })) {
        // "Да" and "ага" answer a question the child has heard; before it they only mean "I'm listening".
        const bool yes = std::any_of(w.begin(), w.end(), [](const std::string& s) { return agreement(s) || s == "ага" || s == "угу"; });
        return answerable && yes ? Overheard::Turn : Overheard::GoOn;
    }
    // One or two of the toy's own words are an answer only once it has asked ("красный или синий?").
    if (ownWords(w, m.saying, answerable ? 3 : 1)) return Overheard::Echo;
    bool wantsQuiet = false, wantsStop = false, onlyThat = true;
    for (size_t i = 0; i < w.size(); ++i) {
        if (hush(w[i]) || (w[i] == "hold" && i + 1 < w.size() && w[i + 1] == "on")) wantsQuiet = true;
        else if (halt(w[i])) wantsStop = true;
        else if (!aroundHush(w[i]) && !(w[i] == "on" && i > 0 && w[i - 1] == "hold")) onlyThat = false;
    }
    if (onlyThat && wantsQuiet) return Overheard::Hush;
    if (onlyThat && wantsStop) return m.playing ? Overheard::Turn : Overheard::Hush;
    return Overheard::Turn;
}

}  // namespace toy::brain
