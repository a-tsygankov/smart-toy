#include "wifi.hpp"

#include <algorithm>
#include <cstring>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/semphr.h"

namespace wifi {

namespace {

const char* TAG = "wifi";
constexpr EventBits_t kGotIp = BIT0;
constexpr EventBits_t kFailed = BIT1;

EventGroupHandle_t s_events = nullptr;
SemaphoreHandle_t s_lock = nullptr;
esp_netif_t* s_netif = nullptr;
std::vector<WifiNetwork> s_networks;
size_t s_index = 0;
int s_retries = 0;
bool s_manual = false;  // tryJoin owns the radio
std::string s_ssid;

void configure(const WifiNetwork& n) {
    wifi_config_t cfg = {};
    // Both fields may be filled to the end without a terminator (32 and 64 bytes).
    std::memcpy(cfg.sta.ssid, n.ssid.data(), std::min(n.ssid.size(), sizeof(cfg.sta.ssid)));
    std::memcpy(cfg.sta.password, n.password.data(), std::min(n.password.size(), sizeof(cfg.sta.password)));
    cfg.sta.threshold.authmode = n.password.empty() ? WIFI_AUTH_OPEN : WIFI_AUTH_WPA2_PSK;
    cfg.sta.pmf_cfg.capable = true;
    cfg.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
    cfg.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
    esp_wifi_set_config(WIFI_IF_STA, &cfg);
    s_ssid = n.ssid;
}

void onEvent(void*, esp_event_base_t base, int32_t id, void* data) {
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        if (!s_networks.empty() && !s_manual) esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        xEventGroupClearBits(s_events, kGotIp);
        auto* d = static_cast<wifi_event_sta_disconnected_t*>(data);
        ESP_LOGW(TAG, "disconnected from '%s' (reason %d)", s_ssid.c_str(), d ? d->reason : -1);
        if (s_manual) {
            xEventGroupSetBits(s_events, kFailed);
            return;
        }
        if (s_networks.empty()) return;
        // Three tries per network, then the next stored one.
        if (++s_retries >= 3) {
            s_retries = 0;
            s_index = (s_index + 1) % s_networks.size();
            configure(s_networks[s_index]);
        }
        esp_wifi_connect();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        s_retries = 0;
        xEventGroupSetBits(s_events, kGotIp);
        ESP_LOGI(TAG, "joined '%s' as %s", s_ssid.c_str(), ip().c_str());
    }
}

}  // namespace

void init(const std::string& hostname) {
    s_events = xEventGroupCreate();
    s_lock = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    s_netif = esp_netif_create_default_wifi_sta();
    esp_netif_set_hostname(s_netif, hostname.c_str());
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &onEvent, nullptr, nullptr);
    esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &onEvent, nullptr, nullptr);
    esp_wifi_set_storage(WIFI_STORAGE_RAM);  // credentials live in our own NVS namespace
    esp_wifi_set_mode(WIFI_MODE_STA);
    ESP_ERROR_CHECK(esp_wifi_start());
    setLowLatency(false);
}

void start(const std::vector<WifiNetwork>& networks) {
    s_networks = networks;
    s_index = 0;
    s_retries = 0;
    if (networks.empty()) return;
    configure(networks[0]);
    esp_wifi_disconnect();
    esp_wifi_connect();
}

bool tryJoin(const WifiNetwork& n, uint32_t timeoutMs) {
    s_manual = true;
    esp_wifi_disconnect();
    xEventGroupClearBits(s_events, kGotIp | kFailed);
    configure(n);
    esp_wifi_connect();
    // A failed attempt raises kFailed; wait for an address or the timeout.
    const TickType_t until = xTaskGetTickCount() + pdMS_TO_TICKS(timeoutMs);
    bool ok = false;
    int attempts = 0;
    while (xTaskGetTickCount() < until) {
        const EventBits_t b = xEventGroupWaitBits(s_events, kGotIp | kFailed, pdFALSE, pdFALSE,
                                                  until - xTaskGetTickCount());
        if (b & kGotIp) {
            ok = true;
            break;
        }
        if (b & kFailed) {
            xEventGroupClearBits(s_events, kFailed);
            if (++attempts >= 3) break;
            esp_wifi_connect();
        }
    }
    s_manual = false;
    return ok;
}

void remember(const std::vector<WifiNetwork>& networks) {
    s_networks = networks;
    s_index = 0;
    s_retries = 0;
}

bool connected() { return (xEventGroupGetBits(s_events) & kGotIp) != 0; }

std::string ip() {
    esp_netif_ip_info_t info;
    if (!s_netif || esp_netif_get_ip_info(s_netif, &info) != ESP_OK) return {};
    char b[16];
    esp_ip4addr_ntoa(&info.ip, b, sizeof b);
    return b;
}

std::string ssid() { return connected() ? s_ssid : std::string(); }

int rssi() {
    if (!connected()) return 0;
    wifi_ap_record_t ap;
    return esp_wifi_sta_get_ap_info(&ap) == ESP_OK ? ap.rssi : 0;
}

std::vector<ScanResult> scan() {
    std::vector<ScanResult> out;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (esp_wifi_scan_start(nullptr, true) == ESP_OK) {
        uint16_t n = 0;
        esp_wifi_scan_get_ap_num(&n);
        n = std::min<uint16_t>(n, 20);
        std::vector<wifi_ap_record_t> recs(n);
        esp_wifi_scan_get_ap_records(&n, recs.data());
        for (uint16_t i = 0; i < n; ++i) {
            ScanResult r;
            r.ssid = reinterpret_cast<const char*>(recs[i].ssid);
            if (r.ssid.empty()) continue;
            r.rssi = recs[i].rssi;
            r.secured = recs[i].authmode != WIFI_AUTH_OPEN;
            if (std::none_of(out.begin(), out.end(), [&](const ScanResult& o) { return o.ssid == r.ssid; }))
                out.push_back(r);
        }
    }
    xSemaphoreGive(s_lock);
    return out;
}

void setLowLatency(bool on) { esp_wifi_set_ps(on ? WIFI_PS_MIN_MODEM : WIFI_PS_MAX_MODEM); }

}  // namespace wifi
