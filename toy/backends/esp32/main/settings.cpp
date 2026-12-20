#include "settings.hpp"

#include "esp_log.h"
#include "nvs.h"

static const char* TAG = "settings";
static const char* NS = "front";

namespace {

std::string getStr(nvs_handle_t h, const char* key) {
    size_t len = 0;
    if (nvs_get_str(h, key, nullptr, &len) != ESP_OK || len == 0) return {};
    std::string s(len, '\0');
    if (nvs_get_str(h, key, s.data(), &len) != ESP_OK) return {};
    s.resize(len - 1);  // drop the terminator
    return s;
}

}  // namespace

bool Settings::load() {
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READONLY, &h) != ESP_OK) return false;  // nothing stored yet
    networks.clear();
    for (int i = 0; i < 3; ++i) {
        char ks[8], kp[8];
        snprintf(ks, sizeof ks, "ssid%d", i);
        snprintf(kp, sizeof kp, "pass%d", i);
        WifiNetwork n{getStr(h, ks), getStr(h, kp)};
        if (!n.ssid.empty()) networks.push_back(n);
    }
    host = getStr(h, "host");
    uint16_t p = 0;
    if (nvs_get_u16(h, "port", &p) == ESP_OK && p) port = p;
    token = getStr(h, "token");
    name = getStr(h, "name");
    pick = getStr(h, "pick");
    uint8_t v = 0;
    if (nvs_get_u8(h, "maxvol", &v) == ESP_OK && v) maxVolume = v > 100 ? 100 : v;
    nvs_close(h);
    ESP_LOGI(TAG, "%u network(s), host '%s', token %s", (unsigned)networks.size(), host.c_str(),
             token.empty() ? "none" : "set");
    return true;
}

bool Settings::save() const {
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READWRITE, &h) != ESP_OK) return false;
    for (int i = 0; i < 3; ++i) {
        char ks[8], kp[8];
        snprintf(ks, sizeof ks, "ssid%d", i);
        snprintf(kp, sizeof kp, "pass%d", i);
        if (i < (int)networks.size()) {
            nvs_set_str(h, ks, networks[i].ssid.c_str());
            nvs_set_str(h, kp, networks[i].password.c_str());
        } else {
            nvs_erase_key(h, ks);
            nvs_erase_key(h, kp);
        }
    }
    nvs_set_str(h, "host", host.c_str());
    nvs_set_u16(h, "port", port);
    nvs_set_str(h, "token", token.c_str());
    nvs_set_str(h, "name", name.c_str());
    nvs_set_str(h, "pick", pick.c_str());
    nvs_set_u8(h, "maxvol", maxVolume);
    const esp_err_t err = nvs_commit(h);
    nvs_close(h);
    return err == ESP_OK;
}

void Settings::addNetwork(const std::string& ssid, const std::string& password) {
    for (auto it = networks.begin(); it != networks.end(); ++it)
        if (it->ssid == ssid) {
            networks.erase(it);
            break;
        }
    networks.insert(networks.begin(), WifiNetwork{ssid, password});
    if (networks.size() > 3) networks.resize(3);
}

bool Settings::wipe() {
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READWRITE, &h) != ESP_OK) return false;
    nvs_erase_all(h);
    const esp_err_t err = nvs_commit(h);
    nvs_close(h);
    ESP_LOGW(TAG, "settings wiped");
    return err == ESP_OK;
}
