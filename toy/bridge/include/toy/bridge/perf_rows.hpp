// Rows of the performance log (docs/protocols/perf-log-v1.md), the same in
// every simulator: one JSON object each, with no names and no words anybody
// said. The host adds the run's id and the rows about its own load.
#pragma once

#include <string>

#include "toy/brain/llm.hpp"
#include "toy/bridge/local_brain_link.hpp"

namespace toy::bridge {

// One request to a language model.
std::string perfCall(const std::string& run, const brain::LlmCall& c);
// One answered turn, with the time each part took.
std::string perfTurn(const std::string& run, const TurnTrace& t);

}  // namespace toy::bridge
