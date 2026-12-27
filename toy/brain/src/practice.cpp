#include "toy/brain/practice.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace toy::brain {
namespace {

// Days between repeats; after the last one goes well the sum is learnt.
constexpr int kGaps[] = {1, 3, 7, 14, 30};
constexpr int kStages = static_cast<int>(sizeof kGaps / sizeof kGaps[0]);

bool digits(const std::string& s, size_t from, size_t n) {
    for (size_t i = from; i < from + n; ++i)
        if (i >= s.size() || s[i] < '0' || s[i] > '9') return false;
    return true;
}

bool isMonth(const std::string& s) {
    if (s.size() != 7 || !digits(s, 0, 4) || s[4] != '-' || !digits(s, 5, 2)) return false;
    const int m = std::atoi(s.c_str() + 5);
    return m >= 1 && m <= 12;
}

bool isDay(const std::string& s) {
    if (s.size() != 10 || !isMonth(s.substr(0, 7)) || s[7] != '-' || !digits(s, 8, 2)) return false;
    const int d = std::atoi(s.c_str() + 8);
    return d >= 1 && d <= 31;
}

// A whole number from 0 to max; -1 for anything else.
int count(const std::string& s, int max) {
    if (s.empty() || s.size() > 6 || !digits(s, 0, s.size())) return -1;
    const int v = std::atoi(s.c_str());
    return v <= max ? v : -1;
}

std::vector<std::string> split(const std::string& v) {
    std::vector<std::string> out;
    std::istringstream in(v);
    for (std::string part; std::getline(in, part, '|');) out.push_back(part);
    return out;
}

// The month n before this one.
std::string monthsBefore(const std::string& month, int n) {
    const int at = std::atoi(month.substr(0, 4).c_str()) * 12 + std::atoi(month.c_str() + 5) - 1 - n;
    char out[32];
    std::snprintf(out, sizeof out, "%04d-%02d", at / 12, at % 12 + 1);
    return out;
}

}  // namespace

std::string addDays(const std::string& day, int days) {
    if (!isDay(day)) return "";
    // Days from civil and back (Howard Hinnant's algorithms, public domain).
    const int m = std::atoi(day.c_str() + 5), d = std::atoi(day.c_str() + 8);
    const int64_t y = std::atoi(day.substr(0, 4).c_str()) - (m <= 2 ? 1 : 0);
    const int64_t era = y / 400, yoe = y - era * 400;
    const int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const int64_t z = era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy + days;
    if (z < 0) return "";
    const int64_t era2 = z / 146097, doe = z - era2 * 146097;
    const int64_t yoe2 = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int64_t doy2 = doe - (365 * yoe2 + yoe2 / 4 - yoe2 / 100), mp = (5 * doy2 + 2) / 153;
    const int dd = static_cast<int>(doy2 - (153 * mp + 2) / 5 + 1), mm = static_cast<int>(mp < 10 ? mp + 3 : mp - 9);
    const int yy = static_cast<int>(yoe2 + era2 * 400 + (mm <= 2 ? 1 : 0));
    char out[48];
    std::snprintf(out, sizeof out, "%04d-%02d-%02d", yy, mm, dd);
    return out;
}

std::string Sum::key() const { return op ? std::to_string(a) + op + std::to_string(b) : ""; }

std::optional<Sum> Sum::parse(const std::string& key) {
    const size_t at = key.find_first_of("+-x:");
    if (at == std::string::npos) return std::nullopt;
    const int a = count(key.substr(0, at), 999), b = count(key.substr(at + 1), 999);
    if (a < 0 || b < 0 || (key[at] == '-' && b > a) || (key[at] == ':' && (b == 0 || a % b))) return std::nullopt;
    return Sum{key[at], a, b};
}

void Practice::record(const Sum& s, SumOutcome o, const std::string& today) {
    if (!on || !s.op || !isDay(today)) return;
    const std::string month = today.substr(0, 7);
    auto m = std::find_if(months.begin(), months.end(), [&](const MathsMonth& x) { return x.month == month && x.op == s.op; });
    if (m == months.end()) m = months.insert(months.end(), {month, s.op});
    int& n = o == SumOutcome::Alone ? m->alone : o == SumOutcome::Helped ? m->helped : m->told;
    n = std::min(n + 1, 99999);

    const auto h = std::find_if(hard.begin(), hard.end(), [&](const HardSum& x) { return x.sum.same(s); });
    if (o != SumOutcome::Alone) {
        const HardSum again{s, 0, addDays(today, kGaps[0]), today};
        if (h != hard.end()) {
            *h = again;
            return;
        }
        if (hard.size() >= kMaxHard)  // the one known best makes room
            hard.erase(std::max_element(hard.begin(), hard.end(),
                                        [](const HardSum& a, const HardSum& b) { return a.stage < b.stage; }));
        hard.push_back(again);
        return;
    }
    if (h == hard.end()) return;
    if (h->due > today) return;  // met by chance, too soon to tell
    if (++h->stage >= kStages) {
        hard.erase(h);
        return;
    }
    h->due = addDays(today, kGaps[h->stage]);
    h->last = today;
}

std::optional<Sum> Practice::due(const std::string& today, const std::function<bool(const Sum&)>& fits) const {
    if (!on || !isDay(today)) return std::nullopt;
    const HardSum* best = nullptr;
    for (const auto& h : hard)
        if (h.due <= today && (!best || h.due < best->due) && fits(h.sum)) best = &h;
    return best ? std::optional<Sum>(best->sum) : std::nullopt;
}

bool Practice::expire(const std::string& today) {
    if (!isDay(today)) return false;
    const size_t before = hard.size() + months.size();
    const std::string oldest = addDays(today, -kKeepDays), first = monthsBefore(today.substr(0, 7), kKeepMonths - 1);
    hard.erase(std::remove_if(hard.begin(), hard.end(), [&](const HardSum& h) { return h.last < oldest; }), hard.end());
    months.erase(std::remove_if(months.begin(), months.end(), [&](const MathsMonth& m) { return m.month < first; }),
                 months.end());
    return hard.size() + months.size() != before;
}

bool Practice::readyForMore() const {
    int alone = 0, all = 0;
    for (const auto& m : months) {
        if (m.op == 'x' || m.op == ':') continue;
        alone += m.alone;
        all += m.alone + m.helped + m.told;
    }
    return on && alone >= 20 && alone * 5 >= all * 4;
}

std::string Practice::serialize() const {
    std::ostringstream o;
    if (!on) o << "practice=0\n";
    if (!tellAnswers) o << "homework=hints\n";
    // sum=<sum>|<repeats that went well>|<comes back>|<last asked>
    for (const auto& h : hard) o << "sum=" << h.sum.key() << "|" << h.stage << "|" << h.due << "|" << h.last << "\n";
    // maths=<month>|<kind>|<alone>|<helped>|<told>
    for (const auto& m : months)
        o << "maths=" << m.month << "|" << m.op << "|" << m.alone << "|" << m.helped << "|" << m.told << "\n";
    return o.str();
}

bool Practice::read(const std::string& key, const std::string& value) {
    if (key == "practice") {
        on = value != "0";
        return true;
    }
    if (key == "homework") {
        tellAnswers = value != "hints";
        return true;
    }
    if (key != "sum" && key != "maths") return false;
    const auto f = split(value);
    if (key == "sum") {
        if (f.size() != 4 || hard.size() >= kMaxHard) return true;
        const auto s = Sum::parse(f[0]);
        const int stage = count(f[1], kStages - 1);
        if (s && stage >= 0 && isDay(f[2]) && isDay(f[3])) hard.push_back({*s, stage, f[2], f[3]});
        return true;
    }
    if (f.size() != 5 || f[1].size() != 1 || !isMonth(f[0]) || std::string("+-x:").find(f[1]) == std::string::npos) return true;
    const int alone = count(f[2], 99999), helped = count(f[3], 99999), told = count(f[4], 99999);
    if (alone >= 0 && helped >= 0 && told >= 0 && months.size() < 100) months.push_back({f[0], f[1][0], alone, helped, told});
    return true;
}

}  // namespace toy::brain
