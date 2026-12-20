#include "discovery.hpp"

#include <cerrno>
#include <cstring>

#include "esp_log.h"
#include "lwip/sockets.h"

namespace discovery {

namespace {
const char* TAG = "discovery";
int s_sock = -1;
std::string s_probe;
uint64_t s_lastProbe = 0;
}  // namespace

bool open(const std::string& device) {
    if (s_sock >= 0) return true;
    s_probe = toy::front::probeJson(device);
    s_sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s_sock < 0) return false;
    int on = 1;
    setsockopt(s_sock, SOL_SOCKET, SO_BROADCAST, &on, sizeof on);
    setsockopt(s_sock, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
    sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(toy::front::kDiscoveryPort);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(s_sock, reinterpret_cast<sockaddr*>(&addr), sizeof addr) < 0) {
        ESP_LOGE(TAG, "bind %u failed: %d", toy::front::kDiscoveryPort, errno);
        close();
        return false;
    }
    fcntl(s_sock, F_SETFL, fcntl(s_sock, F_GETFL, 0) | O_NONBLOCK);
    return true;
}

void close() {
    if (s_sock >= 0) ::close(s_sock);
    s_sock = -1;
}

bool poll(uint64_t now, bool searching, toy::front::SimList& sims) {
    if (s_sock < 0) return false;
    if (searching && now - s_lastProbe >= 1000) {
        s_lastProbe = now;
        sockaddr_in to = {};
        to.sin_family = AF_INET;
        to.sin_port = htons(toy::front::kDiscoveryPort);
        to.sin_addr.s_addr = htonl(INADDR_BROADCAST);
        sendto(s_sock, s_probe.data(), s_probe.size(), 0, reinterpret_cast<sockaddr*>(&to), sizeof to);
    }
    bool found = false;
    char buf[512];
    for (;;) {
        sockaddr_in from = {};
        socklen_t len = sizeof from;
        const int n = recvfrom(s_sock, buf, sizeof buf - 1, 0, reinterpret_cast<sockaddr*>(&from), &len);
        if (n <= 0) break;
        toy::front::Beacon b;
        if (!toy::front::parseBeacon(std::string(buf, static_cast<size_t>(n)), b)) continue;  // our own probe, too
        char ip[16];
        inet_ntoa_r(from.sin_addr, ip, sizeof ip);
        if (sims.heard(ip, b, now)) found = true;
    }
    sims.expire(now);
    return found;
}

}  // namespace discovery
