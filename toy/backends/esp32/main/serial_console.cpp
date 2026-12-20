#include "serial_console.hpp"

#include <string>

#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "toy/front/improv.hpp"
#include "wifi.hpp"

namespace console {

namespace {

const char* TAG = "console";
namespace improv = toy::front::improv;
Hooks s_hooks;

void write(const std::vector<uint8_t>& bytes) {
    usb_serial_jtag_write_bytes(bytes.data(), bytes.size(), pdMS_TO_TICKS(100));
    const uint8_t nl = '\n';  // ESP Web Tools tolerates a newline after a frame
    usb_serial_jtag_write_bytes(&nl, 1, pdMS_TO_TICKS(100));
}

void writeText(const std::string& s) {
    usb_serial_jtag_write_bytes(s.data(), s.size(), pdMS_TO_TICKS(100));
    usb_serial_jtag_write_bytes("\r\n", 2, pdMS_TO_TICKS(100));
}

void handleImprov(const improv::Request& req) {
    switch (req.command) {
        case improv::Command::WifiSettings: {
            write(improv::stateFrame(improv::State::Provisioning));
            const bool ok = s_hooks.joinWifi && s_hooks.joinWifi(req.ssid, req.password);
            if (ok) {
                write(improv::stateFrame(improv::State::Provisioned));
                write(improv::rpcResult(improv::Command::WifiSettings, {}));
            } else {
                write(improv::errorFrame(improv::Error::UnableToConnect));
                write(improv::stateFrame(improv::State::Ready));
            }
            break;
        }
        case improv::Command::GetState:
            write(improv::stateFrame(s_hooks.wifiConnected && s_hooks.wifiConnected() ? improv::State::Provisioned
                                                                                         : improv::State::Ready));
            break;
        case improv::Command::GetInfo:
            write(improv::rpcResult(improv::Command::GetInfo, s_hooks.deviceInfo ? s_hooks.deviceInfo()
                                                                                 : std::vector<std::string>{}));
            break;
        case improv::Command::GetNetworks:
            for (const auto& n : wifi::scan())
                write(improv::rpcResult(improv::Command::GetNetworks,
                                        {n.ssid, std::to_string(n.rssi), n.secured ? "YES" : "NO"}));
            write(improv::rpcResult(improv::Command::GetNetworks, {}));  // end of list
            break;
        default:
            write(improv::errorFrame(improv::Error::UnknownRpc));
            break;
    }
}

void task(void*) {
    improv::Parser parser;
    std::string line;
    uint8_t buf[64];
    for (;;) {
        const int n = usb_serial_jtag_read_bytes(buf, sizeof buf, pdMS_TO_TICKS(50));
        for (int i = 0; i < n; ++i) {
            improv::Request req;
            switch (parser.feed(buf[i], req)) {
                // An Improv frame's printable bytes ("IMPROV...") must not prefix the next text command.
                case improv::Parser::Result::Request: handleImprov(req); line.clear(); continue;
                case improv::Parser::Result::BadFrame:
                    write(improv::errorFrame(improv::Error::InvalidRpc));
                    line.clear();
                    continue;
                case improv::Parser::Result::Pending: break;
            }
            const char c = static_cast<char>(buf[i]);
            if (c == '\n' || c == '\r') {
                const auto at = line.find("front");
                if (at != std::string::npos && s_hooks.command) writeText(s_hooks.command(line.substr(at)));
                line.clear();
            } else if (line.size() < 200 && c >= 0x20 && c < 0x7F) {
                line += c;
            } else if (line.size() >= 200) {
                line.clear();
            }
        }
    }
}

}  // namespace

void start(Hooks hooks) {
    s_hooks = std::move(hooks);
    usb_serial_jtag_driver_config_t cfg = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
    cfg.rx_buffer_size = 1024;
    cfg.tx_buffer_size = 2048;
    if (usb_serial_jtag_driver_install(&cfg) != ESP_OK) {
        ESP_LOGE(TAG, "USB serial driver install failed");
        return;
    }
    usb_serial_jtag_vfs_use_driver();  // logs now go through the driver too
    xTaskCreatePinnedToCore(task, "console", 6144, nullptr, 3, nullptr, 0);
}

}  // namespace console
