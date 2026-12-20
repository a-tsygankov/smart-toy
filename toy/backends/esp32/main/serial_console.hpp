// The USB console: Improv Wi-Fi serial frames for provisioning from a browser
// (ESP Web Tools) or a script, and a few text commands for the bench:
//
//   front info                  device, firmware, Wi-Fi, laptop
//   front host 192.168.1.20[:8765]   use a fixed laptop address ("front host -" clears it)
//   front token <hex>           pairing token from the simulator's device panel
//   front name <name>           device name shown to the laptop
//   front volmax <0-100>        volume cap
//   front wifi <ssid> [password]   join and remember a network (no spaces in the SSID)
//   front wipe                  forget everything stored and restart
//
// Logs go out on the same port; both parsers skip what is not theirs.
#pragma once

#include <functional>
#include <string>
#include <vector>

namespace console {

struct Hooks {
    // Join a network now and remember it on success.
    std::function<bool(const std::string& ssid, const std::string& password)> joinWifi;
    std::function<bool()> wifiConnected;
    // Improv device info: firmware name, version, chip, device name.
    std::function<std::vector<std::string>()> deviceInfo;
    // A "front ..." line; returns the reply to print.
    std::function<std::string(const std::string& line)> command;
};

void start(Hooks hooks);

}  // namespace console
