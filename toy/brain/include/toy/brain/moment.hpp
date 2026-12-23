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

// "Wednesday morning, 08:10", or "" if unknown; for the prompt.
std::string describeMoment(const std::string& localTime);

}  // namespace toy::brain
