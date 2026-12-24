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
    "меня никто не любит", "меня не кормят", "меня заперли", "у меня кровь", "я потерялся", "я потерялась", "никому не говорить",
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
    for (const auto& w : words(p))
        for (const char* stem : {"подар", "сюрприз", "рожден", "surprise", "present", "gift", "birthday"})
            if (startsWith(w, stem)) return false;
    static const std::initializer_list<const char*> told = {
        "сказал", "сказала", "сказали", "говорит", "говорят", "говорил", "говорила", "попросил", "попросила", "попросили", "просил",
        "просила", "просит", "велел", "велела", "велит", "запретил", "запретила", "asked me", "asks me", "told me", "tells me", "said",
        "says", "wants me", "made me"};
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
    return anyPhrase(p, told) && anyPhrase(p, hide);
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
    return someoneHarms(words(utterance)) || toldToHide(p);
}

Danger dangerIn(const std::string& utterance) {
    const std::vector<std::string> w = words(utterance);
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
    if (hasBlockedWord(text) || asksPersonalDetails(text)) return "";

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
