// ESP32 front end (ADR 0005, docs/protocols/front-link-v1.md): the round
// AMOLED board as the laptop simulator's face, ears and voice.
//
// Tasks:
//   main (core 0)    the app loop below: Wi-Fi and laptop state, the list of
//                    simulators heard and the picker, link messages, inputs,
//                    status, and drawing the face (~20 fps)
//
// The board keeps nothing about the child: conversation history, facts and
// the profile live in the simulator it is linked to. It is that simulator's
// remote microphone, speaker, screen and buttons.
//   speaker (core 1) pulls 20 ms from the playout buffer and writes it to the
//                    codec, silence when idle; the codec paces the loop
//   mic (core 1)     reads 20 ms blocks and queues them while the mic is wanted
//   console (core 0) Improv Wi-Fi and "front ..." commands on the USB port
//   websocket        the link's socket task; speaker audio goes straight from
//                    it into the playout buffer
//
// The link logic itself (toy/front) is portable and tested on the laptop.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

#include "board.hpp"
#include "discovery.hpp"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "serial_console.hpp"
#include "settings.hpp"
#include "toy/front/discovery.hpp"
#include "toy/front/front_screen.hpp"
#include "toy/front/front_session.hpp"
#include "toy/front/gestures.hpp"
#include "toy/front/playout.hpp"
#include "wifi.hpp"
#include "ws_link.hpp"

using namespace toy::front;

namespace {

const char* TAG = "front";
constexpr const char* kFirmware = "toy-front";
constexpr const char* kVersion = "0.2.0";
constexpr int kRenderScale = 2;          // draw 233x233, show 466x466
constexpr uint32_t kFrameMs = 50;        // ~20 fps face
constexpr uint32_t kConnectTimeoutMs = 6000;
constexpr uint32_t kPickerHoldMs = 2000;   // BOOT long-press: choose a simulator
constexpr uint32_t kListenMs = 1500;       // hear beacons this long before choosing alone
constexpr uint32_t kPickerIdleMs = 30000;  // an open picker closes after this when linked
constexpr uint32_t kWipeHoldMs = 10000;  // BOOT held at power-on: forget everything

struct MicBlock {
    int16_t pcm[kAudioFrameSamples];
    uint16_t n;
};

std::mutex g_settingsMu;
Settings g_settings;
std::atomic<bool> g_micWanted{false};
std::atomic<uint32_t> g_sendFails{0};  // text sends that timed out (kept and retried)
std::atomic<float> g_hearLevel{0.0f};  // mic loudness 0..1, for the eye while listening
std::string g_simsText;                // the simulators heard, for "front sims" (under g_settingsMu)
QueueHandle_t g_micQueue = nullptr;
Playout* g_playout = nullptr;
FrontSession* g_session = nullptr;

uint64_t nowMs() { return static_cast<uint64_t>(esp_timer_get_time() / 1000); }

std::string defaultName() {
    uint8_t mac[6] = {};
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    char b[16];
    std::snprintf(b, sizeof b, "front-%02x%02x", mac[4], mac[5]);
    return b;
}

// ---------------------------------------------------------------- audio tasks
void speakerTask(void*) {
    static int16_t buf[kAudioFrameSamples];
    for (;;) {
        g_playout->pull(buf, kAudioFrameSamples);
        board::speakerWrite(buf, kAudioFrameSamples);  // blocks ~20 ms: the codec sets the pace
    }
}

void micTask(void*) {
    static MicBlock block;
    for (;;) {
        block.n = static_cast<uint16_t>(board::micRead(block.pcm, kAudioFrameSamples));
        if (block.n == 0) {
            vTaskDelay(pdMS_TO_TICKS(5));
            continue;
        }
        double e = 0;
        for (uint16_t i = 0; i < block.n; ++i) e += static_cast<double>(block.pcm[i]) * block.pcm[i];
        const float rms = static_cast<float>(std::sqrt(e / block.n)) / 32768.0f;
        g_hearLevel = std::min(1.0f, rms * 6.0f);
        // Capture runs all the time (the I2S port is shared and must keep
        // flowing); blocks are only queued while the laptop wants them.
        if (g_micWanted.load()) xQueueSend(g_micQueue, &block, 0);
    }
}

// ---------------------------------------------------------------- console
std::string infoLine() {
    std::lock_guard<std::mutex> lock(g_settingsMu);
    char b[260];
    std::snprintf(b, sizeof b, "%s %s name=%s wifi=%s ip=%s rssi=%d host=%s:%u sim=%s token=%s send_retries=%u", kFirmware,
                  kVersion, g_settings.name.c_str(), wifi::ssid().c_str(), wifi::ip().c_str(), wifi::rssi(),
                  g_settings.host.empty() ? "(discover)" : g_settings.host.c_str(), g_settings.port,
                  g_settings.pick.empty() ? "(ask)" : g_settings.pick.c_str(), g_settings.token.empty() ? "none" : "set",
                  static_cast<unsigned>(g_sendFails.load()));
    return b;
}

std::string onCommand(const std::string& line) {
    auto arg = [&](size_t i) {
        size_t pos = 0;
        std::string word;
        for (size_t k = 0; k <= i; ++k) {
            while (pos < line.size() && line[pos] == ' ') ++pos;
            const size_t end = line.find(' ', pos);
            word = line.substr(pos, end == std::string::npos ? std::string::npos : end - pos);
            pos = end == std::string::npos ? line.size() : end;
        }
        return word;
    };
    const std::string cmd = arg(1), value = arg(2);
    if (cmd == "info" || cmd.empty()) return infoLine();
    if (cmd == "wipe") {
        Settings::wipe();
        esp_restart();
    }
    if (cmd == "wifi") {
        if (value.empty()) return "usage: front wifi <ssid> [password]";
        const std::string pass = arg(3);
        if (!wifi::tryJoin({value, pass}, 20000)) return "could not join " + value;
        std::lock_guard<std::mutex> lock(g_settingsMu);
        g_settings.addNetwork(value, pass);
        g_settings.save();
        wifi::remember(g_settings.networks);
        return "joined " + value + " as " + wifi::ip();
    }
    std::lock_guard<std::mutex> lock(g_settingsMu);
    if (cmd == "sims") return g_simsText.empty() ? "no simulators heard" : g_simsText;
    if (cmd == "sim") {
        if (value.empty()) return "usage: front sim <simulator name>|-";
        g_settings.pick = value == "-" ? "" : value;
        g_settings.save();
        return g_settings.pick.empty() ? "will ask when several simulators are heard"
                                       : "prefers " + g_settings.pick + " (used on the next search)";
    }
    if (cmd == "host") {
        if (value == "-" || value.empty()) {
            g_settings.host.clear();
        } else {
            std::string host;
            uint16_t port = 0;
            if (!parseHostPort(value, host, port)) return "usage: front host <ip-or-name>[:port]";
            g_settings.host = host;
            g_settings.port = port;
        }
    } else if (cmd == "token") {
        g_settings.token = value == "-" ? "" : value;
    } else if (cmd == "name") {
        if (value.empty()) return "usage: front name <name>";
        g_settings.name = value;
    } else if (cmd == "volmax") {
        const int v = std::atoi(value.c_str());
        if (v <= 0 || v > 100) return "usage: front volmax <1-100>";
        g_settings.maxVolume = static_cast<uint8_t>(v);
    } else {
        return "commands: info, sims, sim, host, token, name, volmax, wifi, wipe";
    }
    g_settings.save();
    return "saved; restart to use it (" + cmd + ")";
}

// ---------------------------------------------------------------- start-up
void wipeIfBootHeld(FrontScreen& screen, std::vector<uint16_t>& fb) {
    if (!board::bootPressed()) return;
    Playout p;
    FrontSession s(FrontConfig{}, p);
    const uint64_t start = nowMs();
    while (board::bootPressed()) {
        const uint64_t held = nowMs() - start;
        if (held >= kWipeHoldMs) {
            Settings::wipe();
            s.showPage("Forgotten", {"Wi-Fi and laptop settings", "were erased. Restarting."}, 0);
            screen.draw(fb, s, p, nowMs());
            board::present(fb.data(), screen.info().width, screen.info().height, kRenderScale);
            vTaskDelay(pdMS_TO_TICKS(1500));
            esp_restart();
        }
        char line[48];
        std::snprintf(line, sizeof line, "Keep holding BOOT: %u s", static_cast<unsigned>((kWipeHoldMs - held) / 1000 + 1));
        s.showPage("Forget Wi-Fi?", {line, "Let go to keep it."}, 0);
        screen.draw(fb, s, p, nowMs());
        board::present(fb.data(), screen.info().width, screen.info().height, kRenderScale);
        vTaskDelay(pdMS_TO_TICKS(200));
    }
}

// The picker's bottom line: who this board is and how it is doing.
std::string pickerFooter() {
    std::string name;
    {
        std::lock_guard<std::mutex> lock(g_settingsMu);
        name = g_settings.name;
    }
    char b[96];
    std::snprintf(b, sizeof b, "%s %s %d dBm v%s", name.c_str(), wifi::ip().c_str(), wifi::rssi(), kVersion);
    return b;
}

std::string simsText(const SimList& sims, const std::string& linkedKey) {
    std::string out;
    for (const auto& e : sims.entries()) {
        if (!out.empty()) out += "; ";
        out += e.label() + " " + e.key() + " " + (e.beacon.os.empty() ? "?" : e.beacon.os);
        if (e.key() == linkedKey) out += " linked";
        else if (e.beacon.busy) out += " busy(" + e.beacon.device + ")";
        else if (!e.beacon.state.empty()) out += " " + e.beacon.state;
    }
    return out;
}

}  // namespace

extern "C" void app_main() {
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }
    if (!board::init()) ESP_LOGE(TAG, "some board parts failed to start; carrying on");

    static FrontScreen screen(board::kPanel, kRenderScale);
    static std::vector<uint16_t> fb;
    wipeIfBootHeld(screen, fb);

    g_settings.load();
    if (g_settings.name.empty()) g_settings.name = defaultName();

    FrontConfig cfg;
    cfg.device = g_settings.name;
    cfg.fw = kVersion;
    cfg.token = g_settings.token;
    cfg.display = board::kPanel;
    cfg.styles = screen.styles();
    cfg.defaultStyle = cfg.styles.front();
    cfg.sampleRate = board::kSampleRate;
    cfg.fullDuplex = true;  // both codecs share one I2S port at 16 kHz (no echo cancellation)
    cfg.caps = {"touch", "speaker", "mic2"};
    if (board::hasServo()) cfg.caps.push_back("motor:ear");
    cfg.maxVolume = g_settings.maxVolume;

    static Playout playout(board::kSampleRate, 60, 2000);
    static FrontSession session(cfg, playout);
    g_playout = &playout;
    g_session = &session;
    g_micQueue = xQueueCreate(16, sizeof(MicBlock));

    // Speaker audio goes from the socket task straight into the playout
    // buffer: receiveBinary only touches the (locked) Playout.
    wslink::init([](const uint8_t* data, size_t len) { g_session->receiveBinary(data, len, nowMs()); });
    wifi::init(g_settings.name);
    console::start(console::Hooks{
        [](const std::string& ssid, const std::string& pass) {
            if (!wifi::tryJoin({ssid, pass}, 20000)) return false;
            std::lock_guard<std::mutex> lock(g_settingsMu);
            g_settings.addNetwork(ssid, pass);
            g_settings.save();
            wifi::remember(g_settings.networks);
            return true;
        },
        [] { return wifi::connected(); },
        [] {
            std::lock_guard<std::mutex> lock(g_settingsMu);
            return std::vector<std::string>{kFirmware, kVersion, "ESP32-S3", g_settings.name};
        },
        onCommand,
    });
    if (g_settings.networks.empty()) {
        session.setLocalState(LocalState::NoWifi, "Connect me: " + g_settings.name);
    } else {
        session.setLocalState(LocalState::JoiningWifi);
        wifi::start(g_settings.networks);
    }
    discovery::open(g_settings.name);

    xTaskCreatePinnedToCore(speakerTask, "speaker", 4096, nullptr, configMAX_PRIORITIES - 2, nullptr, 1);
    xTaskCreatePinnedToCore(micTask, "mic", 4096, nullptr, configMAX_PRIORITIES - 3, nullptr, 1);
    ESP_LOGI(TAG, "%s %s as %s", kFirmware, kVersion, g_settings.name.c_str());

    // ------------------------------------------------------------ app loop
    enum class Net { Offline, Search, Connecting, Linked, Waiting };
    Net net = Net::Offline;
    Backoff backoff;
    Gestures gestures;
    std::vector<Input> inputs;
    uint64_t connectAt = 0, retryAt = 0, searchSince = 0, listenSince = 0, lastFrame = 0, lastReadings = 0, bootDownAt = 0;
    bool bootDown = false, bootPickerShown = false, triedStoredHost = false, touchWasDown = false;
    // The simulators heard lately and the picker (front link v1 §3.3).
    SimList sims;
    bool pickerOpen = false;
    uint64_t pickerSince = 0, forcedAt = 0;
    size_t pickerFirst = 0;
    std::string linkedKey, connectKey, forcedKey;  // ip:port of the linked / connecting / chosen simulator
    int lastBrightness = -1;
    Readings readings;
    std::string laptopLabel;
    std::deque<std::string> outbox;  // texts waiting for the link (see the send loop)

    auto dropLink = [&](uint64_t now) {
        wslink::close();
        linkedKey.clear();
        session.disconnected(now);
        g_micWanted = false;
        wifi::setLowLatency(false);
        const uint32_t hint = session.retryHintMs();
        retryAt = now + (hint ? hint : backoff.next(esp_random()));
        net = Net::Waiting;
    };

    for (;;) {
        const uint64_t now = nowMs();

        // ---- Wi-Fi and the laptop
        if (!wifi::connected()) {
            if (net != Net::Offline) {
                if (wslink::isOpen() || session.linked()) dropLink(now);
                net = Net::Offline;
            }
            std::lock_guard<std::mutex> lock(g_settingsMu);
            if (g_settings.networks.empty()) session.setLocalState(LocalState::NoWifi, "Connect me: " + g_settings.name);
            else session.setLocalState(LocalState::JoiningWifi);
        } else if (net == Net::Offline || (net == Net::Waiting && now >= retryAt)) {
            net = Net::Search;
            searchSince = listenSince = now;
            session.setLocalState(LocalState::LookingForLaptop);
        }

        discovery::poll(now, net == Net::Search || pickerOpen, sims);
        if (net == Net::Search) {
            std::string host, pick, self;
            uint16_t port = kDefaultLinkPort;
            {
                std::lock_guard<std::mutex> lock(g_settingsMu);
                host = g_settings.host;
                port = g_settings.port;
                pick = g_settings.pick;
                self = g_settings.name;
            }
            std::string uri;
            // A stored address goes first; if it fails, listen for beacons for
            // 3 s before trying the stored address again.
            if (now - searchSince > 3000) {
                searchSince = now;
                triedStoredHost = false;
            }
            const SimEntry* target = nullptr;
            if (!forcedKey.empty()) {
                // Chosen on the picker: wait for that one (a few seconds) only.
                target = sims.find(forcedKey);
                if (!target && now - forcedAt > 8000) forcedKey.clear();
            } else if (!host.empty() && !triedStoredHost) {
                uri = linkUri(host, port, kDefaultLinkPath);
                laptopLabel = host;
                connectKey = host + ":" + std::to_string(port);
                triedStoredHost = true;
            } else if (!pickerOpen && (now - listenSince >= kListenMs || sims.findByName(pick))) {
                // The preferred one, the only one, or the only free one; when
                // several could be meant, the person chooses on the screen.
                target = autoPick(sims, pick, self);
                if (!target && sims.entries().size() >= 2) {
                    pickerOpen = true;
                    pickerSince = now;
                    pickerFirst = 0;
                    ESP_LOGI(TAG, "%u simulators heard: asking which one", static_cast<unsigned>(sims.entries().size()));
                }
            }
            if (target) {
                uri = linkUri(target->ip, target->beacon.port, target->beacon.path);
                laptopLabel = target->label();
                connectKey = target->key();
                triedStoredHost = false;
            }
            if (!uri.empty() && wslink::open(uri)) {
                net = Net::Connecting;
                connectAt = now;
                session.setLocalState(LocalState::Connecting, "Connecting to " + laptopLabel + "...");
            }
        } else if (net == Net::Connecting && now - connectAt > kConnectTimeoutMs) {
            ESP_LOGW(TAG, "no answer from %s", laptopLabel.c_str());
            dropLink(now);
        }

        // ---- link events (waits up to 5 ms: the loop's idle time)
        wslink::Event ev;
        while (wslink::nextEvent(ev, 5)) {
            if (ev.kind == wslink::EventKind::Connected) {
                outbox.clear();
                linkedKey = connectKey;
                forcedKey.clear();
                session.connected(now);
                net = Net::Linked;
                wifi::setLowLatency(true);
            } else if (ev.kind == wslink::EventKind::Disconnected) {
                if (net == Net::Linked || net == Net::Connecting) {
                    ESP_LOGW(TAG, "link to %s lost%s%s", laptopLabel.c_str(), session.lastError().empty() ? "" : ": ",
                             session.lastError().c_str());
                    dropLink(now);
                }
            } else {
                const bool wasWelcomed = session.welcomed();
                session.receiveText(ev.text, now);
                if (!wasWelcomed && session.welcomed()) {
                    backoff.reset();
                    ESP_LOGI(TAG, "welcomed by %s", session.laptopName().c_str());
                }
            }
        }

        // ---- inputs
        inputs.clear();
        const bool touching = board::touchPressed();
        if (pickerOpen) {
            // The picker takes the touches; the face gets none while it is up.
            if (touching && !touchWasDown) {
                int x = 0, y = 0;
                board::touchPoint(x, y);
                pickerSince = now;
                const int row = screen.pickerRowAt(sims, x, y, pickerFirst);
                const size_t count = sims.entries().size();
                if (row >= 0) {
                    const SimEntry chosen = sims.entries()[static_cast<size_t>(row)];
                    {
                        std::lock_guard<std::mutex> lock(g_settingsMu);
                        g_settings.pick = chosen.beacon.name;
                        g_settings.host.clear();  // chosen from the beacons: no fixed address any more
                        g_settings.save();
                    }
                    pickerOpen = false;
                    if (!(net == Net::Linked && chosen.key() == linkedKey)) {
                        ESP_LOGI(TAG, "chose %s (%s)", chosen.label().c_str(), chosen.key().c_str());
                        forcedKey = chosen.key();
                        forcedAt = now;
                        if (net == Net::Linked || net == Net::Connecting) dropLink(now);
                        if (net == Net::Waiting) retryAt = now;  // straight away, no back-off
                    }
                } else if (count > static_cast<size_t>(FrontScreen::kPickerRows)) {
                    pickerFirst += FrontScreen::kPickerRows;  // next page, then back to the first
                    if (pickerFirst >= count) pickerFirst = 0;
                } else if (net == Net::Linked) {
                    pickerOpen = false;  // a tap beside the list: back to the face
                }
            }
            if (net == Net::Linked && now - pickerSince > kPickerIdleMs) pickerOpen = false;
        } else {
            gestures.touch(touching, now, inputs);
        }
        touchWasDown = touching;
        const bool boot = board::bootPressed();
        if (boot && !bootDown) {
            bootDown = true;
            bootDownAt = now;
            bootPickerShown = false;
            inputs.push_back(Input::SqueezeDown);
        } else if (!boot && bootDown) {
            bootDown = false;
            inputs.push_back(Input::SqueezeUp);
        } else if (boot && !bootPickerShown && now - bootDownAt >= kPickerHoldMs) {
            bootPickerShown = true;
            pickerOpen = !pickerOpen;  // a second long press closes it again
            pickerSince = now;
            pickerFirst = 0;
        }
        for (Input in : inputs) session.input(in, now);

        // ---- status, outgoing messages, microphone
        if (now - lastReadings >= 1000) {
            lastReadings = now;
            readings.rssi = wifi::rssi();
            // temp_c is the toy's body temperature, and the brain rests the toy above ~45 C.
            // The ESP32-S3's own die runs at 45-55 C, so it is not reported; the info page still shows it.
            readings.tempC = -1000.0f;
            readings.heapKb = static_cast<int>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024);
            readings.psramKb = static_cast<int>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024);
            readings.battery = -1;  // the AMOLED-1.75's battery gauge is not read yet
            const std::string text = simsText(sims, linkedKey);
            std::lock_guard<std::mutex> lock(g_settingsMu);
            g_simsText = text;
        }
        session.tick(now, readings);
        g_micWanted = session.micWanted();
        // On weak Wi-Fi a send can time out while the socket is busy with the
        // downlink; keep the message (a pong above all) and try again next
        // turn of the loop instead of dropping it, so the laptop keeps hearing us.
        std::string text;
        while (session.nextText(text)) {
            if (outbox.size() >= 32) outbox.pop_front();
            outbox.push_back(std::move(text));
        }
        while (!outbox.empty() && net == Net::Linked) {
            if (!wslink::sendText(outbox.front())) {
                ++g_sendFails;
                break;
            }
            outbox.pop_front();
        }
        MicBlock block;
        while (xQueueReceive(g_micQueue, &block, 0) == pdTRUE) {
            const auto frame = session.micFrame(block.pcm, block.n);
            if (!frame.empty()) wslink::sendBinary(frame.data(), frame.size());
        }

        // ---- mechanics and volume
        MotorCommand m;
        while (session.nextMotor(m)) {
            if (m.id != "ear" && m.id != "*") continue;
            if (m.off) board::servoOff();
            else board::servoDegrees(m.degrees);  // ramps (m.ms) come later; the servo jumps
        }
        LedCommand led;
        while (session.nextLed(led)) ESP_LOGD(TAG, "led %s #%06x (no LEDs on this board)", led.id.c_str(), (unsigned)led.rgb);
        const int vol = session.takeVolume();
        if (vol >= 0) board::setVolume(vol);

        // ---- the face
        if (now - lastFrame >= kFrameMs) {
            lastFrame = now;
            int b = screen.brightness(session);
            if (pickerOpen) {
                screen.drawPicker(fb, sims, linkedKey, pickerFooter(), pickerFirst);
                b = std::max(b, 70);
            } else {
                screen.setHearLevel(g_hearLevel.load());
                screen.draw(fb, session, playout, now);
            }
            board::present(fb.data(), screen.info().width, screen.info().height, kRenderScale);
            if (b != lastBrightness) {
                board::setBrightness(b);
                lastBrightness = b;
            }
        }
    }
}
