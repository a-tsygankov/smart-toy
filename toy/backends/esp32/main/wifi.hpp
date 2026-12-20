// Wi-Fi station: joins the first reachable stored network, reconnects on its
// own, scans for Improv, and switches modem sleep (MIN_MODEM while linked).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "settings.hpp"

namespace wifi {

struct ScanResult {
    std::string ssid;
    int rssi = 0;
    bool secured = false;
};

void init(const std::string& hostname);
// Tries the networks in order (each for up to perNetworkMs) in the background.
void start(const std::vector<WifiNetwork>& networks);
// Joins one network now and waits up to timeoutMs (Improv provisioning).
bool tryJoin(const WifiNetwork& n, uint32_t timeoutMs);
// Replaces the list used for reconnecting, without dropping the current network.
void remember(const std::vector<WifiNetwork>& networks);
bool connected();
std::string ip();
std::string ssid();
int rssi();  // 0 when not connected
std::vector<ScanResult> scan();
void setLowLatency(bool on);  // MIN_MODEM while the link is up, MAX_MODEM when idle

}  // namespace wifi
