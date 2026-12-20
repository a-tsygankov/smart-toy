// What the front end keeps in NVS (namespace "front", front link v1 §2):
// up to three Wi-Fi networks, an optional fixed laptop address, the pairing
// token, the device name, the volume cap and the preferred simulator.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct WifiNetwork {
    std::string ssid;
    std::string password;
};

struct Settings {
    std::vector<WifiNetwork> networks;  // most recent first, at most 3
    std::string host;                   // fixed laptop host, empty = discover
    uint16_t port = 8765;
    std::string token;
    std::string name;                   // device name; "front-xxxx" from the MAC when empty
    uint8_t maxVolume = 90;
    std::string pick;                   // preferred simulator name, empty = ask when several

    bool load();
    bool save() const;
    // Puts a network first (replacing one with the same SSID) and keeps three.
    void addNetwork(const std::string& ssid, const std::string& password);
    static bool wipe();
};
