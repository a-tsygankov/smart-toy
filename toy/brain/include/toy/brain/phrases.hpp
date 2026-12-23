// A reply said phrase by phrase, with a pause after each for the child to
// get a word in (ADR 0011). Pure text; the bridge says the phrases one by one.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "toy/brain/age.hpp"

namespace toy::brain {

struct Phrase {
    std::string text;
    uint32_t pauseMs = 0;  // silence after it; 0 after the last one
};

// Splits at sentence ends. Very short sentences ("Ура!", "Едят?") stay with
// their neighbour, so the toy does not sound chopped. Younger children get
// longer pauses, and a question in the middle of a reply gets a longer one.
std::vector<Phrase> splitPhrases(const std::string& say, AgeBand band);

// How long the child may be quiet in the middle of an answer before the toy
// takes it as finished.
uint32_t endQuietMs(AgeBand band);

}  // namespace toy::brain
