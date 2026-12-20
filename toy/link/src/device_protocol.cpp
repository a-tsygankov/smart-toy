#include "toy/link/device_protocol.hpp"

#include <cmath>
#include <cstdio>

#include "toy/brain/json.hpp"

namespace toy::link {

std::vector<uint8_t> encodeAudio(const AudioFrame& f) {
    std::vector<uint8_t> out(4 + f.pcm.size() * 2);
    out[0] = f.kind;
    out[1] = f.flags;
    out[2] = static_cast<uint8_t>(f.seq & 0xFF);
    out[3] = static_cast<uint8_t>(f.seq >> 8);
    for (size_t i = 0; i < f.pcm.size(); ++i) {
        const auto v = static_cast<uint16_t>(f.pcm[i]);
        out[4 + i * 2] = static_cast<uint8_t>(v & 0xFF);
        out[5 + i * 2] = static_cast<uint8_t>(v >> 8);
    }
    return out;
}

bool decodeAudio(const uint8_t* data, size_t len, AudioFrame& out) {
    if (len < 4 || (len - 4) % 2 != 0) return false;
    out.kind = data[0];
    out.flags = data[1];
    out.seq = static_cast<uint16_t>(data[2] | (data[3] << 8));
    out.pcm.resize((len - 4) / 2);
    for (size_t i = 0; i < out.pcm.size(); ++i)
        out.pcm[i] = static_cast<int16_t>(static_cast<uint16_t>(data[4 + i * 2] | (data[5 + i * 2] << 8)));
    return true;
}

std::string quote(const std::string& s) { return brain::json::quote(s); }

std::string quoteList(const std::vector<std::string>& items) {
    std::string out = "[";
    for (size_t i = 0; i < items.size(); ++i) out += (i ? "," : "") + quote(items[i]);
    return out + "]";
}

void Json::key(const char* k) {
    if (body_.size() > 1) body_ += ',';
    body_ += quote(k);
    body_ += ':';
}

Json& Json::str(const char* k, const std::string& v) {
    key(k);
    body_ += quote(v);
    return *this;
}

Json& Json::num(const char* k, double v) {
    key(k);
    if (!std::isfinite(v)) v = 0;
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.3g", v);
    body_ += buf;
    return *this;
}

Json& Json::integer(const char* k, long long v) {
    key(k);
    body_ += std::to_string(v);
    return *this;
}

Json& Json::boolean(const char* k, bool v) {
    key(k);
    body_ += v ? "true" : "false";
    return *this;
}

Json& Json::raw(const char* k, const std::string& json) {
    key(k);
    body_ += json;
    return *this;
}

bool DeviceHello::has(const std::string& cap) const {
    for (const auto& c : caps)
        if (c == cap) return true;
    return false;
}

std::string messageType(const std::string& text) {
    brain::json::Value v;
    if (!brain::json::parse(text, v) || !v.isObject()) return "";
    return v.getString("type");
}

bool parseHello(const std::string& text, DeviceHello& out, std::string& error) {
    brain::json::Value v;
    if (!brain::json::parse(text, v) || !v.isObject() || v.getString("type") != "hello") {
        error = "expected hello";
        return false;
    }
    out = DeviceHello{};
    out.proto = static_cast<int>(v["proto"].num());
    out.device = v.getString("device", "device");
    out.fw = v.getString("fw");
    out.role = v.getString("role", "front");
    out.token = v.getString("token");
    const auto& d = v["display"];
    if (d.isObject()) {
        if (d["w"].isNumber()) out.width = static_cast<int>(d["w"].num());
        if (d["h"].isNumber()) out.height = static_cast<int>(d["h"].num());
        out.shape = d.getString("shape", out.shape);
    }
    const auto& a = v["audio"];
    if (a.isObject()) {
        if (a["rate"].isNumber()) out.rate = static_cast<int>(a["rate"].num());
        out.fullDuplex = a["full_duplex"].isBool() && a["full_duplex"].boolean();
        const std::string fmt = a.getString("format", "pcm16le");
        if (fmt != "pcm16le") {
            error = "unsupported audio format " + fmt;
            return false;
        }
    }
    for (const auto& c : v["caps"].items())
        if (c.isString()) out.caps.push_back(c.str());
    return true;
}

const char* hostOs() {
#if defined(_WIN32)
    return "windows";
#elif defined(__APPLE__)
    return "macos";
#elif defined(__linux__)
    return "linux";
#else
    return "other";
#endif
}

std::string beaconJson(const std::string& name, const std::string& host, uint16_t port, const SimStatus* status) {
    Json j;
    j.str("type", "smarttoy.sim")
        .integer("proto", kProtocolVersion)
        .str("name", name)
        .str("host", host)
        .integer("port", port)
        .str("path", kDevicePath);
    if (status) {
        j.str("os", status->os.empty() ? hostOs() : status->os)
            .str("state", status->state)
            .boolean("busy", !status->device.empty())
            .str("device", status->device)
            .str("toy", status->toy)
            .str("lang", status->lang)
            .integer("uptime_s", status->uptimeS);
    }
    return j.done();
}

std::string probeJson() { return Json().str("type", "smarttoy.probe").integer("proto", kProtocolVersion).done(); }

}  // namespace toy::link
