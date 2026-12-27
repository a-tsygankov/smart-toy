#include "toy/brain/moment.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "toy/brain/practice.hpp"  // addDays
#include "toy/brain/text.hpp"

namespace toy::brain {
namespace {

struct Stamp {
    int64_t day = 0;  // since 1970-01-01
    int hour = 0, minute = 0;
};

bool parse(const std::string& s, Stamp& out) {
    int y = 0, m = 0, d = 0, h = 0, mi = 0;
    if (std::sscanf(s.c_str(), "%4d-%2d-%2dT%2d:%2d", &y, &m, &d, &h, &mi) != 5) return false;
    if (y < 1970 || m < 1 || m > 12 || d < 1 || d > 31 || h < 0 || h > 23 || mi < 0 || mi > 59) return false;
    // Days from civil (Howard Hinnant's algorithm, public domain).
    const int64_t yy = m <= 2 ? y - 1 : y;
    const int64_t era = yy / 400, yoe = yy - era * 400;
    const int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    out.day = era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
    out.hour = h;
    out.minute = mi;
    return true;
}

}  // namespace

const char* toString(DayPart p) {
    switch (p) {
        case DayPart::Unknown: return "";
        case DayPart::Morning: return "morning";
        case DayPart::Day: return "daytime";
        case DayPart::Evening: return "evening";
        case DayPart::Night: return "night";
    }
    return "";
}

DayPart dayPart(const std::string& localTime) {
    Stamp s;
    if (!parse(localTime, s)) return DayPart::Unknown;
    if (s.hour >= 5 && s.hour < 11) return DayPart::Morning;
    if (s.hour >= 11 && s.hour < 17) return DayPart::Day;
    if (s.hour >= 17 && s.hour < 21) return DayPart::Evening;
    return DayPart::Night;
}

int64_t minutesBetween(const std::string& from, const std::string& to) {
    Stamp a, b;
    if (!parse(from, a) || !parse(to, b)) return -1;
    const int64_t m = (b.day - a.day) * 1440 + (b.hour - a.hour) * 60 + (b.minute - a.minute);
    return m < 0 ? -1 : m;
}

std::string describeMoment(const std::string& localTime) {
    Stamp s;
    if (!parse(localTime, s)) return "";
    static const char* const kDays[] = {"Thursday", "Friday", "Saturday", "Sunday", "Monday", "Tuesday", "Wednesday"};
    char clock[8];
    std::snprintf(clock, sizeof clock, "%02d:%02d", s.hour % 24, s.minute % 60);
    return std::string(kDays[s.day % 7]) + " " + toString(dayPart(localTime)) + ", " + localTime.substr(0, 10) + ", " + clock;
}

namespace {
const char* const kMonthsEn[] = {"January", "February", "March",     "April",   "May",      "June",
                                 "July",    "August",   "September", "October", "November", "December"};
const char* const kMonthsRu[] = {"января", "февраля", "марта",    "апреля",  "мая",    "июня",
                                 "июля",   "августа", "сентября", "октября", "ноября", "декабря"};

bool parseDay(const std::string& day, int64_t& out) {
    Stamp s;
    if (day.size() != 10 || !parse(day + "T00:00", s)) return false;
    out = s.day;
    return true;
}

struct Date {
    int month = 0, day = 0;  // 1-12, 1-31
};

// parse()'s way back: civil from days.
Date dateOf(int64_t days) {
    const int64_t z = days + 719468, era = z / 146097, doe = z - era * 146097;
    const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
    return {static_cast<int>(mp < 10 ? mp + 3 : mp - 9), static_cast<int>(doy - (153 * mp + 2) / 5 + 1)};
}

std::string sayDate(int64_t days, Lang lang) {
    const Date d = dateOf(days);
    return lang == Lang::Ru ? std::to_string(d.day) + " " + kMonthsRu[d.month - 1]
                            : std::string(kMonthsEn[d.month - 1]) + " " + std::to_string(d.day);
}

// A text cut into words (letters and digits) and what stands between them, so
// that it can be put together again unchanged.
struct Piece {
    std::string text, key;  // key: in lower case, "" between words
};

std::vector<Piece> pieces(const std::string& text) {
    const auto inWord = [](char32_t c) {
        return (c >= U'0' && c <= U'9') || (c >= U'a' && c <= U'z') || (c >= U'A' && c <= U'Z') || (c >= 0x400 && c <= 0x4FF);
    };
    std::vector<Piece> v;
    std::u32string part;
    bool word = false;
    const auto flush = [&] {
        if (part.empty()) return;
        const std::string s = toUtf8(part);
        v.push_back({s, word ? lower(s) : ""});
        part.clear();
    };
    for (const char32_t c : toU32(text)) {
        if (inWord(c) != word) flush();
        word = inWord(c);
        part += c;
    }
    flush();
    return v;
}

std::string joined(const std::vector<Piece>& v) {
    std::string s;
    for (const auto& p : v) s += p.text;
    return s;
}

// The words from i on, one space between them.
bool phraseAt(const std::vector<Piece>& v, size_t i, const std::vector<std::string>& w) {
    for (size_t k = 0; k < w.size(); ++k) {
        if (i + 2 * k >= v.size() || v[i + 2 * k].key != w[k]) return false;
        if (k && v[i + 2 * k - 1].text != " ") return false;
    }
    // "tomorrow's party", "tomorrow-ish": another word.
    const size_t after = i + 2 * w.size() - 1;
    if (after + 1 < v.size()) {
        const std::string& s = v[after].text;
        if (s == "'" || s == "’" || s == "-") return false;
    }
    return i == 0 || v[i - 1].text != "-";
}

void replace(std::vector<Piece>& v, size_t i, size_t words, std::string with) {
    const std::string& old = v[i].text;
    if (old != v[i].key) {  // it began with a capital: so does the new one
        std::u32string u = toU32(with);
        if (!u.empty() && u[0] >= U'a' && u[0] <= U'z') u[0] -= U'a' - U'A';
        with = toUtf8(u);
    }
    v[i] = {std::move(with), "."};
    v.erase(v.begin() + static_cast<std::ptrdiff_t>(i) + 1, v.begin() + static_cast<std::ptrdiff_t>(i + 2 * words - 1));
}

struct DayWord {
    std::vector<std::string> words;
    int days;
    Lang lang;
    const char* before = "on ";  // in English
};
// Longer ones first.
const std::vector<DayWord>& dayWords() {
    static const std::vector<DayWord> k = [] {
        std::vector<DayWord> v = {{{"the", "day", "after", "tomorrow"}, 2, Lang::En},
                                  {{"day", "after", "tomorrow"}, 2, Lang::En},
                                  {{"the", "day", "before", "yesterday"}, -2, Lang::En},
                                  {{"day", "before", "yesterday"}, -2, Lang::En}};
        const std::pair<const char*, int> days[] = {{"tomorrow", 1}, {"yesterday", -1}};
        for (const auto& [word, n] : days) {
            v.push_back({{word, "morning"}, n, Lang::En, "on the morning of "});
            v.push_back({{word, "afternoon"}, n, Lang::En, "on the afternoon of "});
            v.push_back({{word, "evening"}, n, Lang::En, "on the evening of "});
            v.push_back({{word, "night"}, n, Lang::En, "on the evening of "});
            v.push_back({{word}, n, Lang::En});
        }
        v.push_back({{"tonight"}, 0, Lang::En, "on the evening of "});
        v.push_back({{"today"}, 0, Lang::En});
        v.push_back({{"послезавтра"}, 2, Lang::Ru});
        v.push_back({{"завтра"}, 1, Lang::Ru});
        v.push_back({{"сегодня"}, 0, Lang::Ru});
        v.push_back({{"вчера"}, -1, Lang::Ru});
        v.push_back({{"позавчера"}, -2, Lang::Ru});
        return v;
    }();
    return k;
}

// A date at i: "December 24", "24 декабря". 0 words: none.
size_t dateAt(const std::vector<Piece>& v, size_t i, Date& out, Lang& lang) {
    if (i + 2 >= v.size() || v[i + 1].text != " ") return 0;
    const auto month = [](const std::string& key, const char* const* names) {
        for (int m = 0; m < 12; ++m)
            if (key == lower(names[m])) return m + 1;
        return 0;
    };
    const auto number = [](const std::string& s) {
        const bool digits = !s.empty() && s.size() <= 2 && std::all_of(s.begin(), s.end(), [](char c) { return c >= '0' && c <= '9'; });
        const int n = digits ? std::atoi(s.c_str()) : 0;
        return n <= 31 ? n : 0;
    };
    lang = Lang::En;
    out = {month(v[i].key, kMonthsEn), number(v[i + 2].key)};
    if (out.month && out.day) return 2;
    lang = Lang::Ru;
    out = {month(v[i + 2].key, kMonthsRu), number(v[i].key)};
    return out.month && out.day ? 2 : 0;
}

// The nearest such date to the day it was said: a year is never told.
bool nearest(const Date& d, int64_t said, int64_t& out) {
    for (int64_t off = 0; off <= 183; ++off)
        for (const int64_t at : {said + off, said - off})
            if (const Date x = dateOf(at); x.month == d.month && x.day == d.day) {
                out = at;
                return true;
            }
    return false;
}
}  // namespace

std::string withDates(const std::string& text, const std::string& day) {
    int64_t from = 0;
    if (!parseDay(day, from)) return text;
    std::vector<Piece> v = pieces(text);
    bool changed = false;
    for (size_t i = 0; i < v.size(); ++i) {
        if (v[i].key.empty()) continue;
        for (const auto& w : dayWords()) {
            if (!phraseAt(v, i, w.words)) continue;
            std::string before = w.lang == Lang::Ru ? "" : w.before;
            // "until tomorrow", "Today is her birthday": no "on".
            static const char* const kNoOn[] = {"until", "till", "for", "from", "since", "by", "before", "after"};
            static const char* const kSubject[] = {"is", "was"};
            const size_t next = i + 2 * w.words.size();
            const auto among = [](const auto& list, const std::string& s) {
                return std::any_of(std::begin(list), std::end(list), [&](const char* x) { return s == x; });
            };
            if (before == "on " && ((i >= 2 && among(kNoOn, v[i - 2].key)) || (i == 0 && next < v.size() && among(kSubject, v[next].key))))
                before.clear();
            replace(v, i, w.words.size(), before + sayDate(from + w.days, w.lang));
            changed = true;
            break;
        }
    }
    return changed ? joined(v) : text;
}

std::string withDayWords(const std::string& text, const std::string& today) {
    int64_t now = 0;
    if (!parseDay(today, now)) return text;
    std::vector<Piece> v = pieces(text);
    bool changed = false;
    for (size_t i = 0; i < v.size(); ++i) {
        Date d;
        Lang lang = Lang::En;
        size_t n = dateAt(v, i, d, lang), at = i;
        if (!n) continue;
        const char* const* say = nullptr;
        static const char* const kSay[2][3] = {{"вчера", "сегодня", "завтра"}, {"yesterday", "today", "tomorrow"}};
        for (int k = -1; k <= 1; ++k) {
            const Date near = dateOf(now + k);
            if (near.month == d.month && near.day == d.day) say = &kSay[lang == Lang::Ru ? 0 : 1][k + 1];
        }
        if (!say) continue;
        if (lang == Lang::En && i >= 2 && v[i - 1].text == " ") {
            if (v[i - 2].key == "of") continue;  // "on the morning of December 24" stays
            if (v[i - 2].key == "on") {
                at = i - 2;
                ++n;
            }
        }
        const bool first = at == 0;
        replace(v, at, n, *say);
        if (first) {
            std::u32string u = toU32(v[0].text);  // a sentence begins with a capital
            if (u[0] >= U'a' && u[0] <= U'z') u[0] -= U'a' - U'A';
            if (u[0] >= U'а' && u[0] <= U'я') u[0] -= U'а' - U'А';
            v[0].text = toUtf8(u);
        }
        i = at;
        changed = true;
    }
    return changed ? joined(v) : text;
}

bool hasDate(const std::string& text) {
    const std::vector<Piece> v = pieces(text);
    Date d;
    Lang lang = Lang::En;
    for (size_t i = 0; i < v.size(); ++i)
        if (dateAt(v, i, d, lang)) return true;
    return false;
}

int daysSince(const std::string& text, const std::string& day, const std::string& today) {
    int64_t said = 0, now = 0;
    if (!parseDay(day, said) || !parseDay(today, now)) return -1;
    const std::vector<Piece> v = pieces(text);
    int64_t last = 0;
    bool any = false;
    for (size_t i = 0; i < v.size(); ++i) {
        Date d;
        Lang lang = Lang::En;
        if (!dateAt(v, i, d, lang)) continue;
        int64_t at = 0;
        if (!nearest(d, said, at)) continue;
        last = any ? std::max(last, at) : at;
        any = true;
    }
    return any && now >= last ? static_cast<int>(now - last) : -1;
}

std::string moveDates(const std::string& text, const std::string& day, int days) {
    int64_t said = 0;
    if (!days || !parseDay(day, said)) return text;
    std::vector<Piece> v = pieces(text);
    bool changed = false;
    for (size_t i = 0; i < v.size(); ++i) {
        Date d;
        Lang lang = Lang::En;
        int64_t at = 0;
        const size_t n = dateAt(v, i, d, lang);
        if (!n || !nearest(d, said, at)) continue;
        replace(v, i, n, sayDate(at + days, lang));
        changed = true;
    }
    return changed ? joined(v) : text;
}

std::string addMinutes(const std::string& localTime, int64_t minutes) {
    Stamp s;
    if (!parse(localTime, s)) return "";
    const int64_t all = s.day * 1440 + s.hour * 60 + s.minute + minutes;
    if (all < 0) return "";
    const int left = static_cast<int>(all % 1440);
    char clock[32];
    std::snprintf(clock, sizeof clock, "T%02d:%02d", left / 60, left % 60);
    return addDays("1970-01-01", static_cast<int>(all / 1440)) + clock;
}

bool daysApart(const std::string& from, const std::string& to, int& out) {
    int64_t a = 0, b = 0;
    if (!parseDay(from.substr(0, 10), a) || !parseDay(to.substr(0, 10), b)) return false;
    out = static_cast<int>(b - a);
    return true;
}

}  // namespace toy::brain
