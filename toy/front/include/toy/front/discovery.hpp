// Finding the laptop on the home network (front link v1, §3).
//
// The laptop broadcasts a beacon to UDP port 47800 once a second and answers
// a probe sent there. The device takes the laptop's IP address from the
// datagram's sender, not from the payload.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace toy::front {

constexpr uint16_t kDiscoveryPort = 47800;
constexpr uint16_t kDefaultLinkPort = 8765;
constexpr const char* kDefaultLinkPath = "/v1/device";

struct Beacon {
    std::string name;  // the laptop's name, for the screen
    uint16_t port = kDefaultLinkPort;
    std::string path = kDefaultLinkPath;
    // The simulator's status (optional in v1; empty when an older toy-sim sent it).
    std::string os;      // "windows", "macos", "linux"
    std::string state;   // the toy's mode: "idle", "speaking", ...
    bool busy = false;   // a device is linked to it
    std::string device;  // that device's name
    std::string toy;     // the toy's own name, if it has one
    std::string lang;
    uint32_t uptimeS = 0;
};

// The simulators a device has heard lately, for the picker (front link v1 §3).
struct SimEntry {
    std::string ip;
    Beacon beacon;
    uint64_t lastSeenMs = 0;
    std::string key() const { return ip + ":" + std::to_string(beacon.port); }
    std::string label() const { return beacon.name.empty() ? ip : beacon.name; }
};

class SimList {
public:
    explicit SimList(uint32_t expireMs = 5000) : expireMs_(expireMs) {}
    // A beacon from ip; returns true when the simulator is new to the list.
    bool heard(const std::string& ip, const Beacon& b, uint64_t nowMs);
    // Drops simulators not heard for expireMs; true if any went.
    bool expire(uint64_t nowMs);
    // Sorted by name, then address, so rows do not jump around.
    const std::vector<SimEntry>& entries() const { return entries_; }
    const SimEntry* find(const std::string& key) const;
    const SimEntry* findByName(const std::string& name) const;
    // Simulators a device other than `self` is not linked to.
    size_t freeCount(const std::string& self) const;
    void clear() { entries_.clear(); }

private:
    uint32_t expireMs_;
    std::vector<SimEntry> entries_;
};

// Which simulator to connect to, from what has been heard for a while:
// the preferred one (by name) if it is there, else the only free one.
// Returns null when the person has to choose (several) or none is there.
const SimEntry* autoPick(const SimList& list, const std::string& preferredName, const std::string& self);

// {"type":"smarttoy.probe","proto":1,"device":"front-3a9f"}
std::string probeJson(const std::string& device);
// True for a v1 laptop beacon; fills port, path and name (defaults if absent).
bool parseBeacon(const std::string& text, Beacon& out);
// "ws://192.168.1.20:8765/v1/device"
std::string linkUri(const std::string& host, uint16_t port, const std::string& path);
// "192.168.1.20:8765" or "laptop.local" -> host and port (default 8765).
bool parseHostPort(const std::string& s, std::string& host, uint16_t& port);

}  // namespace toy::front
