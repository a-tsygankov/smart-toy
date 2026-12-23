#include "toy/brain/moment.hpp"

#include <cstdio>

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
    return std::string(kDays[s.day % 7]) + " " + toString(dayPart(localTime)) + ", " + clock;
}

}  // namespace toy::brain
