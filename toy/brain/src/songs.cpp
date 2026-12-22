#include "toy/brain/songs.hpp"

#include <algorithm>

namespace toy::brain {

namespace {

bool hasStem(const std::vector<std::string>& ws, const std::vector<const char*>& stems) {
    for (const auto& w : ws)
        for (const char* s : stems) {
            const std::string k = matchKey(s);
            if (!k.empty() && w.compare(0, k.size(), k) == 0) return true;
        }
    return false;
}

std::string joined(const std::vector<std::string>& ws) {
    std::string s = " ";
    for (const auto& w : ws) s += w + " ";
    return s;
}

bool hasPhrase(const std::string& j, const std::vector<const char*>& phrases) {
    for (const char* p : phrases)
        if (j.find(std::string(" ") + matchKey(p) + " ") != std::string::npos) return true;
    return false;
}

}  // namespace

// Tunes are written around C4..C5, a child's range. Twinkle, Happy Birthday,
// Row Row and Frère Jacques are public-domain tunes (Happy Birthday's words
// and tune were ruled public domain in the US in 2016); "Зайка серенький" and
// "Ладушки" are folk words. Everything marked "own" was written for the toy.
const std::vector<Song>& songs(Lang lang) {
    static const std::vector<Song> ru = {
        {"«Звёздочка»",
         {"звёзд", "звезд", "алфавит", "twinkl"},
         {"Ты:C4:1 го-:C4:1 ри:G4:1 го-:G4:1 ри:A4:1 *звез-:A4:1 *да:G4:2",
          "Све-:F4:1 тишь:F4:1 ве-:E4:1 се-:E4:1 ло:D4:1 *всег-:D4:1 *да:C4:2",
          "Ты:G4:1 над:G4:1 до-:F4:1 мом:F4:1 над:E4:1 *ре-:E4:1 *кой:D4:2",
          "Как:G4:1 фо-:G4:1 на-:F4:1 рик:F4:1 *го-:E4:1 *лу-:E4:1 *бой:D4:2",
          "Ты:C4:1 го-:C4:1 ри:G4:1 го-:G4:1 ри:A4:1 *звез-:A4:1 *да:G4:2",
          "Све-:F4:1 тишь:F4:1 ве-:E4:1 се-:E4:1 ло:D4:1 *всег-:D4:1 *да:C4:2"},
         100.0f, 0, kSongGaps | kSongGuess, 2, 7,
         "tune: Twinkle Twinkle (public domain); words: own"},
        {"«С днём рожденья»",
         {"рожд", "рожден", "именин", "birthday"},
         {"С_днём:G4:0.75 рож-:G4:0.25 день-:A4:1 я:G4:1 те-:C5:1 бя:B4:2",
          "С_днём:G4:0.75 рож-:G4:0.25 день-:A4:1 я:G4:1 те-:D5:1 бя:C5:2",
          "С_днём:G4:0.75 рож-:G4:0.25 день-:G5:1 я:E5:1 {name}:C5:1 {name}:B4:1 {name}:A4:2",
          "С_днём:F5:0.75 рож-:F5:0.25 день-:E5:1 я:C5:1 те-:D5:1 бя:C5:3"},
         110.0f, -5, kSongBirthday | kSongGuess, 2, 99,
         "tune: Happy Birthday (public domain); words: the usual Russian line"},
        {"«Где ты, мишка?»",
         {"мишк", "медвед", "яков", "братец", "жак"},
         {"Где:C4:1 ты:D4:1 миш-:E4:1 ка:C4:1", "Вы-:E4:1 хо-:F4:1 ди:G4:2",
          "Вмес-:G4:0.5 те:A4:0.5 мы:G4:0.5 по-:F4:0.5 пля-:E4:1 шем:C4:1", "Топ:C4:1 топ:G3:1 топ:C4:2"},
         110.0f, 0, kSongEcho | kSongGuess, 3, 8, "tune: Frère Jacques (public domain); words: own"},
        {"«Привет-песенка»",
         {"привет"},
         {"При-:G4:1 вет:E4:1 при-:G4:1 вет:E4:1", "Ля:G4:1 ля:G4:1 ля:E4:2", "Хлоп:G4:1 хлоп:A4:1 хлоп:E4:2",
          "Му:G4:1 ска-:G4:1 жет:A4:1 ко-:G4:1 ров-:E4:1 ка:E4:1", "По-:E4:1 ка:D4:1 по-:E4:1 ка:C4:2"},
         96.0f, 0, kSongEcho, 2, 4, "own words and tune"},
        {"«Зайка серенький»",
         {"зайк", "зайч", "серен"},
         {"Зай-:G4:1 ка:G4:1 се-:E4:1 рень-:E4:1 кий:G4:1 *си-:G4:1 *дит:E4:2",
          "И:A4:1 у-:A4:1 ша-:G4:1 ми:G4:1 *ше-:E4:1 *ве-:D4:1 *лит:C4:2", "Вот:G4:1 так:E4:1 вот:G4:1 так:E4:1",
          "Он:A4:1 у-:A4:1 ша-:G4:1 ми:G4:1 *ше-:E4:1 *ве-:D4:1 *лит:C4:2"},
         104.0f, 0, kSongGaps | kSongGuess, 2, 6, "words: folk; tune: own"},
        {"«Ладушки»",
         {"ладуш", "ладош", "бабушк"},
         {"Ла-:G4:1 душ-:E4:1 ки:E4:1 ла-:G4:1 душ-:E4:1 ки:E4:1",
          "Где:G4:1 бы-:G4:1 ли:E4:1 *у:A4:1 *ба-:G4:1 *буш-:G4:1 *ки:E4:1",
          "Что:G4:1 е-:G4:1 ли:E4:1 *каш-:A4:1 *ку:G4:2",
          "Что:G4:1 пи-:G4:1 ли:E4:1 *про-:A4:0.5 *сто-:A4:0.5 *ква-:G4:0.5 *шку:G4:1.5"},
         100.0f, 0, kSongGaps | kSongGuess, 2, 5, "words: folk; tune: own"},
        {"«Колыбельная»",
         {"колыбел", "баю", "баиньк"},
         {"Ба-:E4:1 ю:G4:1 ба-:E4:1 ю:G4:1 за-:A4:1 сы-:G4:1 пай:E4:3",
          "Глаз-:F4:1 ки:A4:1 ти-:F4:1 хо:A4:1 за-:G4:1 кры-:F4:1 вай:D4:3",
          "Ме-:E4:1 сяц:G4:1 све-:C5:1 тит:B4:1 нам:A4:1 в_ок-:G4:1 но:E4:3",
          "Спать:F4:1 по-:E4:1 ра:D4:1 у-:F4:1 же:E4:1 дав-:D4:1 но:C4:3"},
         72.0f, 0, kSongLullaby | kSongGuess, 2, 99, "own words and tune"},
        {"«Где же ты?»",
         {"про меня", "моё имя"},
         {"Где:C4:1 же:D4:1 {name}:E4:1 {name}:C4:1", "Где:C4:1 же:D4:1 {name}:E4:1 {name}:C4:1",
          "Вот:E4:1 же:F4:1 ты:G4:2", "Вот:E4:1 же:F4:1 ты:G4:2",
          "Бу-:G4:0.5 дем:A4:0.5 петь:G4:0.5 мы:F4:0.5 вмес-:E4:1 те:C4:1",
          "Бу-:G4:0.5 дем:A4:0.5 петь:G4:0.5 мы:F4:0.5 вмес-:E4:1 те:C4:1", "Ты:C4:1 и:G3:1 я:C4:2",
          "Ты:C4:1 и:G3:1 я:C4:2"},
         110.0f, 0, kSongName, 2, 7, "tune: Frère Jacques (public domain); words: own"},
    };
    static const std::vector<Song> en = {
        {"Twinkle, Twinkle, Little Star",
         {"twinkl", "star", "abc", "alphabet", "звёзд", "звезд"},
         {"Twin-:C4:1 kle=kul:C4:1 twin-:G4:1 kle=kul:G4:1 lit-:A4:1 tle=tul:A4:1 *star:G4:2",
          "How:F4:1 I:F4:1 won-:E4:1 der:E4:1 what:D4:1 you:D4:1 *are:C4:2",
          "Up:G4:1 a-=uh:G4:1 bove:F4:1 the:F4:1 world:E4:1 so:E4:1 *high:D4:2",
          "Like:G4:1 a=uh:G4:1 dia-=dye:F4:1 mond:F4:1 in:E4:1 the:E4:1 *sky:D4:2",
          "Twin-:C4:1 kle=kul:C4:1 twin-:G4:1 kle=kul:G4:1 lit-:A4:1 tle=tul:A4:1 *star:G4:2",
          "How:F4:1 I:F4:1 won-:E4:1 der:E4:1 what:D4:1 you:D4:1 *are:C4:2"},
         100.0f, 0, kSongGaps | kSongGuess, 2, 7, "public domain (Jane Taylor, 1806; traditional tune)"},
        {"Happy Birthday",
         {"birthday", "рожд"},
         {"Hap-:G4:0.75 py=pee:G4:0.25 birth-:A4:1 day:G4:1 to:C5:1 you:B4:2",
          "Hap-:G4:0.75 py=pee:G4:0.25 birth-:A4:1 day:G4:1 to:D5:1 you:C5:2",
          "Hap-:G4:0.75 py=pee:G4:0.25 birth-:G5:1 day:E5:1 dear:C5:1 {name}:B4:1 {name}:A4:2",
          "Hap-:F5:0.75 py=pee:F5:0.25 birth-:E5:1 day:C5:1 to:D5:1 you:C5:3"},
         110.0f, -5, kSongBirthday | kSongGuess, 2, 99, "public domain in the US (2016 ruling)"},
        {"Row, Row, Row Your Boat",
         {"row", "boat", "stream"},
         {"Row:C4:1.5 row:C4:1.5 row:C4:1 your:D4:0.5 *boat:E4:1.5",
          "Gent-:E4:1 ly=lee:D4:0.5 down:E4:1 the:F4:0.5 *stream:G4:3",
          "Mer-:C5:0.5 ri-=ree:C5:0.5 ly=lee:C5:0.5 mer-:G4:0.5 ri-=ree:G4:0.5 ly=lee:G4:0.5 "
          "mer-:E4:0.5 ri-=ree:E4:0.5 ly=lee:E4:0.5 mer-:C4:0.5 ri-=ree:C4:0.5 ly=lee:C4:0.5",
          "Life:G4:1 is:F4:0.5 but:E4:1 a=uh:D4:0.5 *dream:C4:3"},
         100.0f, 0, kSongGaps | kSongGuess, 3, 8, "public domain (traditional, 1852)"},
        {"Are You Sleeping",
         {"sleeping", "john", "jacques", "brother", "bells", "ding"},
         {"Are:C4:1 you:D4:1 sleep-:E4:1 ing:C4:1", "Bro-:E4:1 ther:F4:1 John:G4:2",
          "Mor-:G4:0.5 ning:A4:0.5 bells:G4:0.5 are:F4:0.5 ring-:E4:1 ing:C4:1", "Ding:C4:1 dang:G3:1 dong:C4:2"},
         110.0f, 0, kSongEcho | kSongGuess, 3, 8, "public domain (Frère Jacques, traditional)"},
        {"The Hello Song",
         {"hello"},
         {"Hel-:G4:1 lo:E4:1 hel-:G4:1 lo:E4:1", "La:G4:1 la:G4:1 la:E4:2", "Clap:G4:1 your:A4:1 hands:E4:2",
          "Moo:G4:1 says:G4:1 the:A4:1 cow:G4:1", "Bye:E4:1 bye:D4:1 bye:C4:2"},
         96.0f, 0, kSongEcho, 2, 4, "own words and tune"},
        {"The Sleepy Song",
         {"lullab", "sleepy", "bedtime"},
         {"Lul-=lull:E4:1 la=luh:G4:1 lul-=lull:E4:1 la=luh:G4:1 close:A4:1 your:G4:1 eyes:E4:3",
          "Moon:F4:1 is:A4:1 ri-=rye:F4:1 sing:A4:1 in:G4:1 the:F4:1 skies:D4:3",
          "Stars:E4:1 are:G4:1 twink-:C5:1 ling:B4:1 soft:A4:1 and:G4:1 deep:E4:3",
          "Time:F4:1 to:E4:1 rest:D4:1 and:F4:1 time:E4:1 to:D4:1 sleep:C4:3"},
         72.0f, 0, kSongLullaby | kSongGuess, 2, 99, "own words and tune"},
        {"Where Are You?",
         {"about me", "my name"},
         {"Where:C4:1 is:D4:1 {name}:E4:1 {name}:C4:1", "Where:C4:1 is:D4:1 {name}:E4:1 {name}:C4:1",
          "Here:E4:1 you:F4:1 are:G4:2", "Here:E4:1 you:F4:1 are:G4:2",
          "Let:G4:0.5 us:A4:0.5 sing:G4:0.5 to-:F4:0.5 ge-=geh:E4:1 ther:C4:1",
          "Let:G4:0.5 us:A4:0.5 sing:G4:0.5 to-:F4:0.5 ge-=geh:E4:1 ther:C4:1", "You:C4:1 and:G3:1 me:C4:2",
          "You:C4:1 and:G3:1 me:C4:2"},
         110.0f, 0, kSongName, 2, 7, "tune: Frère Jacques (public domain); words: own"},
    };
    return lang == Lang::Ru ? ru : en;
}

std::vector<Note> beforeGap(const std::vector<Note>& line) {
    std::vector<Note> out;
    for (const Note& n : line) {
        if (n.gap) break;
        out.push_back(n);
    }
    return out;
}

std::vector<Note> gapOf(const std::vector<Note>& line) {
    std::vector<Note> out;
    bool in = false;
    for (const Note& n : line) {
        in = in || n.gap;
        if (in) out.push_back(n);
    }
    for (Note& n : out) n.gap = false;
    return out;
}

// The first words of a line, about half of it, ending at a word: a hint.
std::vector<Note> firstWords(const std::vector<Note>& line) {
    std::vector<Note> out;
    size_t sung = 0;
    for (const Note& n : line)
        if (n.midi >= 0) ++sung;
    for (const Note& n : line) {
        out.push_back(n);
        if (n.midi >= 0 && n.wordEnd && out.size() * 2 >= sung) break;
    }
    for (Note& n : out) n.gap = false;
    return out;
}

std::vector<std::vector<Note>> songPieces(const Song& s) {
    std::vector<std::vector<Note>> out;
    for (size_t i = 0; i < s.lines.size(); ++i) {
        std::vector<Note> line = songLine(s, i);
        if (std::any_of(line.begin(), line.end(), [](const Note& n) { return n.slot; })) continue;
        std::vector<Note> whole = line;
        for (Note& n : whole) n.gap = false;
        out.push_back(whole);
        if (std::any_of(line.begin(), line.end(), [](const Note& n) { return n.gap; })) {
            out.push_back(beforeGap(line));
            out.push_back(gapOf(line));
        }
        out.push_back(firstWords(line));
    }
    return out;
}

std::vector<Note> songLine(const Song& s, size_t line) {
    if (line >= s.lines.size()) return {};
    std::vector<Note> notes = parseNotes(s.lines[line]);
    if (!notes.empty()) notes.back().lineEnd = true;
    return notes;
}

int songNamed(const std::string& utterance, Lang lang) {
    const auto ws = words(utterance);
    if (ws.empty()) return -1;
    const std::string j = joined(ws);
    const auto& list = songs(lang);
    for (size_t i = 0; i < list.size(); ++i) {
        for (const char* st : list[i].stems) {
            const std::string k = matchKey(st);
            if (k.find(' ') != std::string::npos ? j.find(" " + k + " ") != std::string::npos : hasStem(ws, {st}))
                return static_cast<int>(i);
        }
    }
    return -1;
}

SongRequest songRequest(const std::string& utterance, Lang lang) {
    SongRequest r;
    const auto ws = words(utterance);
    if (ws.empty()) return r;
    const std::string j = joined(ws);
    const bool singWord = hasStem(ws, {"спой", "споём", "споем", "спеть", "петь", "поём", "поем", "попоём", "попоем",
                                       "песн", "песен", "sing", "song"});
    const bool guessWord =
        hasStem(ws, {"угада", "угадай", "угадыв", "отгада", "отгадыв", "guess"}) || hasPhrase(j, {"name that", "name the"});
    if (guessWord && hasStem(ws, {"мелоди", "песн", "песен", "мотив", "tune", "song", "melod"})) {
        r.ask = SongAsk::GuessTune;
        return r;
    }
    if (hasStem(ws, {"колыбел", "lullab", "bedtime"}) ||
        (singWord && hasStem(ws, {"спат", "сон", "сонн", "сном", "засып", "sleep"}))) {
        r.ask = SongAsk::Lullaby;
        return r;
    }
    if (hasStem(ws, {"рожден", "рожд", "именин", "birthday"}) && (singWord || hasStem(ws, {"поздрав", "happy"}))) {
        r.ask = SongAsk::Birthday;
        // Who it is for: the stem heard, the name sung, the name said "to".
        struct Who {
            const char* stem;
            const char* name;
            const char* to;
        };
        static const Who who[] = {
            {"мам", "мама", "маме"},          {"пап", "папа", "папе"},          {"бабушк", "бабушка", "бабушке"},
            {"бабул", "бабуля", "бабуле"},    {"дедушк", "дедушка", "дедушке"}, {"дедул", "дедуля", "дедуле"},
            {"брат", "братик", "братику"},    {"сестр", "сестрёнка", "сестрёнке"}, {"mommy", "Mommy", "Mommy"},
            {"mom", "Mom", "Mom"},            {"mum", "Mum", "Mum"},            {"daddy", "Daddy", "Daddy"},
            {"dad", "Dad", "Dad"},            {"grandma", "Grandma", "Grandma"}, {"granny", "Granny", "Granny"},
            {"grandpa", "Grandpa", "Grandpa"}, {"brother", "brother", "your brother"},
            {"sister", "sister", "your sister"}};
        for (const Who& w : who)
            if (hasStem(ws, {w.stem})) {
                r.forWhom = w.name;
                r.forWhomTo = w.to;
                break;
            }
        return r;
    }
    if (singWord && (hasPhrase(j, {"про меня", "обо мне", "моё имя", "мое имя", "about me", "my name", "with my name"})))
    {
        r.ask = SongAsk::NameSong;
        return r;
    }
    if (hasStem(ws, {"эхо", "echo"}) || (singWord && hasStem(ws, {"повтор", "repeat", "after"}))) {
        r.ask = SongAsk::Echo;
        return r;
    }
    if (singWord) {
        r.song = songNamed(utterance, lang);
        r.ask = r.song >= 0 ? SongAsk::Title : SongAsk::Any;
        r.together = hasStem(ws, {"вмест", "хором", "together"}) ||
                     hasPhrase(j, {"со мной", "with me", "sing along", "along with"});
        return r;
    }
    (void)lang;
    return r;
}

bool sangGap(const std::string& utterance, const std::vector<Note>& line) {
    std::vector<Note> gap;
    for (const Note& n : line)
        if (n.gap) gap.push_back(n);
    if (gap.empty()) return false;
    const auto want = words(lyrics(gap));
    const auto ws = words(utterance);
    for (const auto& w : want) {
        const std::u32string uw = toU32(w);
        if (uw.size() < 3) continue;
        const std::string head = toUtf8(uw.substr(0, std::min<size_t>(4, uw.size())));
        for (const auto& h : ws)
            if (h.compare(0, head.size(), head) == 0) return true;
    }
    return false;
}

}  // namespace toy::brain
