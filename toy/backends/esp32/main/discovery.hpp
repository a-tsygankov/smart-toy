// Listens for the laptop's UDP beacon on port 47800 and sends probes there
// (front link v1 §3). Non-blocking; call poll() from the app loop.
#pragma once

#include <cstdint>
#include <string>

#include "toy/front/discovery.hpp"

namespace discovery {

bool open(const std::string& device);
void close();
// Sends a probe at most once a second while searching and adds every beacon
// heard to `sims` (then drops the ones not heard for 5 s). Returns true when
// a simulator not in the list before was heard.
bool poll(uint64_t nowMs, bool searching, toy::front::SimList& sims);

}  // namespace discovery
