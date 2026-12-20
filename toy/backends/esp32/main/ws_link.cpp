#include "ws_link.hpp"

#include <string>
#include <vector>

#include "esp_log.h"
#include "esp_websocket_client.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

namespace wslink {

namespace {

const char* TAG = "link";
esp_websocket_client_handle_t s_client = nullptr;
QueueHandle_t s_events = nullptr;
std::function<void(const uint8_t*, size_t)> s_onBinary;
std::vector<uint8_t> s_msg;  // a message arriving in pieces
uint8_t s_opcode = 0;

void post(EventKind kind, std::string text = {}) {
    auto* e = new Event{kind, std::move(text)};
    if (xQueueSend(s_events, &e, 0) != pdTRUE) {
        ESP_LOGW(TAG, "event queue full, dropping %d", static_cast<int>(kind));
        delete e;
    }
}

void onEvent(void*, esp_event_base_t, int32_t id, void* data) {
    auto* d = static_cast<esp_websocket_event_data_t*>(data);
    switch (id) {
        case WEBSOCKET_EVENT_CONNECTED:
            s_msg.clear();
            post(EventKind::Connected);
            break;
        case WEBSOCKET_EVENT_DISCONNECTED:
        case WEBSOCKET_EVENT_CLOSED:
        case WEBSOCKET_EVENT_ERROR:
            post(EventKind::Disconnected);
            break;
        case WEBSOCKET_EVENT_DATA: {
            // A new message starts at offset 0 of a frame that is not a continuation (op 0).
            if (d->payload_offset == 0 && d->op_code != 0) {
                s_msg.clear();
                s_opcode = d->op_code;
            }
            if (s_opcode != 0x1 && s_opcode != 0x2) break;  // ping, pong and close are handled by the client
            if (d->data_len > 0) s_msg.insert(s_msg.end(), d->data_ptr, d->data_ptr + d->data_len);
            if (d->payload_offset + d->data_len < d->payload_len) break;  // more pieces follow
            if (!d->fin) break;  // a fragmented message: wait for the final frame
            if (s_opcode == 0x2) {
                if (s_onBinary) s_onBinary(s_msg.data(), s_msg.size());
            } else {
                post(EventKind::Text, std::string(s_msg.begin(), s_msg.end()));
            }
            s_msg.clear();
            break;
        }
        default:
            break;
    }
}

}  // namespace

void init(std::function<void(const uint8_t*, size_t)> onBinary) {
    s_onBinary = std::move(onBinary);
    s_events = xQueueCreate(48, sizeof(Event*));
}

bool open(const std::string& uri) {
    close();
    esp_websocket_client_config_t cfg = {};
    cfg.uri = uri.c_str();
    cfg.disable_auto_reconnect = true;  // the app loop backs off and rediscovers
    cfg.buffer_size = 2048;
    cfg.task_stack = 6144;
    cfg.task_prio = 6;
    cfg.network_timeout_ms = 4000;
    cfg.ping_interval_sec = 30;  // the laptop pings every 2 s; ours is only a backstop
    cfg.keep_alive_enable = true;
    s_client = esp_websocket_client_init(&cfg);
    if (!s_client) return false;
    esp_websocket_register_events(s_client, WEBSOCKET_EVENT_ANY, onEvent, nullptr);
    if (esp_websocket_client_start(s_client) != ESP_OK) {
        esp_websocket_client_destroy(s_client);
        s_client = nullptr;
        return false;
    }
    ESP_LOGI(TAG, "connecting to %s", uri.c_str());
    return true;
}

void close() {
    if (!s_client) return;
    esp_websocket_client_stop(s_client);
    esp_websocket_client_destroy(s_client);
    s_client = nullptr;
    // Drop events left from the old connection so they do not reach a new one.
    Event* e = nullptr;
    while (xQueueReceive(s_events, &e, 0) == pdTRUE) delete e;
}

bool isOpen() { return s_client != nullptr; }

bool nextEvent(Event& out, uint32_t waitMs) {
    Event* e = nullptr;
    if (xQueueReceive(s_events, &e, pdMS_TO_TICKS(waitMs)) != pdTRUE) return false;
    out = std::move(*e);
    delete e;
    return true;
}

bool sendText(const std::string& text) {
    if (!s_client || !esp_websocket_client_is_connected(s_client)) return false;
    return esp_websocket_client_send_text(s_client, text.data(), static_cast<int>(text.size()), pdMS_TO_TICKS(200)) >= 0;
}

bool sendBinary(const uint8_t* data, size_t len) {
    if (!s_client || !esp_websocket_client_is_connected(s_client)) return false;
    return esp_websocket_client_send_bin(s_client, reinterpret_cast<const char*>(data), static_cast<int>(len),
                                         pdMS_TO_TICKS(100)) >= 0;
}

}  // namespace wslink
