// How the toy feels while it says a reply: shown on its face (the core's
// Mood in brain_link.hpp has the same names, in the same order).
//
// The LLM names a mood with its reaction; without one (offline, or the
// scripted introduction) guessMood picks one from the reply itself.
#pragma once

#include <cstdint>
#include <string>

namespace toy::brain {

enum class Mood : uint8_t { Neutral, Happy, Excited, Sad, Surprised, Curious, Sleepy, Caring };

const char* toString(Mood m);
bool parseMood(const std::string& s, Mood& out);

struct Reply;
struct Understanding;

// The mood for a reply: a concern is always met with care; then the LLM's
// mood; then a game answer (right: excited); then the words and the scene
// (a celebration is excited, a question curious, "!" happy).
Mood guessMood(const Reply& r, const Understanding* u);

}  // namespace toy::brain
