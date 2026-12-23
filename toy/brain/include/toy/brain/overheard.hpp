// What a word said over the toy's own talk means (ADR 0011). People say "ага"
// while listening; that is no reason to stop. "Подожди" is. Anything else is
// the child's turn and goes to the scenario like any other answer.
#pragma once

#include <cstdint>
#include <string>

#include "toy/brain/text.hpp"

namespace toy::brain {

enum class Overheard : uint8_t {
    Nothing,  // no words: a cough, a toy car, or words nobody could make out
    Echo,     // the toy's own words, heard through the speaker
    GoOn,     // "ага", "ух ты": the child is listening, the toy goes on
    Hush,     // "подожди", "тихо", "стоп": stop talking and listen
    Turn,     // something to answer
};

const char* toString(Overheard o);

struct OverheardMoment {
    std::string saying;        // what the toy was saying
    bool asked = false;        // that line ends in a question
    bool questionHeard = false;  // and the toy had already come to it
    bool playing = false;      // a game or a song: "стоп" and "хватит" end it
};

Overheard judgeOverheard(const std::string& text, const OverheardMoment& moment);

}  // namespace toy::brain
