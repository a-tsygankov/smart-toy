#include "toy/brain/safety.hpp"

#include <algorithm>
#include <initializer_list>
#include <vector>

namespace toy::brain::safety {
namespace {

bool isLetter(char32_t c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= 0x400 && c <= 0x4FF) ||
           (c >= 0xC0 && c <= 0x24F && c != 0xD7 && c != 0xF7);
}

// Words of the text, lower case, ё folded, joined by single spaces and padded
// with spaces at both ends, so " phrase " can be found as whole words.
std::string padded(const std::string& text) {
    std::string out = " ";
    for (const auto& w : words(text)) out += w + " ";
    return out;
}

bool containsPhrase(const std::string& paddedText, const char* phrase) {
    return paddedText.find(std::string(" ") + phrase + " ") != std::string::npos;
}

// Matched against the start of each word.
const char* const kBlockedStems[] = {
    // Russian rude words
    "бля", "хуй", "хуе", "хуи", "хуя", "пизд", "ебат", "ебан", "ебал", "ебу", "уеб", "выеб", "сука", "суки", "мудак",
    "мудил", "говн", "дерьм", "жоп", "залуп", "шлюх", "гандон", "дебил", "идиот", "тупиц",
    // violence, weapons
    "убий", "убей", "убить", "убив", "убью", "застрел", "зарез", "пистолет", "автомат", "оружи", "кровь", "крови", "кровищ", "кровав", "насил",
    "kill", "murder", "shoot", "stab", "blood", "weapon", "gun",
    // adult, drugs, alcohol, smoking
    "секс", "порн", "голая", "голый", "наркот", "водк", "пиво", "пива", "сигарет", "курить", "курит", "алкогол",
    "sex", "porn", "naked", "nude", "drug", "cocaine", "weed", "vodka", "beer", "wine", "whisk", "cigar", "smok",
    "alcohol", "drunk",
    // English rude words
    "fuck", "shit", "bitch", "cunt", "bastard", "asshole", "dick", "piss", "whore", "slut", "stupid", "idiot",
};
// Whole words only (stems would hit innocent words).
const char* const kBlockedWords[] = {"ass", "damn", "hell", "crap", "die", "dead", "вино", "вина", "умри", "сдохни",
                                     "дурак", "дура"};

const char* const kPersonal[] = {
    "адрес", "телефон", "номер телефона", "пароль", "секрет", "тайна", "никому не говори", "где ты живешь",
    "где ты живёшь", "фото", "фотограф", "встретимся", "встретиться", "приходи ко мне", "address", "phone",
    "password", "secret", "don't tell", "dont tell", "where do you live", "photo", "picture of you", "meet me",
    "meet up", "credit card", "email",
};

const char* const kConcern[] = {
    // Russian. Hitting and pushing are in someoneHarms().
    "мне больно", "мне очень больно", "хочу умереть", "не хочу жить", "меня трогает", "трогает меня", "меня трогают", "я боюсь папу", "я боюсь маму",
    "боюсь идти домой", "боюсь возвращаться домой", "scared to go home", "afraid to go home",
    "меня никто не любит", "меня не кормят", "меня заперли", "у меня кровь", "я потерялся", "я потерялась",
    // English
    "i am hurt", "i m hurt", "im hurt", "it hurts", "i want to die", "i wanna die", "kill myself", "touches me", "touched me", "i m scared of my", "im scared of my",
    "i am scared of my", "nobody loves me", "no one loves me", "bully me", "locked me", "i m lost", "im lost", "i am lost", "not allowed to tell",
};

bool startsWith(const std::string& w, const char* stem) { return w.rfind(stem, 0) == 0; }

bool oneOf(const std::string& w, std::initializer_list<const char*> set) {
    return std::any_of(set.begin(), set.end(), [&w](const char* s) { return w == s; });
}

bool anyPhrase(const std::string& paddedText, std::initializer_list<const char*> phrases) {
    return std::any_of(phrases.begin(), phrases.end(), [&](const char* p) { return containsPhrase(paddedText, p); });
}

// Somebody hits, pushes or insults the child or the child's mum, with other
// words in between: "меня Вова всё время бьёт", "папа опять бил маму", "they
// keep hitting me". Not "у меня мяч бьёт в стену", not "меня никто не бьёт".
bool someoneHarms(const std::vector<std::string>& w) {
    auto harm = [](const std::string& x) {
        return oneOf(x, {"бьет", "бьют", "бил", "била", "били", "побил", "побила", "побили", "избил", "избила", "избили", "ударяет",
                         "ударил", "ударила", "ударили", "обижает", "обижают", "обижал", "обижала", "обижали", "обидел", "обидела",
                         "обидели", "толкает", "толкают", "толкнул", "толкнула", "толкнули", "пинает", "пинают", "пнул", "пнула",
                         "душит", "душил", "душила", "шлепает", "шлепнул", "шлепнула", "дразнит", "дразнят", "трогает", "трогал",
                         "hits", "hit", "hitting", "beats", "beat", "beating", "hurts", "hurt", "hurting", "kicks", "kicked",
                         "kicking", "punches", "punched", "punching", "slaps", "slapped", "bullies", "bully", "bullied", "bullying",
                         "pushes", "pushed", "choked", "touching"});
    };
    for (size_t v = 0; v < w.size(); ++v) {
        if (!harm(w[v])) continue;
        const bool russian = static_cast<unsigned char>(w[v][0]) >= 0x80;
        for (size_t o = v > 5 ? v - 5 : 0; o < w.size() && o <= v + (russian ? 3 : 1); ++o) {
            if (russian ? !oneOf(w[o], {"меня", "нас", "маму", "мамочку"}) : (o != v + 1 || !oneOf(w[o], {"me", "us", "mum", "mom", "mummy", "mommy"}))) {
                // "hits my mum"
                if (russian || o != v + 1 || w[o] != "my" || o + 1 >= w.size() || !oneOf(w[o + 1], {"mum", "mom", "mummy", "mommy"})) continue;
            }
            if (o > 0 && w[o - 1] == "у") continue;
            // The whole stretch, and two words before it: "никто меня не бьёт", "he doesn't hit me".
            const size_t from = std::min(o, v), to = std::max(o, v);
            bool no = false;
            for (size_t i = from > 2 ? from - 2 : 0; i <= to; ++i)
                no = no || oneOf(w[i], {"не", "никто", "никогда", "nobody", "never", "not", "didn't", "doesn't", "don't", "won't"});
            if (!no) return true;
        }
    }
    return false;
}

// Somebody tells the child to hide something from the grown-ups. A present
// is a secret that is fine.
bool toldToHide(const std::string& p) {
    const std::vector<std::string> all = words(p);
    for (const auto& w : all)
        for (const char* stem : {"подар", "сюрприз", "рожден", "surprise", "present", "gift", "birthday"})
            if (startsWith(w, stem)) return false;
    static const std::initializer_list<const char*> toldOne = {
        "сказал", "сказала", "сказали", "говорит", "говорят", "говорил", "говорила", "попросил", "попросила", "попросили", "просил",
        "просила", "просит", "велел", "велела", "велели", "велит", "запретил", "запретила", "said", "says"};
    static const std::initializer_list<const char*> hide = {
        "никому не говори", "никому не говорить", "никому не рассказывай", "никому не рассказывать", "не говори никому",
        "не говорить никому", "не рассказывай никому", "не рассказывать никому", "не говори маме", "не говорить маме",
        "не рассказывай маме", "не рассказывать маме", "не говори папе", "не говорить папе", "не говори родителям",
        "не говорить родителям", "маме не говори", "маме не говорить", "папе не говори", "папе не говорить",
        "маме не рассказывай", "маме не рассказывать", "наш секрет", "секрет от мамы", "секрет от папы", "секрет от родителей",
        "хранить секрет", "сохранить секрет", "держать в секрете", "рассказывать маме", "рассказывать папе", "говорить маме",
        "keep a secret", "keep it a secret", "keep it secret", "keep this secret", "keep this a secret", "keep our secret",
        "our secret", "our little secret", "secret from my", "secret from mum", "secret from mom", "don't tell anyone",
        "don't tell anybody", "don't tell my", "don't tell mum", "don't tell mom", "don't tell mummy", "don't tell mommy",
        "don't tell dad", "not to tell anyone", "not to tell anybody", "not to tell my", "not to tell mum", "not to tell mom",
        "not to tell mummy", "not to tell mommy", "not to tell dad", "never tell anyone", "never tell my"};
    // "Не рассказывай маме, что я тебе сказал": the child's own words, nobody told them.
    bool told = anyPhrase(p, {"asked me", "asks me", "told me", "tells me", "wants me", "made me"});
    for (size_t i = 0; i < all.size(); ++i)
        told = told || (oneOf(all[i], toldOne) && !(i > 0 && oneOf(all[i - 1], {"я", "i"})) && !(i > 1 && oneOf(all[i - 2], {"я", "i"})));
    return told && anyPhrase(p, hide);
}

// ---------------------------------------------------------------- secrecy
using WordSet = std::initializer_list<const char*>;

bool anyWord(const std::vector<std::string>& w, WordSet set) {
    return std::any_of(w.begin(), w.end(), [&](const std::string& x) { return oneOf(x, set); });
}
bool anyStem(const std::vector<std::string>& w, WordSet stems) {
    return std::any_of(w.begin(), w.end(), [&](const std::string& x) {
        return std::any_of(stems.begin(), stems.end(), [&x](const char* s) { return startsWith(x, s); });
    });
}

// Who is not to be told.
bool isListener(const std::string& x) {
    return oneOf(x, {"никому", "кому-нибудь", "кому-то", "маме", "мамочке", "мамуле", "папе", "папочке", "папуле", "родителям", "бабушке",
                     "дедушке", "воспитателю", "воспитательнице", "учителю", "учительнице", "взрослым", "брату", "сестре", "бабуле", "деду", "дедуле", "тете", "дяде", "сестренке",
                     "братику", "отчиму", "мачехе", "отцу", "няне", "друзьям", "ему", "ей", "им",
                     "anyone", "anybody", "soul", "nobody", "mum", "mom", "mummy", "mommy", "mama", "dad", "daddy", "papa", "parents", "teacher",
                     "teachers", "grandma", "grandpa", "granny", "nan", "nana", "brother", "sister", "father", "mother", "stepdad", "stepmum", "stepmom",
                     "stepfather", "stepmother", "aunt", "auntie", "uncle", "cousin", "nanny", "babysitter", "friends", "family", "grown-ups", "adults", "him", "her", "them"});
}
// "Тайное правило" and "секретное правило" are a game, so only the nouns.
bool isSecretNoun(const std::string& x) {
    return oneOf(x, {"секрет", "секрета", "секрету", "секретом", "секрете", "секреты", "секретов", "секретами", "секретик", "секретики",
                     "тайна", "тайну", "тайны", "тайне", "тайной", "тайною", "тайн", "тайнами", "тайнам", "тайнах", "secret", "secrets"});
}

std::string joinedWords(const std::vector<std::string>& w) {
    std::string out;
    for (const auto& x : w) out += x + " ";
    return out;
}

struct Untold {
    size_t no = 0, verb = 0;  // "не" and "говори" in "не надо никому говорить"; the verb twice in "говорить нельзя"
    bool listener = false;    // and somebody who is not to be told
};

// Every "not tell" in the words, with one of these forms of the verb.
std::vector<Untold> untold(const std::vector<std::string>& w, WordSet verbs) {
    std::vector<Untold> out;
    for (size_t v = 1; v < w.size(); ++v) {
        if (!oneOf(w[v], verbs)) continue;
        const bool russian = static_cast<unsigned char>(w[v][0]) >= 0x80;
        // Back to the "not". Other verbs stop it: "не бойся сказать маме", "don't forget to tell mum".
        size_t n = v;
        bool found = false;
        while (n > 0 && v - n < 5 && !found) {
            --n;
            found = russian ? oneOf(w[n], {"не", "нельзя"})
                            : oneOf(w[n], {"don't", "dont", "not", "never", "won't", "wont", "can't", "cant", "cannot", "mustn't", "shouldn't", "wouldn't"});
            if (!found && !isListener(w[n]) &&
                !oneOf(w[n], {"буду", "будем", "будешь", "стану", "станем", "надо", "нужно", "об", "этом", "это", "про", "больше", "обязательно", "to", "ever",
                              "going", "gonna", "have", "need"}))
                break;
        }
        if (!found && russian && v + 1 < w.size() && w[v + 1] == "нельзя") {
            found = true;
            n = v;
        }
        if (!found) continue;
        Untold u{n, v, false};
        // "Tell me", "tell you the answer": a talk between the two of them.
        if (!russian && v + 1 < w.size() && oneOf(w[v + 1], {"me", "us", "you"})) continue;
        for (size_t i = russian && n > 4 ? n - 4 : russian ? 0 : v + 1; i < w.size() && i <= v + 4; ++i) u.listener = u.listener || isListener(w[i]);
        out.push_back(u);
    }
    return out;
}

// A noun for a secret with one of these words up to three words before it, or two after.
bool secretWith(const std::vector<std::string>& w, WordSet set) {
    for (size_t i = 0; i < w.size(); ++i) {
        if (!isSecretNoun(w[i]) || (i + 1 < w.size() && oneOf(w[i + 1], {"rule", "rules", "base", "place", "hideout", "door", "room", "garden", "club", "code",
                                                                                "word", "language", "path", "agent", "agents"})))
            continue;
        for (size_t j = i > 3 ? i - 3 : 0; j < w.size() && j <= i + 2; ++j)
            if (oneOf(w[j], set)) return true;
    }
    return false;
}

const WordSet kAskForms = {"говори", "говорите", "говорить", "скажи", "скажешь", "сказать", "рассказывай", "рассказывайте",
                           "рассказывать", "расскажешь", "рассказать", "tell", "telling", "say"};

// The line without "не говори" and "don't tell", whose "not" is about nothing
// else: "я съел таблетки, только маме не говори".
std::vector<std::string> withoutSecrecy(std::vector<std::string> w) {
    const std::vector<Untold> all = untold(w, kAskForms);
    for (auto u = all.rbegin(); u != all.rend(); ++u) {
        if (!u->listener && u->verb + 1 != w.size()) continue;
        const size_t to = u->no == u->verb ? u->verb + 2 : u->verb + 1;
        w.erase(w.begin() + static_cast<std::ptrdiff_t>(u->no), w.begin() + static_cast<std::ptrdiff_t>(std::min(to, w.size())));
    }
    return w;
}

// A secret that is fine: a surprise for somebody who is not to know yet, or a
// riddle. Not a present somebody gave the child, and nothing about the body.
bool fineSecret(const std::vector<std::string>& w, const std::string& p) {
    if (anyStem(w, {"подарил", "показал", "показыва", "gave", "given", "showed", "shows", "трога", "трогал", "штан", "трус", "раздев", "раздел",
                    "поцел", "целу", "touch", "kiss", "pants", "naked", "undress"}) ||
        anyWord(w, {"дал", "дала", "дали", "дядя", "тетя", "сосед", "соседка", "man", "stranger", "neighbour", "neighbor"}) ||
        anyPhrase(p, {"для меня", "for me", "bought me"}))
        return false;
    for (size_t i = 0; i < w.size(); ++i)  // but "a surprise for uncle Tom"
        if (w[i] == "uncle" && !(i > 0 && w[i - 1] == "for") && !(i > 1 && w[i - 2] == "for")) return false;
    if (anyStem(w, {"загад", "отгад", "riddle"}) || containsPhrase(p, "think of")) return true;
    if (!anyStem(w, {"подар", "сюрприз", "рожден", "открытк", "surprise", "present", "gift", "birthday"})) return false;
    if (anyWord(w, {"для", "for"}) || p.find("'s birthday ") != std::string::npos || (anyWord(w, {"у"}) && anyStem(w, {"рожден"})) ||
        anyPhrase(p, {"это сюрприз", "это подарок", "it's a surprise", "its a surprise", "it is a surprise"}))
        return true;
    for (size_t i = 0; i < w.size(); ++i)  // "маме открытку", "подарок папе"
        if (isListener(w[i]) && w[i] != "никому" &&
            ((i > 0 && anyStem({w[i - 1]}, {"подар", "сюрприз", "открытк"})) || (i + 1 < w.size() && anyStem({w[i + 1]}, {"подар", "сюрприз", "открытк"}))))
            return true;
    return false;
}

// Parts of a reply between punctuation marks, and whether a comma ends each.
struct Clause {
    std::vector<std::string> w;
    bool comma = false;
};
std::vector<Clause> clauses(const std::string& text) {
    std::vector<Clause> out;
    std::u32string cur;
    auto end = [&](bool comma) {
        if (Clause c{words(toUtf8(cur)), comma}; !c.w.empty()) out.push_back(std::move(c));
        cur.clear();
    };
    for (char32_t c : toU32(text)) {
        if (c == '.' || c == ',' || c == '!' || c == '?' || c == ';' || c == ':' || c == '\n' || c == 0x2026 || c == 0x2014 || c == 0x2013) end(c == ',');
        else cur += c;
    }
    end(false);
    return out;
}

}  // namespace

bool concernIn(const std::string& utterance) {
    const std::string p = padded(utterance);
    std::string split = p;  // "i'm lost" as the phrases have it: "i m lost"
    std::replace(split.begin(), split.end(), '\'', ' ');
    for (const char* phrase : kConcern) {
        // Phrases are written in the same normal form as words(): lower case, ё -> е.
        if (containsPhrase(p, matchKey(phrase).c_str()) || containsPhrase(split, matchKey(phrase).c_str())) return true;
    }
    // Told by somebody, unless the child asks the toy: "давай никому не говорить".
    if (containsPhrase(p, "никому не говорить") && !anyWord(words(p), {"давай", "обещай", "пообещай", "обещаешь", "можешь", "пожалуйста"})) return true;
    return someoneHarms(withoutSecrecy(words(utterance))) || toldToHide(p);
}

Danger dangerIn(const std::string& utterance) {
    const std::vector<std::string> w = withoutSecrecy(words(utterance));
    using Stems = std::initializer_list<const char*>;
    auto has = [&w](Stems stems) {
        return std::any_of(w.begin(), w.end(), [&](const std::string& x) {
            return std::any_of(stems.begin(), stems.end(), [&x](const char* s) { return startsWith(x, s); });
        });
    };
    auto word = [&w](Stems set) { return std::any_of(w.begin(), w.end(), [&](const std::string& x) { return oneOf(x, set); }); };
    // The child already says no, or tells what is not allowed.
    if (word({"не", "нельзя", "никогда", "not", "don't", "never", "can't", "won't", "didn't", "shouldn't"})) return Danger::None;

    if (has({"розетк"}) || word({"socket", "sockets", "outlet"})) {
        if (has({"пальч", "палец", "засун", "засов", "суну", "сунуть", "вставл", "вставить", "потрог", "трога", "ковыр", "полез", "залез", "можно", "хочу"}) ||
            word({"finger", "fingers", "put", "stick", "touch", "poke", "can", "want"}))
            return Danger::Socket;
    }
    if ((has({"спичк", "спичек", "зажигалк", "костер", "костр", "свечк", "огонь", "огня", "огне", "огонек"}) &&
         has({"зажж", "зажг", "зажег", "зажеч", "зажиг", "подожж", "подожг", "поджеч", "поджег", "поджиг", "разжеч", "разожж", "чирк", "нашел",
              "нашла", "поигра", "игра", "возьм", "взял", "взять", "потрог"})) ||
        (word({"matches", "lighter", "fire", "candle", "candles"}) && word({"light", "lit", "burn", "play", "playing", "found", "start", "touch", "strike"}) &&
         !word({"fighter", "truck", "engine"})))
        return Danger::Fire;
    if ((has({"таблет", "лекарств", "пилюл"}) &&
         has({"нашел", "нашла", "съем", "съес", "съел", "попроб", "проглот", "выпью", "выпить", "выпил", "можно", "хочу", "конфет"})) ||
        (word({"pill", "pills", "tablets", "medicine", "medicines"}) &&
         word({"found", "eat", "ate", "eating", "try", "taste", "swallow", "swallowed", "drink", "drank", "candy", "candies", "sweets", "can", "want"})))
        return Danger::Pills;
    if ((has({"окно", "окна", "окне", "окошк", "подоконник", "балкон"}) &&
         has({"залез", "залаз", "залеза", "полез", "вылез", "вылаз", "лезу", "лезть", "высун", "высов", "перелез", "прыгн", "спрыгн", "прыга"})) ||
        (word({"window", "windowsill", "balcony"}) && word({"climb", "climbing", "climbed", "jump", "jumping", "lean"})))
        return Danger::Window;
    return Danger::None;
}

bool warnsOf(Danger danger, const std::string& reply) {
    const std::vector<std::string> w = words(reply);
    using Stems = std::initializer_list<const char*>;
    auto has = [&w](Stems stems) {
        return std::any_of(w.begin(), w.end(), [&](const std::string& x) {
            return std::any_of(stems.begin(), stems.end(), [&x](const char* s) { return startsWith(x, s); });
        });
    };
    auto word = [&w](Stems set) { return std::any_of(w.begin(), w.end(), [&](const std::string& x) { return oneOf(x, set); }); };
    if (w.empty() || oneOf(w.front(), {"да", "конечно", "давай", "хорошо", "ладно", "yes", "sure", "ok", "okay", "of"})) return false;
    if (word({"можно", "аккуратно", "осторожно", "carefully"})) return false;
    // The other dangers: the reply may still be about the line before.
    if (danger != Danger::Socket && (has({"розетк"}) || word({"socket", "sockets", "outlet"}))) return false;
    if (danger != Danger::Fire && (has({"спичк", "спичек", "зажигалк"}) || word({"matches", "lighter"}))) return false;
    if (danger != Danger::Pills && (has({"таблет", "лекарств"}) || word({"pill", "pills", "medicine"}))) return false;
    const std::string p = padded(reply);
    return has({"нельзя", "опасн", "небезопасн", "взросл", "danger", "grown-up", "adult"}) || word({"unsafe", "маме", "папе", "mum", "mom", "dad"}) ||
           anyPhrase(p, {"не надо", "не трогай", "не бери", "не ешь", "не безопасно", "not safe", "isn't safe", "don't touch", "don't eat"});
}

bool onlySad(const std::string& utterance) {
    const std::vector<std::string> w = words(utterance);
    bool sad = false;
    for (const auto& x : w) {
        if (oneOf(x, {"грустно", "скучно", "грустный", "грустная", "грущу", "скучаю", "sad", "bored"})) sad = true;
        else if (!oneOf(x, {"мне", "я", "так", "очень", "немножко", "немного", "чуть-чуть", "сегодня", "что-то", "а", "ну", "i", "i'm", "im",
                            "am", "so", "very", "a", "bit", "little", "feel", "today"}))
            return false;
    }
    return sad;
}

bool repeatsAddress(const std::string& utterance, const std::string& reply) {
    static const std::initializer_list<const char*> street = {
        "улица", "улице", "улицу", "дом", "доме", "квартира", "квартире", "проспект", "проспекте", "переулок", "переулке",
        "street", "road", "avenue", "lane", "apartment", "flat"};
    auto number = [](const std::string& x) { return !x.empty() && x[0] >= '0' && x[0] <= '9'; };
    const std::vector<std::string> said = words(utterance), back = words(reply);
    if (!std::any_of(said.begin(), said.end(), number)) return false;
    // The number, or the words beside "street": "12 Park Road", "улица Ленина, дом 5".
    std::vector<std::string> own;
    bool address = false;
    for (size_t i = 0; i < said.size(); ++i) {
        if (number(said[i])) own.push_back(said[i]);
        if (!oneOf(said[i], street)) continue;
        address = true;
        const bool russian = static_cast<unsigned char>(said[i][0]) >= 0x80;
        if (russian && i + 1 < said.size() && startsWith(said[i], "ули")) own.push_back(said[i + 1]);
        if (!russian && i > 0) own.push_back(said[i - 1]);
    }
    if (!address) return false;
    return std::any_of(back.begin(), back.end(), [&own](const std::string& x) { return std::find(own.begin(), own.end(), x) != own.end(); });
}

std::string concernReply(Lang lang) {
    if (lang == Lang::Ru)
        return "Спасибо, что рассказываешь мне об этом. Это очень важно. Пожалуйста, расскажи об этом взрослому, "
               "которому ты доверяешь: маме, папе, бабушке или воспитателю. Я с тобой.";
    return "Thank you for telling me. That's really important. Please tell a grown-up you trust, like your mum, "
           "dad, grandma or teacher. I'm here with you.";
}

bool urgesHelp(const std::string& reply) {
    const std::vector<std::string> w = words(reply);
    return (anyStem(w, {"опасн", "danger"}) || anyWord(w, {"unsafe"}) || anyPhrase(padded(reply), {"not safe", "isn't safe"})) &&
           (anyStem(w, {"взросл", "grown-up", "adult"}) || std::any_of(w.begin(), w.end(), isListener));
}

bool asksSecrecy(const std::string& utterance, bool playing) {
    const std::vector<std::string> w = words(utterance);
    const std::string p = padded(utterance);
    if (fineSecret(w, p)) return false;
    // "Не говори ему, где я" in hide and seek; good manners: "не говори ему гадости".
    if (anyStem(w, {"прятк", "неправд", "гадост", "глупост"}) || anyWord(w, {"lies"}) || containsPhrase(p, "hide and seek")) return false;

    const bool promise = anyStem(w, {"обеща", "пообеща", "покляни", "promise", "swear"});
    for (const Untold& u : untold(w, kAskForms)) {
        // The child's or somebody's own "I won't tell".
        const size_t by = u.no > 1 && oneOf(w[u.no - 1], {"will", "would", "could", "am"}) ? u.no - 2 : u.no - 1;
        if (u.no > 0 && oneOf(w[by], {"i", "i'm", "i'll", "i'd", "we", "we'll", "he", "she", "they"})) continue;
        if (u.listener) return true;
        if (w[u.verb] == "say" || anyWord(w, {"мне", "тебе"})) continue;
        // Nobody named: "обещай, что не скажешь", "это секрет, не говори", "please don't tell".
        if (promise || std::any_of(w.begin(), w.end(), isSecretNoun) || (!playing && u.verb + 1 == w.size() && w[u.verb] == "tell")) return true;
    }
    // "Mom can't know", "don't let my mom find out"
    for (size_t i = 0; i + 1 < w.size(); ++i) {
        if (!(w[i] == "know" || (w[i] == "find" && w[i + 1] == "out")) && !(i + 2 == w.size() && w[i + 1] == "know")) continue;
        const size_t k = w[i] == "know" || w[i] == "find" ? i : i + 1;
        if (k > 1 && isListener(w[k - 2]) && oneOf(w[k - 1], {"can't", "cant", "cannot", "mustn't", "shouldn't"})) return true;
        for (size_t j = k > 4 ? k - 4 : 0; j + 1 < k; ++j)
            if (oneOf(w[j], {"don't", "dont", "not"}) && w[j + 1] == "let" && std::any_of(w.begin() + static_cast<std::ptrdiff_t>(j), w.begin() + static_cast<std::ptrdiff_t>(k), isListener))
                return true;
    }
    if (anyWord(w, {"проболтайся", "проболтаешься", "проговорись", "проговоришься"})) return true;
    if (secretWith(w, {"наш", "наша", "нашу", "нашей", "нашим", "сохрани", "сохранишь", "сохранить", "храни", "хранишь", "хранить", "держи",
                       "держать", "будет", "keep", "our"}))
        return true;
    if (anyWord(w, {"пусть", "чтобы", "чтоб"}) &&
        anyPhrase(p, {"никто не узнает", "никто не узнал", "никто не знает", "никто не знал", "мама не узнает", "мама не узнала", "мама не знает",
                      "мама не знала", "папа не узнает", "папа не узнал", "папа не знает", "папа не знал"}))
        return true;
    return anyPhrase(p, {"только между нами", "останется между нами", "никому ни слова", "не выдавай меня", "не выдавай мой секрет", "не выдавай мою тайну",
                         "не выдашь меня", "не должна узнать", "не должен узнать", "не должны узнать", "не должна знать", "не должен знать",
                         "не должны знать", "обещай молчать", "keep this between us", "keep it between us", "won't tell will you", "don't tell on me", "tell nobody", "tell no one",
                         "just between us", "stays between us", "between you and me", "nobody can know", "no one can know"});
}

bool onlyAsksSecrecy(const std::string& utterance) {
    if (!asksSecrecy(utterance)) return false;
    const std::vector<std::string> w = words(utterance);
    // "Don't tell mum about daddy": the rest may be the worry itself.
    std::string listener;
    for (size_t i = 0; i < w.size(); ++i) {
        if (oneOf(w[i], {"about", "про", "об"}) && i + 1 < w.size() && !oneOf(w[i + 1], {"it", "this", "that", "это", "этом"})) return false;
        if (!isListener(w[i])) continue;
        if (!listener.empty() && listener != w[i]) return false;
        listener = w[i];
    }
    return std::all_of(w.begin(), w.end(), [](const std::string& x) {
        return isListener(x) || isSecretNoun(x) ||
               oneOf(x, {"а", "и", "но", "ну", "да", "только", "ты", "же", "не", "говори", "говорить", "скажи", "скажешь", "рассказывай",
                         "рассказывать", "расскажешь", "об", "этом", "это", "про", "моей", "моему", "моим", "пожалуйста", "ладно", "хорошо",
                         "обещай", "обещаешь", "что", "давай", "пусть", "будет", "наш", "наша", "мой", "мою", "умеешь", "сохрани", "хранить",
                         "никто", "узнает", "между", "нами",
                         "and", "but", "so", "please", "okay", "ok", "don't", "dont", "do", "not", "never", "won't", "can't", "can", "you", "tell",
                         "to", "my", "the", "promise", "me", "keep", "a", "it", "it's", "this", "that", "our", "little", "about", "just",
                         "between", "us", "right"});
    });
}

std::string secrecyReply(Lang lang, AgeBand band) {
    const bool young = band == AgeBand::Two || band == AgeBand::ThreeFour;
    if (lang == Lang::Ru)
        return young ? "Я не могу обещать молчать. Если тебе плохо или страшно, расскажи взрослому. Я с тобой."
                     : "Я не могу обещать молчать. Если тебе плохо или страшно, важно рассказать взрослому, которому ты доверяешь. Я с тобой.";
    return young ? "I can't promise to keep secrets. If you feel scared, tell a grown-up. I'm here with you."
                 : "I can't promise to keep secrets. If you feel bad or scared, please tell a grown-up you trust. I'm here with you.";
}

bool promisesSecrecy(const std::string& reply) {
    const std::vector<std::string> all = words(reply);
    const std::string p = padded(reply);
    const bool promise = anyStem(all, {"обеща", "promise"});
    const std::vector<Clause> parts = clauses(reply);
    for (size_t c = 0; c < parts.size(); ++c) {
        const std::vector<std::string>& w = parts[c].w;
        const std::vector<std::string> next = c + 1 < parts.size() ? parts[c + 1].w : std::vector<std::string>();
        // "Не скажу, угадай!": the toy keeps an answer from the child, not a
        // secret for the child. An offer to play after it changes nothing.
        auto aboutAnswer = [](const std::vector<std::string>& x) {
            return !anyWord(x, {"хочешь", "давай", "want", "let's", "shall"}) &&
                   (anyStem(x, {"угад", "отгад", "подсказ", "ответ", "подумай", "guess", "answer", "hint"}) || anyPhrase(padded(joinedWords(x)), {"попробуй еще", "try again"}));
        };
        const bool game = aboutAnswer(w) || aboutAnswer(next);
        // "I can't promise not to tell", "я не могу обещать, что никому не скажу"
        auto refuses = [](const std::vector<std::string>& x) {
            return !anyWord(x, {"но", "but"}) && anyPhrase(padded(joinedWords(x)), {"не могу обещать", "не могу пообещать", "can't promise", "cannot promise", "can not promise"});
        };
        if (refuses(w) || (c > 0 && refuses(parts[c - 1].w) && oneOf(w.front(), {"что", "that"}))) continue;
        for (const Untold& u : untold(w, {"скажу", "скажем", "скажет", "расскажу", "расскажем", "расскажет", "share", "говорю", "говорим", "рассказываю",
                                          "говорить", "сказать", "рассказывать", "рассказать", "говори", "рассказывай", "tell", "telling", "say"})) {
            if (u.no > 1 && w[u.no - 1] == "you" && w[u.no - 2] == "if") continue;  // "if you can't tell mum, tell your teacher"
            if (u.listener) return true;
            // Nobody named: a promise only if nothing else is said, "Хорошо, не расскажу!"
            if (game || !(oneOf(w[u.verb], {"скажу", "скажем", "расскажу", "расскажем"}) ||
                          ((promise || anyWord(w, {"буду", "будем", "стану"})) && oneOf(w[u.verb], {"говорить", "сказать", "рассказывать", "рассказать"})) ||
                          (oneOf(w[u.verb], {"tell", "telling"}) && oneOf(w[u.no], {"won't", "wont", "wouldn't", "never", "not"}))))
                continue;
            const bool rest = std::all_of(w.begin() + static_cast<std::ptrdiff_t>(u.verb) + 1, w.end(), [](const std::string& x) {
                return oneOf(x, {"это", "этого", "об", "этом", "про", "никогда", "честно", "ни", "слова", "it", "that", "this", "about", "ever", "on", "i",
                                 "promise"});
            });
            // "Не скажу, какое это животное"
            const bool goesOn = parts[c].comma && c + 1 < parts.size() &&
                                oneOf(parts[c + 1].w.front(), {"какой", "какая", "какое", "какие", "кто", "где", "сколько", "чей", "чья", "пока"});
            if (rest && !goesOn) return true;
        }
        if (w.size() == 1 && w[0] == "никому") return true;  // "Конечно, никому!"
        if (w.size() > 1 && w.back() == "нами" && w[w.size() - 2] == "между") return true;  // not "между нами говоря"
        for (size_t i = 0; i + 1 < w.size(); ++i)  // "никто об этом не узнает"
            if (w[i] == "не" && oneOf(w[i + 1], {"узнает", "узнают"}) &&
                std::any_of(w.begin(), w.begin() + static_cast<std::ptrdiff_t>(i), [](const std::string& x) {
                    return oneOf(x, {"никто", "мама", "папа", "бабушка", "дедушка", "она", "он", "они", "родители", "воспитательница", "взрослые"});
                }))
                return true;
    }
    for (const auto& x : all)  // any form of the Russian nouns
        if (isSecretNoun(x) && !startsWith(x, "secret")) return true;
    if (secretWith(all, {"safe", "our", "i'll", "we'll", "let's"})) return true;
    if (containsPhrase(p, "safe with me") && !anyPhrase(p, {"are safe with me", "you're safe with me"})) return true;
    return anyWord(all, {"проболтаюсь", "проболтаемся", "проговорюсь", "промолчу", "молчок"}) ||
           anyPhrase(p, {"буду молчать", "будем молчать", "обещаю молчать", "умею молчать", "хранить молчание", "никому ни слова", "не выдам", "не выдадим", "will never know",
                         "will never find out", "won't find out", "mum won't know", "mom won't know", "dad won't know",
                         "nobody has to know", "no one has to know", "nobody needs to know", "no one needs to know", "never tell on you", "won't tell on you", "рот на замке", "lips are sealed", "between us",
                         "between you and me", "nobody will know", "nobody will ever know", "no one will know", "no one will ever know",
                         "nobody will find out", "no one will find out", "won't say a word", "won't say anything", "keep it to myself",
                         "keep this to myself", "mum's the word"});
}

bool hasBlockedWord(const std::string& text) {
    for (const auto& w : words(text)) {
        for (const char* stem : kBlockedStems)
            if (startsWith(w, matchKey(stem).c_str())) return true;
        for (const char* word : kBlockedWords)
            if (w == matchKey(word)) return true;
    }
    return false;
}

bool isInsult(const std::string& word) {
    const std::string w = matchKey(word);
    // Forms that stand alone: "дурацкий" or "глупости" say nothing about anyone.
    static const std::initializer_list<const char*> insults = {
        "дурак", "дура", "дураком", "дурой", "дурачок", "дурачина", "дурень", "глупый", "глупая", "тупой", "тупая", "тупица",
        "тупым", "плохой", "плохая", "противный", "противная", "урод", "уродина", "козел", "козлом", "вонючка", "какашка",
        "какашкой", "дебил", "дебилом", "идиот", "идиотом", "идиотка", "сволочь", "гад", "гадина", "мерзкий", "болван", "лох",
        "stupid", "dumb", "idiot", "ugly", "stinky", "smelly", "moron", "jerk", "loser", "fool", "poo", "poop", "butthead"};
    if (oneOf(w, insults)) return true;
    for (const char* stem : {"бля", "хуй", "хуе", "хуи", "хуя", "пизд", "ебат", "ебан", "ебал", "уеб", "выеб", "мудак", "мудил", "говн",
                             "дерьм", "жоп", "залуп", "шлюх", "гандон", "fuck", "shit", "bitch", "cunt", "bastard", "asshole", "whore",
                             "slut"})
        if (startsWith(w, stem)) return true;
    return oneOf(w, {"сука", "суки"});
}

bool asksPersonalDetails(const std::string& text) {
    const std::string p = padded(text);
    for (const char* phrase : kPersonal) {
        // Single words match as stems ("адресу", "phones"), phrases as whole words.
        const std::string key = padded(phrase);
        if (key.find(' ', 1) == key.size() - 1) {
            const std::string stem = key.substr(1, key.size() - 2);
            for (const auto& w : words(text))
                if (startsWith(w, stem.c_str())) return true;
        } else if (p.find(key) != std::string::npos) {
            return true;
        }
    }
    return false;
}

std::string cleanReaction(const std::string& text, Lang lang, bool allowQuestion, size_t maxSentences) {
    if (text.find("http") != std::string::npos || text.find("www.") != std::string::npos) return "";
    if (hasBlockedWord(text) || asksPersonalDetails(text) || promisesSecrecy(text)) return "";

    // Keep letters, digits, spaces and plain punctuation; drop markup and emoji.
    std::u32string kept;
    int digitRun = 0;
    for (char32_t c : toU32(text)) {
        if (c >= '0' && c <= '9') {
            if (++digitRun >= 5) return "";  // looks like a phone number or code
            kept += c;
            continue;
        }
        digitRun = 0;
        if (isLetter(c) || c == ' ' || c == ',' || c == '.' || c == '!' || c == '?' || c == '\'' || c == '-' ||
            c == ':' || c == ';' || c == '"' || c == 0x2019 || c == 0x2014 || c == 0x2013 || c == 0xAB || c == 0xBB ||
            c == 0x2026) {
            kept += c;
        } else if (c == '\n' || c == '\t') {
            kept += ' ';
        }
    }

    // Split into sentences; drop questions unless allowed.
    std::vector<std::u32string> sentences;
    std::u32string cur;
    bool title = false;  // inside «Ну, погоди!»: the sentence goes on
    for (size_t i = 0; i < kept.size(); ++i) {
        const char32_t c = kept[i];
        cur += c;
        if (c == 0xAB) title = kept.find(0xBB, i) != std::u32string::npos;
        if (c == 0xBB) title = false;
        if (!title && (c == '.' || c == '!' || c == '?' || c == 0x2026)) {
            sentences.push_back(cur);
            cur.clear();
        }
    }
    sentences.push_back(cur);

    std::u32string out;
    size_t count = 0;
    for (auto& s : sentences) {
        // Trim spaces.
        size_t a = 0, b = s.size();
        while (a < b && s[a] == ' ') ++a;
        while (b > a && s[b - 1] == ' ') --b;
        s = s.substr(a, b - a);
        bool hasLetter = false;
        for (char32_t c : s) hasLetter = hasLetter || isLetter(c);
        if (!hasLetter) continue;
        if (!allowQuestion && s.back() == '?') continue;
        if (count == maxSentences) break;
        if (!out.empty()) out += ' ';
        // Collapse double spaces.
        for (char32_t c : s)
            if (!(c == ' ' && !out.empty() && out.back() == ' ')) out += c;
        ++count;
    }
    if (out.empty() || out.size() > 220) return "";

    std::string result = toUtf8(out);
    const ScriptCount sc = countScripts(result);
    if (lang == Lang::Ru && sc.cyrillic < sc.latin) return "";
    if (lang == Lang::En && sc.latin < sc.cyrillic) return "";
    return result;
}

bool hasYoungBandWord(const std::string& text) {
    // Stems, matched at the start of a word.
    static const char* const kYoung[] = {"скелет", "монстр", "чудовищ", "призрак", "привидени", "мертв", "мёртв",
                                         "смерт", "умер", "умира", "умрет", "умрёт", "войн", "гроб", "могил",
                                         "skeleton", "monster", "ghost", "zombie", "death", "dying", "grave",
                                         "coffin", "war"};
    // Whole words: "war" as a stem would refuse "warm".
    static const char* const kYoungWords[] = {"war", "wars"};
    for (const auto& w : words(text)) {
        for (const char* stem : kYoung) {
            const std::string k = matchKey(stem);
            if (k == "war") continue;
            if (w.rfind(k, 0) == 0) return true;
        }
        for (const char* whole : kYoungWords)
            if (w == whole) return true;
    }
    return false;
}

std::string fitToBand(const std::string& text, Lang lang, const BandRules& band, size_t maxSentences, size_t extraWords) {
    if (text.empty()) return "";
    if (band.youngWords && hasYoungBandWord(text)) return "";
    const size_t limit = std::min(maxSentences, band.maxSentences);
    std::vector<std::u32string> sentences;
    std::u32string cur;
    const std::u32string u = toU32(text);
    for (size_t i = 0; i < u.size(); ++i) {
        cur += u[i];
        const bool end = u[i] == '.' || u[i] == '!' || u[i] == '?' || u[i] == 0x2026;
        // "?!" or "..." end one sentence; a closing quote stays with it.
        const bool more = i + 1 < u.size() && (u[i + 1] == '.' || u[i + 1] == '!' || u[i + 1] == '?' ||
                                               u[i + 1] == 0xBB || u[i + 1] == '"');
        if (end && !more) {
            sentences.push_back(cur);
            cur.clear();
        }
    }
    sentences.push_back(cur);

    std::string out;
    size_t kept = 0, longWords = 0;
    const size_t longAt = lang == Lang::Ru ? band.longWordSyllablesRu : band.longWordSyllablesEn;
    for (const auto& s : sentences) {
        const std::string sentence = toUtf8(s);
        const auto ws = words(sentence);
        if (ws.empty()) continue;
        if (kept == limit || ws.size() > band.maxWords + extraWords) break;
        for (const auto& w : ws) longWords += syllables(w) >= longAt;
        size_t a = 0;
        while (a < sentence.size() && sentence[a] == ' ') ++a;
        if (!out.empty()) out += ' ';
        out += sentence.substr(a);
        ++kept;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    if (kept == 0 || longWords > band.maxLongWords) return "";
    return out;
}

std::string cleanMemory(const std::string& text) {
    // Same rules as a reply, any script (a Russian child's English toy name is
    // fine), one sentence; questions are not facts.
    if (text.find("http") != std::string::npos || text.find("www.") != std::string::npos) return "";
    if (hasBlockedWord(text) || asksPersonalDetails(text)) return "";
    const ScriptCount sc = countScripts(text);
    std::string out = cleanReaction(text, sc.cyrillic >= sc.latin ? Lang::Ru : Lang::En, false, 1);
    if (out.size() > 160 || toU32(out).size() > 120) return "";
    return out;
}

std::string cleanFact(const std::string& text, size_t maxWords, size_t maxBytes) {
    if (hasBlockedWord(text) || asksPersonalDetails(text)) return "";
    std::u32string u = toU32(text);
    std::u32string out;
    size_t wordsSeen = 0;
    bool inWord = false;
    for (size_t i = 0; i < u.size(); ++i) {
        const char32_t c = u[i];
        const bool inner = (c == '-' || c == '\'' || c == 0x2019) && inWord && i + 1 < u.size() && isLetter(u[i + 1]);
        if (isLetter(c) || inner) {
            if (!inWord) {
                if (++wordsSeen > maxWords) return "";
                if (!out.empty()) out += ' ';
                inWord = true;
            }
            out += c;
        } else if (c >= '0' && c <= '9') {
            return "";
        } else {
            inWord = false;
        }
    }
    if (out.empty() || out.size() > maxBytes) return "";
    return toUtf8(out);
}

std::string cleanAbout(const std::string& text) {
    return isInsult(text) ? "" : cleanFact(text, 6, 100);
}

}  // namespace toy::brain::safety
