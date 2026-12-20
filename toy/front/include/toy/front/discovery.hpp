// Finding the laptop on the home network (front link v1, §3).
//
// The laptop broadcasts a beacon to UDP port 47800 once a second and answers
// a probe sent there. The device takes the laptop's IP address from the
// datagram's sender, not from the payload.
#pragma once

#include <cstdint>
#include <string>

namespace toy::front {

constexpr uint16_t kDiscoveryPort = 47800;
constexpr uint16_t kDefaultLinkPort = 8765;
constexpr const char* kDefaultLinkPath = "/v1/device";

struct Beacon {
    std::string name;  // the laptop's name, for the screen
    uint16_t port = kDefaultLinkPort;
    std::string path = kDefaultLinkPath;
};

// {"type":"smarttoy.probe","proto":1,"device":"front-3a9f"}
std::string probeJson(const std::string& device);
// True for a v1 laptop beacon; fills port, path and name (defaults if absent).
bool parseBeacon(const std::string& text, Beacon& out);
// "ws://192.168.1.20:8765/v1/device"
std::string linkUri(const std::string& host, uint16_t port, const std::string& path);
// "192.168.1.20:8765" or "laptop.local" -> host and port (default 8765).
bool parseHostPort(const std::string& s, std::string& host, uint16_t& port);

}  // namespace toy::front
