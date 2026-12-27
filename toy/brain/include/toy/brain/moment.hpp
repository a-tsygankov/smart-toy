// The moment a conversation happens in: the time of day and how long it has
// been since the child last spoke (ADR 0012). Local time comes from the host as
// "2026-12-23T08:10"; without it nothing here is known and the toy keeps to
// greetings that fit any time.
#pragma once

#include <cstdint>
#include <string>

namespace toy::brain {

enum class DayPart : uint8_t { Unknown, Morning, Day, Evening, Night };
const char* toString(DayPart p);

// Morning 5-11, day 11-17, evening 17-21, night 21-5.
DayPart dayPart(const std::string& localTime);

// Minutes from one local time to a later one; -1 if either is unreadable or
// the clock went back.
int64_t minutesBetween(const std::string& from, const std::string& to);

// "Wednesday morning, 2026-12-23, 08:10", or "" if unknown; for the prompt.
std::string describeMoment(const std::string& localTime);

// "Going to Granny's tomorrow" said on day ("2026-12-23") is "Going to
// Granny's on December 24": a memory read later must not count from the day it
// is read. Russian and English; also today, yesterday, tonight, the day after
// tomorrow. The text stays as it is when day is unreadable.
std::string withDates(const std::string& text, const std::string& day);
// The way back for saying it aloud on today: "Going to Granny's today".
std::string withDayWords(const std::string& text, const std::string& today);
// Whether a text names a date ("on December 24", "24 декабря").
bool hasDate(const std::string& text);
// How long ago the last date in a text was, for one said on day: -1 if it has
// none or it is still to come (today is 0).
int daysSince(const std::string& text, const std::string& day, const std::string& today);

// The local time so many minutes later (or earlier); "" if unreadable.
std::string addMinutes(const std::string& localTime, int64_t minutes);
// Whole calendar days from one local time or day to another, negative when it
// is earlier. False if either is unreadable.
bool daysApart(const std::string& from, const std::string& to, int& out);
// The dates in a text said on day, all moved by so many days.
std::string moveDates(const std::string& text, const std::string& day, int days);

}  // namespace toy::brain
