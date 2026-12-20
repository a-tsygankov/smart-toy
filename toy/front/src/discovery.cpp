#include "toy/front/discovery.hpp"

#include <algorithm>
#include <cstdlib>

#include "toy/brain/json.hpp"

namespace toy::front {

namespace json = toy::brain::json;

std::string probeJson(const std::string& device) {
    return "{\"type\":\"smarttoy.probe\",\"proto\":1,\"device\":" + json::quote(device) + "}";
}

bool parseBeacon(const std::string& text, Beacon& out) {
    json::Value m;
    if (!json::parse(text, m) || !m.isObject()) return false;
    if (m.getString("type") != "smarttoy.sim") return false;
    if (!m["proto"].isNumber() || m["proto"].num() != 1) return false;
    Beacon b;
    b.name = m.getString("name");
    if (m["port"].isNumber() && m["port"].num() > 0 && m["port"].num() < 65536) b.port = static_cast<uint16_t>(m["port"].num());
    const std::string path = m.getString("path");
    if (!path.empty() && path[0] == '/') b.path = path;
    b.os = m.getString("os");
    b.state = m.getString("state");
    b.device = m.getString("device");
    b.busy = m["busy"].isBool() ? m["busy"].boolean() : !b.device.empty();
    b.toy = m.getString("toy");
    b.lang = m.getString("lang");
    if (m["uptime_s"].isNumber() && m["uptime_s"].num() >= 0) b.uptimeS = static_cast<uint32_t>(m["uptime_s"].num());
    out = b;
    return true;
}

bool SimList::heard(const std::string& ip, const Beacon& b, uint64_t nowMs) {
    const std::string key = ip + ":" + std::to_string(b.port);
    for (auto& e : entries_)
        if (e.key() == key) {
            e.beacon = b;
            e.lastSeenMs = nowMs;
            return false;
        }
    entries_.push_back({ip, b, nowMs});
    std::sort(entries_.begin(), entries_.end(), [](const SimEntry& a, const SimEntry& c) {
        return a.label() != c.label() ? a.label() < c.label() : a.key() < c.key();
    });
    return true;
}

bool SimList::expire(uint64_t nowMs) {
    const size_t before = entries_.size();
    entries_.erase(std::remove_if(entries_.begin(), entries_.end(),
                                  [&](const SimEntry& e) { return nowMs - e.lastSeenMs > expireMs_; }),
                   entries_.end());
    return entries_.size() != before;
}

const SimEntry* SimList::find(const std::string& key) const {
    for (const auto& e : entries_)
        if (e.key() == key) return &e;
    return nullptr;
}

const SimEntry* SimList::findByName(const std::string& name) const {
    if (name.empty()) return nullptr;
    for (const auto& e : entries_)
        if (e.beacon.name == name) return &e;
    return nullptr;
}

size_t SimList::freeCount(const std::string& self) const {
    size_t n = 0;
    for (const auto& e : entries_)
        if (!e.beacon.busy || e.beacon.device == self) ++n;
    return n;
}

const SimEntry* autoPick(const SimList& list, const std::string& preferredName, const std::string& self) {
    if (const SimEntry* p = list.findByName(preferredName)) return p;
    if (list.entries().size() == 1) return &list.entries().front();  // the only one, even if busy (it says so)
    if (list.freeCount(self) != 1) return nullptr;  // several free: the person chooses
    for (const auto& e : list.entries())
        if (!e.beacon.busy || e.beacon.device == self) return &e;
    return nullptr;
}

std::string linkUri(const std::string& host, uint16_t port, const std::string& path) {
    return "ws://" + host + ":" + std::to_string(port) + (path.empty() ? std::string(kDefaultLinkPath) : path);
}

bool parseHostPort(const std::string& s, std::string& host, uint16_t& port) {
    if (s.empty() || s.find_first_of(" /") != std::string::npos) return false;
    const size_t colon = s.rfind(':');
    if (colon == std::string::npos) {
        host = s;
        port = kDefaultLinkPort;
        return true;
    }
    const std::string p = s.substr(colon + 1);
    char* end = nullptr;
    const long v = std::strtol(p.c_str(), &end, 10);
    if (p.empty() || *end || v <= 0 || v > 65535 || colon == 0) return false;
    host = s.substr(0, colon);
    port = static_cast<uint16_t>(v);
    return true;
}

}  // namespace toy::front
