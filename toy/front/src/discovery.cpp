#include "toy/front/discovery.hpp"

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
    out = b;
    return true;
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
