// Listens for the laptop's UDP beacon on port 47800 and sends probes there
// (front link v1 §3). Non-blocking; call poll() from the app loop.
#pragma once

#include <cstdint>
#include <string>

#include "toy/front/discovery.hpp"

namespace discovery {

struct Found {
    std::string ip;  // from the datagram's sender
    toy::front::Beacon beacon;
};

bool open(const std::string& device);
void close();
// Sends a probe at most once a second while searching. Returns true when a
// beacon has been heard since the last call (out = the latest one).
bool poll(uint64_t nowMs, bool searching, Found& out);

}  // namespace discovery
