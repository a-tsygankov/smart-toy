// The simulator window: the toy's display on the left, a control panel on the
// right, PC microphone and speaker through SDL audio.
#include <SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "sim_app.hpp"

namespace toy::sim {
namespace {

constexpr int kPad = 16;
constexpr int kPanelW = 330;
constexpr int kMinH = 560;
constexpr int kGlyphW = 7;
constexpr int kGlyphH = 13;
constexpr double kPi = 3.14159265358979323846;

const uint8_t kFont[95][kGlyphH] = {
#include "font7x13.inc"
};

struct Color {
    uint8_t r, g, b;
};
constexpr Color kText{220, 224, 232};
constexpr Color kDim{130, 136, 150};
constexpr Color kAccent{90, 200, 210};
constexpr Color kRed{230, 70, 60};
constexpr Color kGreen{80, 200, 110};
constexpr Color kYellow{230, 190, 60};

class Window {
public:
    explicit Window(App& app) : app_(app), opt_(app.opt), sim_(app.sim) {}
    int run();

private:
    bool init();
    void shutdown();
    void layout();
    void handle(const SDL_Event& e);
    void apply(const char* cmd, const std::string& arg = "");
    void pumpAudio(uint64_t now);
    void render();
    void drawPanel(int x, int y);
    void text(int x, int y, const std::string& s, Color c, int scale = 1);
    void bar(int x, int y, int w, int h, float frac, Color c);
    void led(int x, int y, bool on, Color c);
    void rebuildMask();
    void screenshot();

    App& app_;
    const Options& opt_;
    SimBoard& sim_;
    SDL_Window* win_ = nullptr;
    SDL_Renderer* ren_ = nullptr;
    SDL_Texture* frameTex_ = nullptr;
    SDL_Texture* maskTex_ = nullptr;
    int texW_ = 0, texH_ = 0;
    hal::DisplayShape maskShape_ = hal::DisplayShape::Rectangle;
    int maskW_ = 0, maskH_ = 0;
    int scale_ = 2;
    SDL_Rect disp_{};
    SDL_AudioDeviceID play_ = 0, cap_ = 0;
    bool capturing_ = false;
    uint64_t lastStopCount_ = 0;
    uint64_t lastDrainMs_ = 0;
    bool mouseSqueeze_ = false;
    bool spaceSqueeze_ = false;
    bool running_ = true;
    int shots_ = 0;
    float micLevel_ = 0.0f;
    std::string notice_;
    uint64_t noticeUntil_ = 0;
    std::string micLabel_;
};

bool Window::init() {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_EVENTS) != 0) {
        std::fprintf(stderr, "toy-sim: SDL_Init failed: %s\n", SDL_GetError());
        return false;
    }
    scale_ = opt_.scale;
    win_ = SDL_CreateWindow("Smart Toy simulator", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 800, 600,
                            SDL_WINDOW_ALLOW_HIGHDPI);
    if (!win_) {
        std::fprintf(stderr, "toy-sim: cannot open a window: %s\n", SDL_GetError());
        return false;
    }
    ren_ = SDL_CreateRenderer(win_, -1, SDL_RENDERER_ACCELERATED);
    if (!ren_) ren_ = SDL_CreateRenderer(win_, -1, SDL_RENDERER_SOFTWARE);
    if (!ren_) {
        std::fprintf(stderr, "toy-sim: cannot create a renderer: %s\n", SDL_GetError());
        return false;
    }
    SDL_SetRenderDrawBlendMode(ren_, SDL_BLENDMODE_BLEND);

    SDL_AudioSpec want{}, have{};
    want.freq = static_cast<int>(opt_.sampleRate);
    want.format = AUDIO_S16SYS;
    want.channels = 1;
    want.samples = 512;
    if (!opt_.muteAudioOut) {
        play_ = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
        if (play_) SDL_PauseAudioDevice(play_, 0);
        else std::fprintf(stderr, "toy-sim: no speaker device (%s); audio is not played\n", SDL_GetError());
    }
    micLabel_ = opt_.mic == MicMode::Tone ? "tone" : opt_.mic == MicMode::Wav ? "wav file" : "silence";
    if (opt_.mic == MicMode::Device) {
        cap_ = SDL_OpenAudioDevice(nullptr, 1, &want, &have, 0);
        if (cap_) {
            micLabel_ = "PC microphone";
        } else {
            std::fprintf(stderr, "toy-sim: no microphone (%s); using a test tone\n", SDL_GetError());
            app_.micSource = MicSource(MicMode::Tone, opt_.sampleRate, opt_.toneHz);
            micLabel_ = "tone (no mic found)";
        }
    }
    layout();
    return true;
}

void Window::shutdown() {
    if (cap_) SDL_CloseAudioDevice(cap_);
    if (play_) SDL_CloseAudioDevice(play_);
    if (maskTex_) SDL_DestroyTexture(maskTex_);
    if (frameTex_) SDL_DestroyTexture(frameTex_);
    if (ren_) SDL_DestroyRenderer(ren_);
    if (win_) SDL_DestroyWindow(win_);
    SDL_Quit();
}

void Window::layout() {
    const auto info = sim_.eyes.info();
    disp_ = {kPad, kPad, info.width * scale_, info.height * scale_};
    const int h = std::max(kMinH, disp_.h + 2 * kPad);
    disp_.y = (h - disp_.h) / 2;
    SDL_SetWindowSize(win_, disp_.w + 3 * kPad + kPanelW, h);
}

void Window::apply(const char* cmd, const std::string& arg) {
    std::string err;
    if (!applyCommand(sim_, cmd, arg, err)) running_ = false;
    if (!err.empty()) {
        notice_ = err;
        noticeUntil_ = sim_.clock.nowMs() + 3000;
    }
}

void Window::handle(const SDL_Event& e) {
    auto& p = sim_.power.state();
    switch (e.type) {
        case SDL_QUIT: running_ = false; break;
        case SDL_MOUSEBUTTONDOWN:
            if (e.button.button == SDL_BUTTON_LEFT) {
                SDL_Point pt{e.button.x, e.button.y};
                if (SDL_PointInRect(&pt, &disp_)) {
                    mouseSqueeze_ = true;
                    apply("squeeze_down");
                }
            }
            break;
        case SDL_MOUSEBUTTONUP:
            if (e.button.button == SDL_BUTTON_LEFT && mouseSqueeze_) {
                mouseSqueeze_ = false;
                apply("squeeze_up");
            }
            break;
        case SDL_KEYUP:
            if (e.key.keysym.sym == SDLK_SPACE && spaceSqueeze_) {
                spaceSqueeze_ = false;
                apply("squeeze_up");
            }
            break;
        case SDL_KEYDOWN: {
            if (e.key.repeat && e.key.keysym.sym != SDLK_UP && e.key.keysym.sym != SDLK_DOWN &&
                e.key.keysym.sym != SDLK_LEFT && e.key.keysym.sym != SDLK_RIGHT)
                break;
            switch (e.key.keysym.sym) {
                case SDLK_ESCAPE: running_ = false; break;
                case SDLK_SPACE:
                    spaceSqueeze_ = true;
                    apply("squeeze_down");
                    break;
                case SDLK_s: apply("stop"); break;
                case SDLK_m: apply(sim_.muteSwitch ? "mute_off" : "mute_on"); break;
                case SDLK_c: apply(sim_.shutterSwitch ? "shutter_open" : "shutter_close"); break;
                case SDLK_UP: p.temperatureC = std::min(90.0f, p.temperatureC + 1.0f); break;
                case SDLK_DOWN: p.temperatureC = std::max(-10.0f, p.temperatureC - 1.0f); break;
                case SDLK_RIGHT: p.batteryPercent = static_cast<uint8_t>(std::min(100, p.batteryPercent + 5)); break;
                case SDLK_LEFT: p.batteryPercent = static_cast<uint8_t>(std::max(0, p.batteryPercent - 5)); break;
                case SDLK_p: p.charging = !p.charging; break;
                case SDLK_r:
                    apply("shape", sim_.eyes.info().shape == hal::DisplayShape::Round ? "rect" : "round");
                    break;
                case SDLK_EQUALS:
                case SDLK_PLUS:
                case SDLK_KP_PLUS:
                    scale_ = std::min(8, scale_ + 1);
                    layout();
                    break;
                case SDLK_MINUS:
                case SDLK_KP_MINUS:
                    scale_ = std::max(1, scale_ - 1);
                    layout();
                    break;
                case SDLK_F2: screenshot(); break;
                default: {
                    const SDL_Keycode k = e.key.keysym.sym;
                    if (k >= SDLK_1 && k <= SDLK_9) {
                        const size_t i = static_cast<size_t>(k - SDLK_1);
                        if (i < presets().size()) {
                            sim_.eyes.setInfo(presets()[i].display);
                            notice_ = std::string("preset ") + presets()[i].name;
                            noticeUntil_ = sim_.clock.nowMs() + 2500;
                            layout();
                        }
                    }
                }
            }
            break;
        }
        default: break;
    }
}

void Window::pumpAudio(uint64_t now) {
    // Microphone: PC capture device, or the generated/WAV source.
    if (cap_) {
        if (sim_.mic.started() && !capturing_) {
            SDL_ClearQueuedAudio(cap_);
            SDL_PauseAudioDevice(cap_, 0);
            capturing_ = true;
        } else if (!sim_.mic.started() && capturing_) {
            SDL_PauseAudioDevice(cap_, 1);
            capturing_ = false;
            micLevel_ = 0;
        }
        if (capturing_) {
            int16_t buf[1024];
            Uint32 got;
            while ((got = SDL_DequeueAudio(cap_, buf, sizeof(buf))) > 0) {
                const size_t n = got / 2;
                int peak = 0;
                for (size_t i = 0; i < n; ++i) peak = std::max(peak, std::abs(static_cast<int>(buf[i])));
                micLevel_ = std::max(micLevel_ * 0.9f, peak / 32768.0f);
                sim_.mic.feed(buf, n);
            }
        }
    } else {
        app_.micSource.pump(sim_.mic, now);
        micLevel_ = sim_.mic.started() ? 0.3f : 0.0f;
    }

    // Speaker: keep ~80 ms queued on the PC device; a stop flushes it.
    if (sim_.speaker.stopCount() != lastStopCount_) {
        lastStopCount_ = sim_.speaker.stopCount();
        if (play_) SDL_ClearQueuedAudio(play_);
    }
    int16_t buf[512];
    if (play_) {
        const size_t target = opt_.sampleRate * 80 / 1000;
        size_t queued = SDL_GetQueuedAudioSize(play_) / 2;
        while (queued < target) {
            const size_t n = sim_.speaker.drain(buf, std::min<size_t>(512, target - queued));
            if (n == 0) break;
            app_.speakerWav.write(buf, n);
            SDL_QueueAudio(play_, buf, static_cast<Uint32>(n * 2));
            queued += n;
        }
        sim_.speaker.setDevicePending(queued);
    } else {
        // No sound card: consume in real time so playback still ends.
        size_t due = static_cast<size_t>((now - lastDrainMs_) * opt_.sampleRate / 1000);
        while (due > 0) {
            const size_t n = sim_.speaker.drain(buf, std::min<size_t>(512, due));
            if (n == 0) break;
            app_.speakerWav.write(buf, n);
            due -= n;
        }
    }
    lastDrainMs_ = now;
}

void Window::rebuildMask() {
    const auto shape = sim_.eyes.info().shape;
    if (maskTex_ && maskShape_ == shape && maskW_ == disp_.w && maskH_ == disp_.h) return;
    if (maskTex_) SDL_DestroyTexture(maskTex_);
    maskTex_ = nullptr;
    maskShape_ = shape;
    maskW_ = disp_.w;
    maskH_ = disp_.h;
    if (shape != hal::DisplayShape::Round) return;
    maskTex_ = SDL_CreateTexture(ren_, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, disp_.w, disp_.h);
    if (!maskTex_) return;
    SDL_SetTextureBlendMode(maskTex_, SDL_BLENDMODE_BLEND);
    std::vector<uint32_t> px(static_cast<size_t>(disp_.w) * disp_.h);
    const double r = std::min(disp_.w, disp_.h) / 2.0;
    for (int y = 0; y < disp_.h; ++y) {
        for (int x = 0; x < disp_.w; ++x) {
            const double d = std::hypot(x + 0.5 - disp_.w / 2.0, y + 0.5 - disp_.h / 2.0);
            const double a = std::clamp(d - r + 0.5, 0.0, 1.0);  // 1 px anti-aliased edge
            px[static_cast<size_t>(y) * disp_.w + x] = (static_cast<uint32_t>(a * 255) << 24) | 0x1E1E22;
        }
    }
    SDL_UpdateTexture(maskTex_, nullptr, px.data(), disp_.w * 4);
}

void Window::text(int x, int y, const std::string& s, Color c, int scale) {
    SDL_SetRenderDrawColor(ren_, c.r, c.g, c.b, 255);
    for (char ch : s) {
        const int idx = static_cast<unsigned char>(ch) - 32;
        if (idx >= 0 && idx < 95) {
            for (int row = 0; row < kGlyphH; ++row) {
                const uint8_t bits = kFont[idx][row];
                for (int col = 0; col < kGlyphW; ++col) {
                    if (bits & (1 << (kGlyphW - 1 - col))) {
                        SDL_Rect r{x + col * scale, y + row * scale, scale, scale};
                        SDL_RenderFillRect(ren_, &r);
                    }
                }
            }
        }
        x += kGlyphW * scale;
    }
}

void Window::bar(int x, int y, int w, int h, float frac, Color c) {
    SDL_Rect bg{x, y, w, h};
    SDL_SetRenderDrawColor(ren_, 50, 54, 62, 255);
    SDL_RenderFillRect(ren_, &bg);
    SDL_Rect fg{x, y, static_cast<int>(w * std::clamp(frac, 0.0f, 1.0f)), h};
    SDL_SetRenderDrawColor(ren_, c.r, c.g, c.b, 255);
    SDL_RenderFillRect(ren_, &fg);
}

void Window::led(int x, int y, bool on, Color c) {
    SDL_Rect r{x, y + 2, 9, 9};
    if (on) SDL_SetRenderDrawColor(ren_, c.r, c.g, c.b, 255);
    else SDL_SetRenderDrawColor(ren_, 60, 64, 72, 255);
    SDL_RenderFillRect(ren_, &r);
}

void Window::drawPanel(int x, int y) {
    const auto& st = app_.core.status();
    const auto info = sim_.eyes.info();
    const auto pw = sim_.power.status();
    const int lh = 18;
    char tmp[128];

    text(x, y, "SMART TOY SIMULATOR", kAccent);
    y += lh + 6;

    std::snprintf(tmp, sizeof tmp, "%dx%d %s  zoom x%d", info.width, info.height,
                  info.shape == hal::DisplayShape::Round ? "round" : "rect", scale_);
    text(x, y, "Display", kDim);
    text(x + 90, y, tmp, kText);
    y += lh;
    std::snprintf(tmp, sizeof tmp, "%d%%", sim_.eyes.brightness());
    text(x, y, "Bright", kDim);
    text(x + 90, y, tmp, kText);
    y += lh;
    text(x, y, "Mode", kDim);
    text(x + 90, y, core::toString(st.mode), kText);
    y += lh;
    text(x, y, "Eyes", kDim);
    text(x + 90, y, core::toString(st.expression), kText);
    y += lh + 6;

    led(x, y, sim_.mic.started(), kRed);
    text(x + 16, y, "Mic", kDim);
    bar(x + 90, y + 3, 120, 8, micLevel_ * 3.0f, kRed);
    text(x + 218, y, st.muted ? "MUTED" : "", kRed);
    y += lh;
    text(x + 16, y, micLabel_, kDim);
    y += lh;
    led(x, y, sim_.speaker.started(), kGreen);
    text(x + 16, y, "Speaker", kDim);
    std::snprintf(tmp, sizeof tmp, "vol %d%%%s", sim_.speaker.volume(), play_ ? "" : " (no device)");
    text(x + 90, y, tmp, kText);
    y += lh;
    std::snprintf(tmp, sizeof tmp, "%.1f s   turns %u", st.capturedSamples / static_cast<float>(opt_.sampleRate),
                  st.turns);
    text(x + 16, y, "Heard", kDim);
    text(x + 90, y, tmp, kText);
    y += lh + 6;

    // Ear servo gauge: a half dial, 0 deg on the left, 180 on the right.
    text(x, y, "Ear servo", kDim);
    std::snprintf(tmp, sizeof tmp, "%3.0f deg%s", sim_.motor.degrees(), sim_.motor.enabled() ? "" : " (released)");
    text(x + 90, y, tmp, kText);
    y += lh;
    const int cx = x + 70, cy = y + 52, r = 48;
    SDL_SetRenderDrawColor(ren_, 70, 76, 88, 255);
    for (int a = 0; a <= 180; a += 3) {
        const double t = (180 - a) * kPi / 180.0;
        SDL_RenderDrawPoint(ren_, cx + static_cast<int>(r * std::cos(t)), cy - static_cast<int>(r * std::sin(t)));
    }
    const double t = (180.0 - sim_.motor.degrees()) * kPi / 180.0;
    const Color nc = sim_.motor.enabled() ? kAccent : kDim;
    SDL_SetRenderDrawColor(ren_, nc.r, nc.g, nc.b, 255);
    for (int o = -1; o <= 1; ++o)
        SDL_RenderDrawLine(ren_, cx + o, cy, cx + o + static_cast<int>(r * std::cos(t)), cy - static_cast<int>(r * std::sin(t)));
    y += 64;

    std::snprintf(tmp, sizeof tmp, "%d%%%s", pw.batteryPercent, pw.charging ? " charging" : "");
    text(x, y, "Battery", kDim);
    bar(x + 90, y + 3, 120, 8, pw.batteryPercent / 100.0f,
        pw.batteryPercent > 30 ? kGreen : pw.batteryPercent > 10 ? kYellow : kRed);
    text(x + 218, y, tmp, kText);
    y += lh;
    std::snprintf(tmp, sizeof tmp, "%.0f C", pw.temperatureC);
    text(x, y, "Temp", kDim);
    bar(x + 90, y + 3, 120, 8, pw.temperatureC / 70.0f, pw.temperatureC < 45 ? kGreen : pw.temperatureC < 50 ? kYellow : kRed);
    text(x + 218, y, tmp, kText);
    y += lh;
    text(x, y, "Shutter", kDim);
    text(x + 90, y, st.shutterClosed ? "closed" : "open", kText);
    y += lh;
    text(x, y, "Brain", kDim);
    text(x + 90, y, "offline (parrot)", kText);
    y += lh + 8;

    const char* help[] = {
        "Space / hold click  squeeze",
        "S stop   M mute   C shutter",
        "Up/Down temp  Left/Right battery",
        "P charger  R round/rect  +/- zoom",
        "1-5 presets  F2 screenshot  Esc quit",
    };
    for (const char* h : help) {
        text(x, y, h, kDim);
        y += lh - 2;
    }
    if (!notice_.empty() && sim_.clock.nowMs() < noticeUntil_) text(x, y + 6, notice_, kYellow);
}

void Window::screenshot() {
    char name[64];
    std::snprintf(name, sizeof name, "toy-sim-%d.png", ++shots_);
    apply("screenshot", name);
    if (notice_.empty() || sim_.clock.nowMs() >= noticeUntil_) {
        notice_ = std::string("saved ") + name;
        noticeUntil_ = sim_.clock.nowMs() + 2500;
    }
}

void Window::render() {
    SDL_SetRenderDrawColor(ren_, 24, 26, 30, 255);
    SDL_RenderClear(ren_);

    const int fw = sim_.eyes.frameWidth(), fh = sim_.eyes.frameHeight();
    if (fw && fh) {
        if (!frameTex_ || texW_ != fw || texH_ != fh) {
            if (frameTex_) SDL_DestroyTexture(frameTex_);
            frameTex_ = SDL_CreateTexture(ren_, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, fw, fh);
            texW_ = fw;
            texH_ = fh;
        }
        if (frameTex_) {
            SDL_UpdateTexture(frameTex_, nullptr, sim_.eyes.frame().data(), fw * 2);
            const Uint8 b = static_cast<Uint8>(255 * sim_.eyes.brightness() / 100);
            SDL_SetTextureColorMod(frameTex_, b, b, b);
            SDL_RenderCopy(ren_, frameTex_, nullptr, &disp_);
        }
    }
    rebuildMask();
    if (maskTex_) SDL_RenderCopy(ren_, maskTex_, nullptr, &disp_);
    // Panel outline: a circle bezel is drawn by the mask; draw a frame for rectangles.
    if (sim_.eyes.info().shape == hal::DisplayShape::Rectangle) {
        SDL_SetRenderDrawColor(ren_, 70, 76, 88, 255);
        SDL_Rect o{disp_.x - 1, disp_.y - 1, disp_.w + 2, disp_.h + 2};
        SDL_RenderDrawRect(ren_, &o);
    }
    drawPanel(disp_.x + disp_.w + 2 * kPad, kPad);
    SDL_RenderPresent(ren_);
}

int Window::run() {
    if (!init()) {
        shutdown();
        return 1;
    }
    uint64_t lastRender = 0;
    std::string lastStatus;
    while (running_) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) handle(e);
        const uint64_t now = sim_.clock.nowMs();
        for (const auto& ev : app_.script.due(now)) apply(ev.command.c_str(), ev.arg);

        // Window must follow the display if a script or preset resized it.
        const auto info = sim_.eyes.info();
        if (info.width * scale_ != disp_.w || info.height * scale_ != disp_.h) layout();

        app_.core.tick();
        pumpAudio(now);

        if (opt_.printStatus) {
            std::string s = statusLine(app_, false);
            if (s != lastStatus) {
                std::printf("%6llu ms  %s\n", static_cast<unsigned long long>(now), statusLine(app_).c_str());
                std::fflush(stdout);
                lastStatus = s;
            }
        }
        if (opt_.durationMs && now >= opt_.durationMs) running_ = false;
        if (now - lastRender >= 16) {
            render();
            lastRender = now;
        }
        SDL_Delay(2);
    }
    shutdown();
    return 0;
}

}  // namespace

int runWindow(App& app) {
    Window w(app);
    return w.run();
}

}  // namespace toy::sim
