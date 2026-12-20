#include "toy/brain/age.hpp"

#include <cstdlib>

#include "toy/brain/text.hpp"

namespace toy::brain {

const char* toString(AgeBand b) {
    switch (b) {
        case AgeBand::Two: return "2";
        case AgeBand::ThreeFour: return "3-4";
        case AgeBand::FiveSix: return "5-6";
        case AgeBand::SevenEight: return "7-8";
        case AgeBand::NinePlus: return "9-10";
    }
    return "3-4";
}

bool parseAgeBand(const std::string& s, AgeBand& out) {
    for (AgeBand b : allAgeBands())
        if (s == toString(b)) {
            out = b;
            return true;
        }
    if (s == "9-10+" || s == "9+") {
        out = AgeBand::NinePlus;
        return true;
    }
    return false;
}

const std::vector<AgeBand>& allAgeBands() {
    static const std::vector<AgeBand> k = {AgeBand::Two, AgeBand::ThreeFour, AgeBand::FiveSix, AgeBand::SevenEight,
                                           AgeBand::NinePlus};
    return k;
}

AgeBand bandForAge(int age) {
    if (age <= 0) return AgeBand::ThreeFour;
    if (age <= 2) return AgeBand::Two;
    if (age <= 4) return AgeBand::ThreeFour;
    if (age <= 6) return AgeBand::FiveSix;
    if (age <= 8) return AgeBand::SevenEight;
    return AgeBand::NinePlus;
}

const BandRules& rules(AgeBand b) {
    static const BandRules k[] = {
        {AgeBand::Two, 1, 2, 2, 5, 0, 4, 4, true, 3, 3, 1,
         "The child is about two and is only starting to talk. Say one or two tiny sentences of at most five words each: "
         "names of things, animal sounds, colours, \"yes\", \"look\", happy repetition. Only everyday words. If you "
         "ask, ask only something answered with yes, no or one word.",
         "a silly mix-up with animal sounds (\"The cat says quack! No, the duck says quack!\")",
         "Ой, котик! Котик говорит «мяу»!", "Oh, a kitty! Kitty says meow!"},
        {AgeBand::ThreeFour, 3, 4, 2, 8, 1, 5, 5, true, 5, 4, 3,
         "The child is three or four. Use one or two very short sentences, at most eight words each, with everyday "
         "words a three-year-old knows, present tense, no irony and no figures of speech. Talk about home, animals, "
         "colours, toys and family.",
         "a simple, silly situation or an animal joke, no wordplay",
         "Котики такие мягкие! Они любят спать.", "Kitties are so soft! They love to nap."},
        {AgeBand::FiveSix, 5, 6, 2, 12, 2, 5, 5, true, 10, 5, 3,
         "The child is five or six. Use one or two short sentences, at most twelve words each, simple words, and a "
         "simple \"why\" or \"because\" is fine. Nature, seasons and how everyday things work are good topics.",
         "a simple question-and-answer joke; no wordplay that needs reading or spelling",
         "Котики любят спать на солнышке, потому что там тепло.", "Cats love sleeping in the sun because it's warm."},
        {AgeBand::SevenEight, 7, 8, 3, 15, 99, 6, 5, false, 20, 7, 2,
         "The child is seven or eight. Use up to three sentences, at most fifteen words each. You may use a new word "
         "and explain it in passing. School-age facts, space, animals of the world, a sentence of history, and "
         "friendly, not frightening, spooky things are fine.",
         "wordplay and puns a schoolchild gets",
         "Котики видят в темноте лучше нас. У них в глазах есть особое зеркальце!",
         "Cats see better than us in the dark. Their eyes have a tiny mirror inside!"},
        {AgeBand::NinePlus, 9, 10, 3, 20, 99, 6, 5, false, 100, 10, 2,
         "The child is nine or older. Use up to three sentences, at most twenty words each. Talk to them as a smart "
         "friend: science, \"what if\" questions, books and stories by theme (no brands), and you may ask their "
         "opinion. Do not talk down to them.",
         "puns, riddle-jokes and light irony, never at the child's expense",
         "Кошки спят до шестнадцати часов в день. Как думаешь, о чём им снятся сны?",
         "Cats sleep up to sixteen hours a day. What do you think they dream about?"},
    };
    return k[static_cast<size_t>(b)];
}

namespace {
bool parseDay(const std::string& d, int& y, int& m, int& dd) {
    if (d.size() != 10 || d[4] != '-' || d[7] != '-') return false;
    y = std::atoi(d.substr(0, 4).c_str());
    m = std::atoi(d.substr(5, 2).c_str());
    dd = std::atoi(d.substr(8, 2).c_str());
    return y > 1900 && m >= 1 && m <= 12 && dd >= 1 && dd <= 31;
}
}  // namespace

int yearsBetween(const std::string& from, const std::string& to) {
    int y1, m1, d1, y2, m2, d2;
    if (!parseDay(from, y1, m1, d1) || !parseDay(to, y2, m2, d2)) return 0;
    int years = y2 - y1;
    if (m2 < m1 || (m2 == m1 && d2 < d1)) --years;
    return years > 0 ? years : 0;
}

int gameRounds(AgeBand b) {
    switch (b) {
        case AgeBand::Two: return 3;
        case AgeBand::ThreeFour: return 5;
        case AgeBand::FiveSix: return 6;
        case AgeBand::SevenEight: return 8;
        case AgeBand::NinePlus: return 10;
    }
    return 5;
}

const BandTopics& topics(AgeBand b) {
    static const BandTopics k[] = {
        {"animals and their sounds, body parts, food, toys, colours, mum and dad, bath and bed (\"Where is your "
         "nose?\", \"Who is this?\")",
         "any question that needs a whole sentence to answer"},
        {"pets and animals, the favourite toy, what the child ate or played today, the weather, colours, feelings "
         "(happy, sad, cross), friends, helping at home (\"What did you play today?\")",
         "scary or sad things (death, monsters); fears only if the child brings them up, and then comfort only"},
        {"nature and seasons, how things work (why is the sky blue), dinosaurs, space, kindergarten or school, "
         "friends, what the child wants to be, holidays, favourite fairy tales (\"What would you build?\")",
         "death or illness in detail, brands and shows by name, comparing the child with other children"},
        {"school subjects, hobbies and sports, animal records, space and planets, inventions, history in one "
         "sentence, collections, rules of games (\"What is the coolest animal fact you know?\")",
         "real violence, the news, money, pressure about marks at school"},
        {"science and \"what if\" questions, books and films by theme (no brands), opinions and fairness, building "
         "and coding, nature and the planet, countries, wordplay, the child's own projects (\"What would you "
         "change?\")",
         "politics, religion, romance, the body and medicine, personal details, advice on family quarrels"},
    };
    return k[static_cast<int>(b)];
}

int currentAge(const ChildProfile& p, const std::string& today) {
    int y, m, d;
    if (parseDay(p.birthday, y, m, d)) {
        const int years = yearsBetween(p.birthday, today);
        if (years >= 1 && years <= 14) return years;
    }
    if (p.age <= 0) return 0;
    return p.age + yearsBetween(p.ageSet, today);
}

bool isBirthday(const ChildProfile& p, const std::string& today) {
    int y1, m1, d1, y2, m2, d2;
    return parseDay(p.birthday, y1, m1, d1) && parseDay(today, y2, m2, d2) && m1 == m2 && d1 == d2;
}

AgeBand bandFor(const ChildProfile& p, const std::string& today) {
    AgeBand b;
    if (!p.bandOverride.empty() && parseAgeBand(p.bandOverride, b)) return b;
    return bandForAge(currentAge(p, today));
}

size_t syllables(const std::string& word) {
    static const std::u32string vowels = U"aeiouyаеёиоуыэюя";
    size_t n = 0;
    bool inVowel = false;
    for (char32_t c : toU32(lower(word))) {
        const bool v = vowels.find(c) != std::u32string::npos;
        if (v && !inVowel) ++n;
        inVowel = v;
    }
    return n;
}

}  // namespace toy::brain
