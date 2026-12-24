// The simulator on this PC: its microphone and speaker through SDL audio, and
// one of two windows. The page (default, ADR 0010) is the interface it shares
// with the browser simulator, shown by a browser and served from here; the
// classic window (--classic-window) draws the toy and its panel with SDL.
#include <SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "sim_actions.hpp"
#include "sim_app.hpp"
#include "sim_fur.hpp"
#include "sim_models.hpp"
#include "sim_page.hpp"
#include "sim_perf.hpp"
#include "sim_scenarios.hpp"
#include "sim_ui_server.hpp"
#include "sim_speech.hpp"
#include "toy/brain/text.hpp"
#include "toy/core/text.hpp"

namespace toy::sim {
namespace {

constexpr int kPad = 16;
constexpr int kPanelW = 360;
constexpr int kMinH = 760;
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

bool inside(const SDL_Rect& r, int x, int y) {
    const SDL_Point p{x, y};
    return SDL_PointInRect(&p, &r);
}

class Window {
public:
    explicit Window(App& app) : app_(app), opt_(app.opt), sim_(app.sim), page_(!app.opt.classicWindow) {}
    int run();

private:
    bool init();
    bool initClassic();
    // The page instead of the classic window.
    bool initPage();
    void pageTick(uint64_t now);
    void pageCommand(const brain::json::Value& m);
    void pageSet(const std::string& id, const brain::json::Value& v);
    void pagePicture();
    PageLooks pageLooks() const;
    void loadFavourites();
    void shutdown();
    void layout();
    void handle(const SDL_Event& e);
    void apply(const char* cmd, const std::string& arg = "");
    void pumpAudio(uint64_t now);
    void render();
    void drawPanel(int x, int y);
    void drawMemory(int x, int y);
    void drawVoices(int x, int y);
    void drawMark(int x, int y);
    void drawNotes(int x, int y);
    // Shift+V: a drop-down list of voices over the panel.
    void openVoiceDrop();
    void drawVoiceDrop();
    void voiceDropKey(const SDL_KeyboardEvent& k);
    void voiceDropClick(int x, int y);
    // Ctrl+V: the voice studio page (details, pitch slider, favourites).
    void openStudio();
    void closeStudio();
    void drawStudio();
    void studioKey(const SDL_KeyboardEvent& k);
    void studioClick(int x, int y);
    void studioWheel(int dy);
    void pitchFromMouse(int x, bool save);
    void saveFavourite();
    void applyFavourite(int i);
    void persistFavourites();
    void syncTextInput();
    // ? / F1: every key and what it does.
    void drawHelp();
    // Every key's action, for keys and menu rows alike (sim_actions.hpp).
    void runAction(ActionId id, int arg = 1);
    ActionContext actionContext() const;
    // The Menu button: every action as a row, grouped like the help.
    void drawMenuButton(int panelX);
    void drawMenu();
    // What the 3D character does now.
    companion3d::State companionState() const;
    // Trumbo's layered fur on the graphics chip; null when the processor has to draw him.
    const std::vector<uint8_t>* drawFur(const companion3d::State& state, int size);
    bool furShown() const { return furShown_ && companionId_ == 0; }
    std::optional<companion3d::CoatHit> furUnder(int x, int y);
    // The right button: over his fur it strokes, beside him it turns him.
    void handDown(int x, int y);
    void handMove(int x, int y);
    // The square of the display that the 3D character fills.
    SDL_Rect companionRect() const {
        const int side = std::min(disp_.w, disp_.h);
        return {disp_.x + (disp_.w - side) / 2, disp_.y + (disp_.h - side) / 2, side, side};
    }
    // Trumbo's ears are the outer sixths of the picture, above his arms.
    void touchEar(SDL_Point at) {
        const float side = static_cast<float>(std::min(disp_.w, disp_.h));
        const float x = (at.x - disp_.x - disp_.w * .5f) / side, y = (at.y - disp_.y - (disp_.h - side) * .5f) / side;
        if (companionId_ != 0 || (!furShown() && (std::abs(x) < .17f || std::abs(x) > .5f || y > .55f))) return;
        const uint64_t now = sim_.clock.nowMs();
        if (furShown()) {  // the ear itself, wherever it is now
            const auto hit = furUnder(at.x, at.y);
            earTouched_ = hit ? companion3d::TrumboRig::earOf(hit->bone) : 0;
            earTouchedAt_ = now;
            return;
        }
        const float angle = companionAngle_ + (autoRotate_ ? static_cast<float>(now - (companionAction_ ? companionActionStart_ : 0)) * .00035f : 0.f);
        earTouched_ = (x > 0) == (std::cos(angle) >= 0) ? 1 : -1;
        earTouchedAt_ = now;
    }
    void menuClick(int x, int y);
    void menuKey(const SDL_KeyboardEvent& k);
    void menuWheel(int dy);
    void runMenuRow(int i);
    std::vector<int> menuItems() const;  // simActions() indices shown in the menu
    std::string menuState(const ActionInfo& a) const;  // "[x]", "3-4"... or ""
    // L: the conversation log; any toy line in it can be marked.
    void openLog(bool open);
    void drawLog(int x, int y);
    bool logKey(const SDL_KeyboardEvent& k);  // false: not the log's key
    bool logClick(int x, int y);
    void logMove(int dir);
    void markLogLine();
    void pitchChanged(int now, bool hear);
    void previewVoice();
    void fill(const SDL_Rect& r, Color c, Uint8 alpha = 255);
    void frame(const SDL_Rect& r, Color c);
    int windowW() const;
    int windowH() const;
    void submitMark();
    void typeText(const std::string& s);
    // Characters in the part of the mark being typed: the note, or the better line after '|'.
    size_t notePartChars() const;
    // The last maxLines wrapped lines of what is being typed, in a box; returns its height.
    int typedBox(int x, int y, int minLines, int maxLines);
    void drawLlm(int x, int y);
    void cycleBand();
    void say(const std::string& msg);
    brain::Lang voiceLang() const;
    // Chooses a voice for the toy's language and lets it say hello.
    void chooseVoice(const brain::VoiceInfo* v);
    void text(int x, int y, const std::string& s, Color c, int scale = 1);
    // UTF-8 (Cyrillic) text in the core's font, wrapped. Returns the height used.
    int utext(int x, int y, const std::string& s, Color c, int maxWidth, int maxLines);
    void submitTyped();
    void sayAsChild(const std::string& words);
    void bar(int x, int y, int w, int h, float frac, Color c);
    void led(int x, int y, bool on, Color c);
    void rebuildMask();
    void screenshot();

    App& app_;
    const Options& opt_;
    SimBoard& sim_;
    const bool page_;
    std::unique_ptr<UiServer> server_;
    int pageSize_ = 720;            // pixels the page shows the toy with
    uint32_t pageLine_ = 0;         // the last line sent
    std::string pageLive_, pageInfo_;  // as last sent
    uint64_t pageLiveAt_ = 0, pageInfoAt_ = 0, pagePictureAt_ = 0;
    uint64_t pageEventsAt_ = 0;  // the system's events last looked at
    uint64_t pageFace_ = 0;      // the drawn face the page has: its frame number (0: none)
    int pageFaceLight_ = -1;     // ...and brightness
    uint64_t pageNotice_ = 0;       // noticeUntil_ of the last notice sent
    uint64_t pageSeen_ = 0;         // when a page was last there; 0: none yet
    std::vector<uint8_t> facePixels_;
    int preview_ = 0;               // companion3d::showAs
    SDL_Window* win_ = nullptr;
    SDL_Renderer* ren_ = nullptr;
    SDL_Texture* frameTex_ = nullptr;
    SDL_Texture* maskTex_ = nullptr;
    int texW_ = 0, texH_ = 0;
    hal::DisplayShape maskShape_ = hal::DisplayShape::Rectangle;
    int maskW_ = 0, maskH_ = 0;
    int scale_ = 2;         // the zoom step the user picked (+/-, --scale)
    // Window points per panel pixel. Starts as scale_; when the panel's
    // resolution changes under the user (a device links with its own panel),
    // it changes so the panel keeps its size on screen.
    float zoom_ = 2.0f;
    int laidW_ = 0, laidH_ = 0;  // the panel resolution layout() last used
    std::string zoomLabel() const;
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
    companion3d::Mesh companion_;
    companion3d::Raster companionRaster_;
    SDL_Texture* companionTex_=nullptr;
    int companionSize_=0;
    int companionId_ = 0, materialId_ = 1, qualityId_ = 0;
    bool furWanted_ = true, furShown_ = false;
    std::unique_ptr<FurRenderer> fur_;
    companion3d::TrumboRig furRig_;
    companion3d::CoatHand furHand_;
    FurPace furPace_;
    std::string furTrouble_;  // why the graphics chip is not used
    uint64_t furAt_ = 0;      // the last picture
    float furFps_ = 0, petted_ = 0;
    uint64_t strokedAt_ = 0;
    bool handTurns_ = false, handStrokes_ = false;
    int handX_ = 0;
    std::optional<companion3d::CoatHit> handAt_;
    float companionAngle_ = .3f;
    bool autoRotate_ = false;
    int earTouched_ = 0;  // the 3D elephant's ear under the last click: 1 or -1
    uint64_t earTouchedAt_ = 0;
    int companionAction_=0;
    uint64_t companionActionStart_=0;
    int moodPreview_ = 0;  // F7
    int bitPreview_ = 0;   // J
    std::string micLabel_;
    bool memoryView_ = false;  // F3: what the toy remembers instead of the device panel
    int memoryScroll_ = 0;
    bool voiceView_ = false;  // F4: the voices to choose from
    int voiceCursor_ = 0;
    bool markView_ = false;   // X: mark the toy's last line (reason, then note | better line)
    int markReason_ = -1;     // chosen reason; the note is typed next
    bool notesView_ = false;  // F6: the grown-up's marks
    int notesCursor_ = 0;
    std::string skipText_;
    bool typing_ = false;  // the child's words (or a mark's note) are being typed
    std::string typed_;
    uint64_t releaseAt_ = 0;  // auto-release of the squeeze after typed words

    bool voiceDrop_ = false;  // Shift+V
    int dropCursor_ = 0;
    int dropFirst_ = 0;
    SDL_Rect dropBox_{};
    std::vector<SDL_Rect> dropRows_;

    enum StudioField { kModelField, kPitchField, kNameField, kSaveField, kFavesField, kFieldCount };
    bool studio_ = false;  // Ctrl+V
    int studioFocus_ = kModelField;
    bool modelOpen_ = false;  // the model drop-down is unfolded
    int modelCursor_ = 0;
    int modelFirst_ = 0;
    int favesCursor_ = 0;
    int favesFirst_ = 0;
    bool pitchDrag_ = false;
    std::string faveName_;
    std::vector<brain::VoiceFavourite> faves_;
    bool favesLoaded_ = false;
    SDL_Rect modelBox_{}, pitchTrack_{}, nameBox_{}, saveBtn_{}, favesBox_{};
    std::vector<SDL_Rect> modelRows_, faveRows_;

    bool help_ = false;  // ? or F1
    // Esc asks before quitting; closing the window (or Cmd+W / Cmd+Q) does not.
    bool quitAsk_ = false;
    void drawQuitAsk();

    bool menu_ = false;  // the Menu button's list
    int menuCursor_ = 0;  // index into menuItems()
    int menuFirst_ = 0;
    SDL_Rect menuButton_{}, menuBox_{};
    std::vector<std::pair<SDL_Rect, int>> menuRows_;  // row rect, index into menuItems()
    int presetIndex_ = -1;  // the display preset last chosen (1-5), -1: the start one
    uint64_t llmCheckedAt_ = 0;
    bool llmOn_ = false;    // the LLM toggle (starts on when the chain exists)

    bool logView_ = false;  // L
    uint32_t logSel_ = 0;   // the selected toy line, by said id (survives trimming); 0: none
    int logScroll_ = 0;     // lines hidden at the bottom (0: newest in view)
    bool logFollow_ = false;  // scroll so the selection shows (set when it moves, not on wheel)
    std::vector<std::pair<SDL_Rect, uint32_t>> logRows_;  // drawn toy lines: rect, said id
    uint32_t markId_ = 0;   // the line being marked: a said id, 0 = the last line (X)
    bool markFromLog_ = false;  // the mark view returns to the log when done
};

bool Window::initPage() {
    server_ = std::make_unique<UiServer>(uiFiles());
    std::string err;
    if (!server_->start(opt_.uiPort, err)) {
        std::fprintf(stderr, "toy-sim: cannot serve the page (%s); try --classic-window\n", err.c_str());
        return false;
    }
    const std::string profile = opt_.storageDir.empty() ? ".toy-sim/ui-profile" : opt_.storageDir + "/ui-profile";
    // A window left by an earlier run comes back by itself (it tries every
    // second). Another one beside it would have every picture drawn twice.
    std::error_code ec;
    const bool browserRuns = std::filesystem::is_symlink(std::filesystem::u8path(profile + "/SingletonLock"), ec);  // Chrome's, not on Windows
    for (int i = 0; opt_.openPage && browserRuns && i < 25 && !server_->clients(); ++i) SDL_Delay(100);
    const std::string how = !opt_.openPage         ? "waiting for a page"
                            : server_->clients() ? "in the window that was already open"
                                                 : openPageWindow(server_->url(), profile, 1200, 880);
    std::printf("toy-sim: page %s (%s)\n", server_->url().c_str(), how.c_str());
    std::fflush(stdout);
    return true;
}

bool Window::initClassic() {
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
    return true;
}

bool Window::init() {
    // The page needs no display here: without one only the soft fur is missing.
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0 && (!page_ || SDL_Init(SDL_INIT_EVENTS) != 0)) {
        std::fprintf(stderr, "toy-sim: SDL_Init failed: %s\n", SDL_GetError());
        return false;
    }
    // No sound card is not fatal: the toy still runs, without mic and speaker.
    const bool audio = SDL_InitSubSystem(SDL_INIT_AUDIO) == 0;
    if (!audio) std::fprintf(stderr, "toy-sim: no audio (%s)\n", SDL_GetError());
    scale_ = opt_.scale;
    zoom_ = static_cast<float>(scale_);
    if (!(page_ ? initPage() : initClassic())) return false;

    SDL_AudioSpec want{}, have{};
    want.freq = static_cast<int>(opt_.sampleRate);
    want.format = AUDIO_S16SYS;
    want.channels = 1;
    want.samples = 512;
    if (audio && !opt_.muteAudioOut) {
        play_ = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
        if (play_) SDL_PauseAudioDevice(play_, 0);
        else std::fprintf(stderr, "toy-sim: no speaker device (%s); audio is not played\n", SDL_GetError());
    }
    if (app_.device) app_.device->setPcPlayer(play_ != 0);  // --laptop-speaker needs a player
    micLabel_ = opt_.mic == MicMode::Tone ? "tone" : opt_.mic == MicMode::Wav ? "wav file" : "silence";
    if (opt_.mic == MicMode::Device) {
        cap_ = audio ? SDL_OpenAudioDevice(nullptr, 1, &want, &have, 0) : 0;
        if (cap_) {
            micLabel_ = "PC microphone";
        } else {
            std::fprintf(stderr, "toy-sim: no microphone (%s); using a test tone\n", SDL_GetError());
            app_.micSource = MicSource(MicMode::Tone, opt_.sampleRate, opt_.toneHz);
            micLabel_ = "tone (no mic found)";
        }
    }
    SDL_StopTextInput();  // on only while the child's words are typed
    llmOn_ = app_.llm != nullptr;  // main.cpp gives the link the chain whenever it exists
    if (FILE* f = std::fopen(".toy-sim-companion", "r")) {
        int c=0,m=0,q=0,a=0,fur=1; float angle=.3f;
        // Files from before the soft fur have five numbers: those start on long fur once.
        if (const int n=std::fscanf(f,"%d %d %d %f %d %d",&c,&m,&q,&angle,&a,&fur); n>=5) {
            companionId_=std::clamp(c,-1,2); if(n==6) materialId_=companion3d::validMaterial(m); furWanted_=fur!=0; qualityId_=std::clamp(q,0,1);
            companionAngle_=std::isfinite(angle)?std::clamp(angle,-6.3f,6.3f):.3f; autoRotate_=a!=0;
        }
        std::fclose(f);
    }
    layout();
    return true;
}

void Window::shutdown() {
    if (win_ || server_) if (FILE* f=std::fopen(".toy-sim-companion","w")) { std::fprintf(f,"%d %d %d %f %d %d\n",companionId_,materialId_,qualityId_,companionAngle_,autoRotate_?1:0,furWanted_?1:0); std::fclose(f); }
    if (server_) server_->stop();
    if (cap_) SDL_CloseAudioDevice(cap_);
    if (play_) SDL_CloseAudioDevice(play_);
    fur_.reset();
    if (companionTex_) SDL_DestroyTexture(companionTex_);
    if (maskTex_) SDL_DestroyTexture(maskTex_);
    if (frameTex_) SDL_DestroyTexture(frameTex_);
    if (ren_) SDL_DestroyRenderer(ren_);
    if (win_) SDL_DestroyWindow(win_);
    SDL_Quit();
}

std::string Window::zoomLabel() const {
    char buf[16];
    if (zoom_ == std::round(zoom_)) std::snprintf(buf, sizeof buf, "x%d", static_cast<int>(zoom_));
    else std::snprintf(buf, sizeof buf, "x%.2f", zoom_);
    return buf;
}

void Window::layout() {
    const auto info = sim_.eyes.info();
    laidW_ = info.width;
    laidH_ = info.height;
    if (page_) {
        disp_ = {0, 0, 1000, 1000};  // the page's picture, whatever its size
        return;
    }
    disp_ = {kPad, kPad, std::max(1, static_cast<int>(std::lround(info.width * zoom_))),
             std::max(1, static_cast<int>(std::lround(info.height * zoom_)))};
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
    switch (e.type) {
        case SDL_QUIT: running_ = false; break;
        case SDL_WINDOWEVENT:  // the fur's hidden window keeps SDL from quitting by itself
            if (e.window.event == SDL_WINDOWEVENT_CLOSE) running_ = false;
            break;
        case SDL_MOUSEBUTTONDOWN:
            if (quitAsk_) {
                quitAsk_ = false;  // a click stays
                break;
            }
            if (help_) {
                help_ = false;
                break;
            }
            if (e.button.button == SDL_BUTTON_LEFT && !typing_ && inside(menuButton_, e.button.x, e.button.y)) {
                menu_ = !menu_;
                if (menu_) studio_ = voiceDrop_ = false;
                break;
            }
            if (menu_) {
                if (e.button.button == SDL_BUTTON_LEFT) menuClick(e.button.x, e.button.y);
                else menu_ = false;
                break;
            }
            if (studio_) {
                if (e.button.button == SDL_BUTTON_LEFT) studioClick(e.button.x, e.button.y);
                break;
            }
            if (voiceDrop_) {
                if (e.button.button == SDL_BUTTON_LEFT) voiceDropClick(e.button.x, e.button.y);
                break;
            }
            if (logView_ && !typing_ && e.button.button == SDL_BUTTON_LEFT && logClick(e.button.x, e.button.y)) break;
            if (e.button.button == SDL_BUTTON_LEFT) {
                SDL_Point pt{e.button.x, e.button.y};
                if (SDL_PointInRect(&pt, &disp_)) {
                    mouseSqueeze_ = true;
                    touchEar(pt);
                    apply("squeeze_down");
                }
            }
            if (e.button.button == SDL_BUTTON_RIGHT) handDown(e.button.x, e.button.y);
            break;
        case SDL_MOUSEMOTION:
            if (handTurns_ || handStrokes_) handMove(e.motion.x, e.motion.y);
            if (pitchDrag_) pitchFromMouse(e.motion.x, false);
            break;
        case SDL_MOUSEWHEEL:
            if (menu_) menuWheel(e.wheel.y);
            else if (studio_) studioWheel(e.wheel.y);
            else if (logView_) logScroll_ = std::max(0, logScroll_ + e.wheel.y);
            else if (voiceDrop_ && app_.voices) {
                const int n = static_cast<int>(app_.voices->voicesFor(voiceLang()).size());
                if (n) dropCursor_ = std::clamp(dropCursor_ - e.wheel.y, 0, n - 1);
            }
            break;
        case SDL_MOUSEBUTTONUP:
            if (e.button.button == SDL_BUTTON_RIGHT) handTurns_ = handStrokes_ = false;
            if (e.button.button == SDL_BUTTON_LEFT && pitchDrag_) {
                pitchDrag_ = false;
                pitchFromMouse(e.button.x, true);
                pitchChanged(app_.voices->pitch(), true);
                break;
            }
            if (e.button.button == SDL_BUTTON_LEFT && mouseSqueeze_) {
                mouseSqueeze_ = false;
                apply("squeeze_up");
            }
            break;
        case SDL_TEXTINPUT:
            if (typing_) {
                // The digit that picked a mark's reason is not part of the note.
                const bool skip = !skipText_.empty() && skipText_ == e.text.text;
                skipText_.clear();
                if (!skip) typeText(e.text.text);
            } else if (studio_ && studioFocus_ == kNameField && faveName_.size() < 48) {
                faveName_ += e.text.text;
            }
            break;
        case SDL_KEYUP:
            if (e.key.keysym.sym == SDLK_SPACE && spaceSqueeze_) {
                spaceSqueeze_ = false;
                apply("squeeze_up");
            }
            break;
        case SDL_KEYDOWN: {
            if (typing_) {
                const SDL_Keycode k = e.key.keysym.sym;
                if (k == SDLK_RETURN || k == SDLK_KP_ENTER) {
                    if (markView_) submitMark();
                    else submitTyped();
                } else if (k == SDLK_ESCAPE) {
                    typing_ = false;
                    SDL_StopTextInput();
                    if (markView_) markReason_ = -1;
                }
                else if (k == SDLK_BACKSPACE && !typed_.empty()) {
                    // Remove one UTF-8 character.
                    while (!typed_.empty()) {
                        const auto c = static_cast<unsigned char>(typed_.back());
                        typed_.pop_back();
                        if ((c & 0xC0) != 0x80) break;
                    }
                }
                break;
            }
            if (quitAsk_) {
                // Enter or Y quits; Esc, N or any other key stays.
                const SDL_Keycode k = e.key.keysym.sym;
                if (k == SDLK_RETURN || k == SDLK_KP_ENTER || k == SDLK_y) running_ = false;
                quitAsk_ = false;
                break;
            }
            if (help_) {
                const SDL_Keycode k = e.key.keysym.sym;
                if (k == SDLK_ESCAPE || k == SDLK_F1 || k == SDLK_SLASH || k == SDLK_QUESTION) help_ = false;
                break;
            }
            if (menu_) {
                menuKey(e.key);
                break;
            }
            if (studio_) {
                studioKey(e.key);
                break;
            }
            if (voiceDrop_) {
                voiceDropKey(e.key);
                break;
            }
            if (markView_) {
                const SDL_Keycode k = e.key.keysym.sym;
                const int n = static_cast<int>(brain::allMarkReasons().size());
                if (k >= SDLK_1 && k < SDLK_1 + n) {
                    markReason_ = static_cast<int>(k - SDLK_1);
                    skipText_ = std::to_string(markReason_ + 1);
                    typing_ = true;
                    typed_.clear();
                    SDL_StartTextInput();
                } else if (k == SDLK_ESCAPE || k == SDLK_x) {
                    markView_ = false;
                    markReason_ = -1;
                    if (markFromLog_) logView_ = true;  // back to the conversation
                    markFromLog_ = false;
                }
                break;
            }
            if (logView_ && app_.conversation && logKey(e.key)) break;
            if (notesView_ && app_.feedback) {
                const SDL_Keycode k = e.key.keysym.sym;
                auto& notes = app_.feedback->notes();
                const int n = static_cast<int>(notes.size());
                // The list shows the newest first.
                const auto at = [&]() -> brain::FeedbackNote& { return notes[static_cast<size_t>(n - 1 - notesCursor_)]; };
                if (k == SDLK_UP && n) notesCursor_ = (notesCursor_ + n - 1) % n;
                else if (k == SDLK_DOWN && n) notesCursor_ = (notesCursor_ + 1) % n;
                else if (k == SDLK_SPACE && n) {
                    at().active = !at().active;
                    saveFeedback(app_);
                } else if ((k == SDLK_DELETE || k == SDLK_BACKSPACE) && n) {
                    notes.erase(notes.begin() + (n - 1 - notesCursor_));
                    notesCursor_ = std::max(0, std::min(notesCursor_, n - 2));
                    saveFeedback(app_);
                } else if (k == SDLK_ESCAPE || k == SDLK_F6) {
                    notesView_ = false;
                }
                break;
            }
            if (voiceView_ && app_.voices) {
                const SDL_Keycode k = e.key.keysym.sym;
                const int n = static_cast<int>(app_.voices->voicesFor(voiceLang()).size());
                if (k == SDLK_UP && n) {
                    voiceCursor_ = (voiceCursor_ + n - 1) % n;
                    break;
                }
                if (k == SDLK_DOWN && n) {
                    voiceCursor_ = (voiceCursor_ + 1) % n;
                    break;
                }
                if ((k == SDLK_RETURN || k == SDLK_KP_ENTER) && n) {
                    chooseVoice(app_.voices->voicesFor(voiceLang())[static_cast<size_t>(voiceCursor_)]);
                    break;
                }
                if (k == SDLK_ESCAPE) {
                    voiceView_ = false;
                    break;
                }
            }
            if (e.key.repeat && e.key.keysym.sym != SDLK_UP && e.key.keysym.sym != SDLK_DOWN &&
                e.key.keysym.sym != SDLK_LEFT && e.key.keysym.sym != SDLK_RIGHT)
                break;
            {
                using A = ActionId;
                const SDL_Keycode k = e.key.keysym.sym;
                const bool shift = (e.key.keysym.mod & KMOD_SHIFT) != 0;
                switch (k) {
                    case SDLK_ESCAPE: runAction(A::Quit); break;
                    case SDLK_SPACE:
                        spaceSqueeze_ = true;
                        apply("squeeze_down");
                        break;
                    case SDLK_s: runAction(A::Stop); break;
                    case SDLK_t: runAction(A::Tap); break;
                    case SDLK_h: runAction(A::Hold); break;
                    case SDLK_k: runAction(A::Shake); break;
                    case SDLK_j: runAction(shift ? A::Lively : A::Bit); break;
                    case SDLK_m: runAction(A::Mute); break;
                    case SDLK_c: runAction(A::Shutter); break;
                    case SDLK_UP: runAction(A::Temperature, 1); break;
                    case SDLK_DOWN: runAction(A::Temperature, -1); break;
                    case SDLK_RIGHT: runAction(A::Battery, 1); break;
                    case SDLK_LEFT: runAction(A::Battery, -1); break;
                    case SDLK_p: runAction(A::Charger); break;
                    case SDLK_r: runAction(A::RoundScreen); break;
                    case SDLK_EQUALS:
                    case SDLK_PLUS:
                    case SDLK_KP_PLUS: runAction(A::Zoom, 1); break;
                    case SDLK_MINUS:
                    case SDLK_KP_MINUS: runAction(A::Zoom, -1); break;
                    case SDLK_F2: runAction(A::Screenshot); break;
                    case SDLK_x: runAction(A::MarkLast); break;
                    case SDLK_F6: runAction(A::Marks); break;
                    case SDLK_l: runAction(A::Conversation); break;
                    case SDLK_b: runAction(A::Band); break;
                    case SDLK_F3: runAction(A::Memory); break;
                    case SDLK_F4: runAction(A::VoicesPage); break;
                    case SDLK_LEFTBRACKET: runAction(A::Pitch, -1); break;
                    case SDLK_RIGHTBRACKET: runAction(A::Pitch, 1); break;
                    case SDLK_v:
                        if (e.key.keysym.mod & KMOD_CTRL) runAction(A::Studio);
                        else if (shift) runAction(A::VoiceList);
                        else runAction(A::NextVoice);
                        break;
                    case SDLK_F1:
                    case SDLK_QUESTION: runAction(A::Help); break;
                    case SDLK_SLASH:
                        if (shift) runAction(A::Help);  // '?'
                        break;
                    case SDLK_PAGEDOWN: runAction(A::MemoryScroll, 1); break;
                    case SDLK_PAGEUP: runAction(A::MemoryScroll, -1); break;
                    case SDLK_RETURN:
                    case SDLK_KP_ENTER: runAction(A::Type); break;
                    case SDLK_F8: runAction(A::Character); break;
                    case SDLK_F9: runAction(A::Material); break;
                    case SDLK_F10: runAction((e.key.keysym.mod & KMOD_SHIFT) ? A::Drawing : A::Quality); break;
                    case SDLK_F11: runAction(A::AutoRotate); break;
                    case SDLK_F12: runAction(A::Movement); break;
                    case SDLK_COMMA: runAction(A::Turn, -1); break;
                    case SDLK_PERIOD: runAction(A::Turn, 1); break;
                    case SDLK_g: runAction(A::Face); break;
                    case SDLK_i: runAction(A::EyePanel); break;
                    case SDLK_F7: runAction(A::Mood, shift ? -1 : 1); break;
                    case SDLK_F5: runAction(A::StartOver); break;
                    default:
                        if (k >= SDLK_1 && k <= SDLK_9) runAction(A::Preset, static_cast<int>(k - SDLK_1) + 1);
                }
            }
            break;
        }
        default: break;
    }
}

// One place for what every key and menu row does (sim_actions.hpp). arg: the
// direction for steppers (+1 / -1), the preset number for Preset (0: next).
void Window::runAction(ActionId id, int arg) {
    using A = ActionId;
    for (const auto& a : simActions())
        if (a.id == id && !available(a, actionContext())) return;
    auto& p = sim_.power.state();
    auto note = [this](const std::string& msg) {
        notice_ = msg;
        noticeUntil_ = sim_.clock.nowMs() + 2500;
    };
    switch (id) {
        case A::Squeeze:
            // A click from the menu: a short squeeze (hold-to-talk needs the key or the face).
            apply("squeeze_down");
            releaseAt_ = sim_.clock.nowMs() + 150;
            break;
        case A::Type:
            if (app_.link) {
                typing_ = true;
                typed_.clear();
                SDL_StartTextInput();
            }
            break;
        case A::Stop: apply("stop"); break;
        case A::Tap:
            // As the round screen sends it: a short squeeze, then the tap.
            apply("squeeze_down");
            apply("squeeze_up");
            apply("tap");
            break;
        case A::Hold: apply("long_press"); break;
        case A::Shake: apply("shake"); break;
        case A::Bit: {
            bitPreview_ = bitPreview_ % (core::kBitCount - 1) + 1;  // skip None
            const auto b = static_cast<core::Bit>(bitPreview_);
            app_.core.playBit(b);
            note(std::string("bit: ") + core::toString(b));
            break;
        }
        case A::Lively:
            app_.core.setLively(!app_.core.character().config().lively);
            note(app_.core.character().config().lively ? "lively character on" : "lively character off");
            break;
        case A::Mute: apply(sim_.muteSwitch ? "mute_off" : "mute_on"); break;
        case A::Shutter: apply(sim_.shutterSwitch ? "shutter_open" : "shutter_close"); break;
        case A::StartOver:
            if (app_.scenario) sayAsChild(app_.scenario->lang() == brain::Lang::Ru ? "давай заново" : "start over");
            break;
        case A::Band: cycleBand(); break;
        case A::Memory:
            memoryView_ = !memoryView_;
            voiceView_ = notesView_ = logView_ = markView_ = false;
            memoryScroll_ = 0;
            break;
        case A::MemoryScroll: memoryScroll_ = std::max(0, memoryScroll_ + 5 * arg); break;
        case A::MarkLast:
            if (app_.feedback && app_.link) {
                markView_ = true;
                markReason_ = -1;
                markId_ = 0;
                markFromLog_ = false;
                memoryView_ = voiceView_ = notesView_ = logView_ = false;
            }
            break;
        case A::Marks:
            if (app_.feedback) {
                notesView_ = !notesView_;
                notesCursor_ = 0;
                memoryView_ = voiceView_ = logView_ = markView_ = false;
            }
            break;
        case A::CloudSync:
            if (app_.cloudMarks) {
                app_.cloudMarks->syncNow();
                const size_t n = app_.cloudMarks->pending();
                note(n ? "cloud: sending " + std::to_string(n) + (n == 1 ? " mark" : " marks") + "..."
                       : "cloud: checking the connection...");
            }
            break;
        case A::Conversation: openLog(!logView_); break;
        case A::NextVoice:
            if (app_.voices) chooseVoice(app_.voices->cycle(voiceLang(), 1, false));
            break;
        case A::VoiceList:
            if (app_.voices) openVoiceDrop();
            break;
        case A::Studio:
            if (app_.voices) openStudio();
            break;
        case A::VoicesPage:
            if (!app_.voices) break;
            voiceView_ = !voiceView_;
            memoryView_ = notesView_ = logView_ = markView_ = false;
            if (voiceView_) {
                const auto list = app_.voices->voicesFor(voiceLang());
                const auto it = std::find(list.begin(), list.end(), app_.voices->current(voiceLang()));
                voiceCursor_ = it == list.end() ? 0 : static_cast<int>(it - list.begin());
            }
            break;
        case A::Pitch:
            if (app_.voices) pitchChanged(app_.voices->setPitch(app_.voices->pitch() + arg), true);
            break;
        case A::Temperature:
            p.temperatureC = std::clamp(p.temperatureC + static_cast<float>(arg), -10.0f, 90.0f);
            break;
        case A::Battery:
            p.batteryPercent = static_cast<uint8_t>(std::clamp(p.batteryPercent + 5 * arg, 0, 100));
            break;
        case A::Charger: p.charging = !p.charging; break;
        case A::RoundScreen:
            apply("shape", sim_.eyes.info().shape == hal::DisplayShape::Round ? "rect" : "round");
            break;
        case A::Preset: {
            const int n = static_cast<int>(presets().size());
            if (!n) break;
            const int i = arg > 0 ? arg - 1 : (presetIndex_ + 1) % n;
            if (i >= n) break;
            presetIndex_ = i;
            sim_.eyes.setInfo(presets()[static_cast<size_t>(i)].display);
            note(std::string("preset ") + presets()[static_cast<size_t>(i)].name);
            zoom_ = static_cast<float>(scale_);  // a chosen panel shows at the chosen zoom
            layout();
            break;
        }
        case A::Zoom:
            scale_ = std::clamp(scale_ + arg, 1, 8);
            zoom_ = static_cast<float>(scale_);
            layout();
            break;
        case A::Screenshot: screenshot(); break;
        case A::Face: {
            companionId_ = -1;
            // plush -> classic -> eye -> plush
            const auto f = app_.core.status().face;
            app_.core.setFaceStyle(f == core::FaceStyle::Plush     ? core::FaceStyle::Classic
                                   : f == core::FaceStyle::Classic ? core::FaceStyle::Eye
                                                                   : core::FaceStyle::Plush);
            note(std::string("face: ") + core::toString(app_.core.status().face));
            break;
        }
        case A::EyePanel: {
            // The goggle eye's panels: eye -> info -> text (what the toy said last) -> eye.
            const auto cur = app_.core.status().panel;
            const auto next = cur == core::FacePanel::Face   ? core::FacePanel::Info
                              : cur == core::FacePanel::Info ? core::FacePanel::Text
                                                             : core::FacePanel::Face;
            if (next == core::FacePanel::Text) app_.core.showText("");
            else app_.core.showPanel(next);
            note(std::string("panel: ") + core::toString(next) +
                 (app_.core.status().face == core::FaceStyle::Eye ? "" : " (G to the eye face)"));
            break;
        }
        case A::Mood: {
            // Preview the moods one by one (Shift: back).
            const int n = core::kMoodCount;
            moodPreview_ = (moodPreview_ + (arg < 0 ? n - 1 : 1)) % n;
            const auto m = static_cast<core::Mood>(moodPreview_);
            app_.core.showMood(m, 4000);
            note(std::string("mood: ") + core::toString(m));
            break;
        }
        case A::Character: companionId_ = companionId_ < 0 ? 0 : -1; break;
        case A::Material:
            materialId_ = companion3d::nextMaterial(materialId_);
            furPace_.reset();
            break;
        case A::Quality:
            qualityId_ = 1 - qualityId_;
            furPace_.reset();
            break;
        case A::Drawing:
            furWanted_ = !furWanted_;
            furTrouble_.clear();  // on again: try again
            furPace_.reset();
            note(furWanted_ ? "soft fur, drawn by the graphics chip" : "fur drawn by the processor");
            break;
        case A::AutoRotate: autoRotate_ = !autoRotate_; break;
        case A::Movement:
            companionAction_ = (companionAction_ + 1) % 9;
            companionActionStart_ = sim_.clock.nowMs();
            break;
        case A::Turn: companionAngle_ = std::remainder(companionAngle_ + .18f * static_cast<float>(arg), 6.2831853f); break;
        case A::LaptopSpeaker:
            if (app_.device) {
                const bool on = !app_.device->laptopSpeakerWanted();
                app_.device->setLaptopSpeaker(on);
                if (!on && play_ && app_.deviceActive()) SDL_ClearQueuedAudio(play_);  // quiet now
                note(std::string("laptop speaker: ") + (on ? "on" : "off") +
                     (app_.deviceActive() || app_.device->laptopSpeaker() == on ? "" : " (after this line)"));
            }
            break;
        case A::OpenTalk:
            setOpenTalk(app_, !app_.openTalk);
            note(app_.openTalk ? "talk without a squeeze: on" : "talk without a squeeze: off");
            break;
        case A::Llm:
            if (app_.link && app_.llm) {
                llmOn_ = !llmOn_;
                app_.link->setUnderstander(llmOn_ ? app_.llm : nullptr);
                app_.llmOn = llmOn_;
                note(std::string("LLM: ") + (llmOn_ ? "on" : "off (the script's own rules)"));
            }
            break;
        case A::Help: help_ = true; break;
        case A::Quit: quitAsk_ = true; break;  // Esc: ask first (drawQuitAsk)
    }
}

ActionContext Window::actionContext() const {
    ActionContext c;
    c.brain = app_.scenario != nullptr;
    c.link = app_.link != nullptr && app_.feedback != nullptr;
    c.voices = app_.voices != nullptr;
    c.feedback = app_.feedback != nullptr;
    c.device = app_.device != nullptr;
    c.llm = app_.link != nullptr && app_.llm != nullptr;
    c.cloud = app_.cloudMarks != nullptr;
    c.openTalk = app_.canOpenTalk;
    return c;
}

void Window::pumpAudio(uint64_t now) {
    // Device mode with a device attached: its mic and speaker are the toy's.
    if (app_.deviceActive()) {
        if (capturing_) {
            SDL_PauseAudioDevice(cap_, 1);
            capturing_ = false;
        }
        micLevel_ = sim_.mic.started() ? 0.3f : 0.0f;
        if (play_ && sim_.speaker.stopCount() != lastStopCount_) SDL_ClearQueuedAudio(play_);
        lastStopCount_ = sim_.speaker.stopCount();
        lastDrainMs_ = now;
        if (play_ && app_.device->laptopSpeaker()) {
            // The voice went to the device as usual; play each sample here when
            // the device plays it, so the PC sounds with the device's latency.
            int16_t buf[512];
            size_t n;
            while ((n = app_.device->takeLaptopAudio(buf, 512)) > 0) {
                app_.speakerWav.write(buf, n);
                SDL_QueueAudio(play_, buf, static_cast<Uint32>(n * 2));
            }
            app_.device->setLaptopQueued(SDL_GetQueuedAudioSize(play_) / 2);
        }
        return;
    } else if (cap_) {
        // Microphone: PC capture device, or the generated/WAV source.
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

    // --laptop-speaker through the simulated link: the voice comes out of the
    // simulated device speaker (late, with its gaps), not straight from the core.
    DevicePump* viaLink = app_.device && app_.device->simulatedLink() ? app_.device : nullptr;
    auto take = [&](int16_t* out, size_t n) {
        return viaLink ? viaLink->playLaptop(out, n) : sim_.speaker.drain(out, n);
    };
    // Speaker: keep ~80 ms queued on the PC device; a stop flushes it (through
    // the link the stop arrives late, as it would on the device).
    if (sim_.speaker.stopCount() != lastStopCount_) {
        lastStopCount_ = sim_.speaker.stopCount();
        if (play_ && !viaLink) SDL_ClearQueuedAudio(play_);
    }
    int16_t buf[512];
    if (play_) {
        const size_t target = opt_.sampleRate * 80 / 1000;
        size_t queued = SDL_GetQueuedAudioSize(play_) / 2;
        while (queued < target) {
            const size_t n = take(buf, std::min<size_t>(512, target - queued));
            if (n == 0) break;
            app_.speakerWav.write(buf, n);
            SDL_QueueAudio(play_, buf, static_cast<Uint32>(n * 2));
            queued += n;
        }
        if (!viaLink) sim_.speaker.setDevicePending(queued);  // else the pump counts the link
    } else {
        // No sound card: consume in real time so playback still ends.
        size_t due = static_cast<size_t>((now - lastDrainMs_) * opt_.sampleRate / 1000);
        while (due > 0) {
            const size_t n = take(buf, std::min<size_t>(512, due));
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

int Window::utext(int x, int y, const std::string& s, Color c, int maxWidth, int maxLines) {
    const auto lines = core::wrapText(core::FontSize::Small, s, maxWidth);
    const int lh = core::lineHeight(core::FontSize::Small);
    int row = 0;
    for (const auto& line : lines) {
        if (row >= maxLines) break;
        int cx = x;
        for (size_t i = 0; i < line.size();) {
            const core::GlyphView g = core::glyph(core::FontSize::Small, core::nextCodePoint(line, i));
            for (int gy = 0; gy < g.height; ++gy) {
                for (int gx = 0; gx < g.width; ++gx) {
                    const uint8_t a = g.coverage(gx, gy);
                    if (!a) continue;
                    SDL_SetRenderDrawColor(ren_, c.r, c.g, c.b, static_cast<Uint8>(a * 17));
                    SDL_RenderDrawPoint(ren_, cx + g.xOffset + gx, y + row * lh + g.yOffset + gy);
                }
            }
            cx += g.advance;
        }
        ++row;
    }
    return row * lh;
}

void Window::sayAsChild(const std::string& words) {
    if (words.empty() || mouseSqueeze_ || spaceSqueeze_) return;
    // Simulated speech recognition: these words are the next turn's transcript.
    apply("child_says", words);
    if (sim_.muteSwitch) {  // mute is about the microphone: typed words still reach the toy
        app_.muteAgain = true;
        apply("mute_off");
    }
    apply("squeeze_down");
    releaseAt_ = sim_.clock.nowMs() + 600;
}

void Window::submitTyped() {
    typing_ = false;
    SDL_StopTextInput();
    sayAsChild(typed_);
    typed_.clear();
}

void Window::say(const std::string& msg) {
    notice_ = msg;
    noticeUntil_ = sim_.clock.nowMs() + 4000;
    std::printf("toy-sim: %s\n", msg.c_str());
    std::fflush(stdout);
}

size_t Window::notePartChars() const {
    const size_t bar = typed_.find('|');
    return brain::toU32(bar == std::string::npos ? typed_ : typed_.substr(bar + 1)).size();
}

void Window::typeText(const std::string& s) {
    // A mark's note and its better line hold so many characters each; more is
    // refused here, where it shows, instead of being cut when saved.
    if (markView_ && s.find('|') == std::string::npos &&
        notePartChars() + brain::toU32(s).size() > brain::FeedbackBook::kMaxNoteChars)
        return;
    typed_ += s;
}

int Window::typedBox(int x, int y, int minLines, int maxLines) {
    const bool caret = (sim_.clock.nowMs() / 500) % 2 == 0;
    const auto lines = core::wrapText(core::FontSize::Small, typed_ + (caret ? "|" : " "), kPanelW - 20);
    const int n = static_cast<int>(lines.size());
    const int rows = std::clamp(n, minLines, maxLines);
    const int lh = core::lineHeight(core::FontSize::Small);
    SDL_Rect box{x, y, kPanelW - 8, rows * lh + 8};
    SDL_SetRenderDrawColor(ren_, 60, 66, 80, 255);
    SDL_RenderFillRect(ren_, &box);
    for (int i = std::max(0, n - rows), row = 0; i < n; ++i, ++row)
        utext(x + 6, y + 4 + row * lh, lines[static_cast<size_t>(i)], kText, kPanelW, 1);
    return box.h;
}

void Window::drawLlm(int x, int y) {
    text(x, y, "LLM", kDim);
    std::string s;
    Color c = kDim;
    if (!app_.chain) {
        s = "none: the script's own rules";
    } else if (!llmOn_) {
        s = "switched off";
    } else {
        s = "not answering";
        c = kRed;
        const auto list = app_.chain->health();
        for (size_t i = 0; i < list.size(); ++i) {
            const auto& h = list[i];
            if (h.state != "ready" && h.state != "unchecked") continue;
            s = h.name + (h.state == "unchecked" ? " (checking)" : h.lastMs ? "  " + std::to_string(h.lastMs) + " ms" : " ready");
            c = h.state == "unchecked" ? kDim : i == 0 ? kGreen : kYellow;  // yellow: a fallback answers
            break;
        }
        if (c.r == kRed.r && c.g == kRed.g && !list.empty()) s += ": " + list.front().name + " " + list.front().why;
    }
    led(x + 90, y, true, c);
    text(x + 106, y, s.substr(0, 34), c);
}

void Window::submitMark() {
    typing_ = false;
    SDL_StopTextInput();
    if (markReason_ < 0) return;
    // "note | better line": the part after '|' is the better line.
    std::string spec = brain::toString(brain::allMarkReasons()[static_cast<size_t>(markReason_)]);
    const size_t bar = typed_.find('|');
    spec += "|" + (bar == std::string::npos ? typed_ : typed_.substr(0, bar) + "|" + typed_.substr(bar + 1));
    std::string msg;
    markSaid(app_, markId_ ? markId_ : app_.link->lastSaidId(), spec, msg);
    say(msg);
    typed_.clear();
    markReason_ = -1;
    markView_ = false;
    if (markFromLog_) logView_ = true;  // back to the conversation, now with the mark
    markFromLog_ = false;
    markId_ = 0;
}

void Window::cycleBand() {
    if (!app_.scenario) return;
    // auto -> 2 -> 3-4 -> 5-6 -> 7-8 -> 9-10 -> auto
    const std::string cur = app_.scenario->profile().bandOverride;
    const auto& bands = brain::allAgeBands();
    std::string next;
    if (cur.empty()) {
        next = brain::toString(bands.front());
    } else {
        for (size_t i = 0; i < bands.size(); ++i)
            if (cur == brain::toString(bands[i])) next = i + 1 < bands.size() ? brain::toString(bands[i + 1]) : "";
    }
    app_.scenario->setBandOverride(next);
    say(std::string("age band ") + brain::toString(app_.scenario->band()) + (next.empty() ? " (from the age)" : " (pinned)"));
}

void Window::drawMark(int x, int y) {
    const int lh = 18;
    const int bottom = disp_.y + std::max(disp_.h, kMinH - 2 * kPad);
    text(x, y, "MARK WHAT THE TOY SAID", kAccent);
    y += lh + 6;
    // The line chosen in the log (L), else the last one (X).
    const bridge::SaidRecord* rec = markId_ ? app_.link->said(markId_) : nullptr;
    const brain::SaidLine& said = rec ? rec->said : app_.link->lastSaid();
    if (said.text.empty()) {
        text(x, y, "The toy has not said anything yet.", kDim);
        y += lh;
    } else {
        y += utext(x, y - 2, "\"" + said.text + "\"", kText, kPanelW - 8, 6) + 2;
        text(x, y, ("from " + said.source).substr(0, 40), kDim);
        y += lh + 6;
    }
    const auto& reasons = brain::allMarkReasons();
    for (size_t i = 0; i < reasons.size(); ++i) {
        // While the note is typed only its reason stays, so the text has room.
        if (markReason_ >= 0 && static_cast<int>(i) != markReason_) continue;
        char line[64];
        std::snprintf(line, sizeof line, "%zu  %s%s", i + 1, brain::describe(reasons[i]),
                      brain::familyWide(reasons[i]) ? "" : "  (this child)");
        text(x, y, line, static_cast<int>(i) == markReason_ ? kGreen : kText);
        y += lh - 2;
    }
    y += 8;
    if (markReason_ >= 0) {
        text(x, y, "Note | better line (optional):", kDim);
        y += lh;
        const int line = core::lineHeight(core::FontSize::Small);
        y += typedBox(x, y, 4, std::max(4, (bottom - 80 - y) / line)) + 6;
        const size_t used = notePartChars(), most = brain::FeedbackBook::kMaxNoteChars;
        const bool better = typed_.find('|') != std::string::npos;
        text(x, y, std::string(better ? "better line " : "note ") + std::to_string(used) + " / " + std::to_string(most),
             used >= most ? kRed : used + 50 >= most ? kYellow : kDim);
        y += lh;
    }
    y = std::max(y, bottom - 52);
    text(x, y, markReason_ < 0 ? "1-8 reason   Esc cancel" : "Enter save   Esc back", kDim);
    y += lh - 2;
    text(x, y, "Marks change what the toy says next", kDim);
}

void Window::drawNotes(int x, int y) {
    const int lh = 18;
    const int bottom = disp_.y + std::max(disp_.h, kMinH - 2 * kPad);
    const auto& notes = app_.feedback->notes();
    char head[64];
    std::snprintf(head, sizeof head, "MARKED BY A GROWN-UP (%zu)", notes.size());
    text(x, y, head, kAccent);
    y += lh;
    if (app_.cloudMarks) {
        const std::string st = app_.cloudMarks->status();
        const bool ok = st.find("wait") == std::string::npos && (st.find("connected") != std::string::npos || st.find("sent") != std::string::npos);
        y += utext(x, y - 2, st, ok ? kGreen : kYellow, kPanelW - 8, 2);
    }
    y += 6;
    if (notes.empty()) {
        text(x, y, "None yet: X marks the toy's last line.", kDim);
        y += lh;
    }
    const int n = static_cast<int>(notes.size());
    notesCursor_ = std::clamp(notesCursor_, 0, std::max(0, n - 1));
    for (int i = std::max(0, notesCursor_ - 2); i < n && y < bottom - 70; ++i) {
        const brain::FeedbackNote& note = notes[static_cast<size_t>(n - 1 - i)];
        if (i == notesCursor_) {
            SDL_Rect r{x - 4, y - 3, kPanelW - 4, lh};
            SDL_SetRenderDrawColor(ren_, 50, 56, 70, 255);
            SDL_RenderFillRect(ren_, &r);
        }
        std::string h = std::string(note.active ? "" : "[off] ") + brain::describe(note.reason) + "  " +
                        (note.child.empty() ? "family" : note.child) + "  " + note.band;
        utext(x, y - 2, h, note.active ? kYellow : kDim, kPanelW - 8, 1);
        y += lh - 2;
        y += utext(x + 12, y - 2, "\"" + note.line + "\"", note.active ? kText : kDim, kPanelW - 16, 2);
        if (!note.note.empty()) y += utext(x + 12, y - 2, "note: " + note.note, kDim, kPanelW - 16, 2);
        if (!note.better.empty()) y += utext(x + 12, y - 2, "better: " + note.better, kGreen, kPanelW - 16, 2);
        y += 6;
    }
    y = std::max(y, bottom - 52);
    text(x, y, "Up/Down pick  Space on/off  Del remove", kDim);
    y += lh - 2;
    text(x, y, "F6 back   (saved; --show-memory prints)", kDim);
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

void Window::drawMemory(int x, int y) {
    const auto& p = app_.scenario->profile();
    const int lh = 18;
    const int bottom = disp_.y + std::max(disp_.h, kMinH - 2 * kPad);
    text(x, y, "WHAT THE TOY REMEMBERS", kAccent);
    y += lh + 6;
    auto field = [&](const char* k, const std::string& v) {
        text(x, y, k, kDim);
        utext(x + 90, y - 2, v.empty() ? "-" : v, kText, kPanelW - 94, 1);
        y += lh;
    };
    field("Child", p.childName);
    field("Toy name", p.toyName);
    field("Age", p.age ? std::to_string(p.age) : "");
    field("Colour", p.colourId);
    field("Animal", p.animal);
    field("Language", brain::toString(p.lang));
    // What talk and games filled in, as far as it fits.
    std::string about;
    for (const auto& a : p.about) about += (about.empty() ? "" : "; ") + std::string(brain::findAboutField(a.id)->what) + ": " + a.text;
    if (!about.empty()) {
        text(x, y, "About", kDim);
        y += std::max(lh, utext(x + 90, y - 2, about, kText, kPanelW - 94, 5));
    }
    // Not saved until the child confirms it: shown so nothing looks lost.
    std::string waiting = app_.scenario->pending();
    if (!app_.scenario->offeredToyName().empty())
        waiting += (waiting.empty() ? "" : ", ") + std::string("toy: ") + app_.scenario->offeredToyName();
    text(x, y, "Step", kDim);
    text(x + 90, y, brain::toString(app_.scenario->step()), kText);
    y += lh;
    if (!waiting.empty()) field("Unconfirmed", waiting);
    y += 8;

    // Newest first; concerns in red at the top.
    std::vector<const brain::Memory*> list;
    for (auto it = p.memories.rbegin(); it != p.memories.rend(); ++it)
        if (it->topic == "concern") list.push_back(&*it);
    const size_t concerns = list.size();
    for (auto it = p.memories.rbegin(); it != p.memories.rend(); ++it)
        if (it->topic != "concern") list.push_back(&*it);
    char tmp[96];
    std::snprintf(tmp, sizeof tmp, "Remembered %zu   for a grown-up %zu", list.size() - concerns, concerns);
    text(x, y, tmp, kDim);
    y += lh + 2;
    if (list.empty()) {
        text(x, y, "Nothing yet: talk to the toy.", kDim);
        y += lh;
    }
    memoryScroll_ = std::min(memoryScroll_, std::max(0, static_cast<int>(list.size()) - 1));
    for (size_t i = static_cast<size_t>(memoryScroll_); i < list.size() && y < bottom - 60; ++i) {
        const brain::Memory& m = *list[i];
        const bool concern = m.topic == "concern";
        const std::string head = (m.day.size() >= 10 ? m.day.substr(5) : m.day) + " " + m.topic;
        text(x, y, head, concern ? kRed : kYellow);
        y += lh - 2;
        y += utext(x + 12, y - 2, concern ? "\"" + m.text + "\"" : m.text + memoryNote(m), kText, kPanelW - 16, 3) + 4;
    }
    y = std::max(y, bottom - 52);
    text(x, y, "F3 back   PgUp/PgDn scroll", kDim);
    y += lh - 2;
    text(x, y, "toy-sim --show-memory prints this", kDim);
}

brain::Lang Window::voiceLang() const {
    return app_.scenario ? app_.scenario->lang() : brain::Lang::Ru;
}

void Window::chooseVoice(const brain::VoiceInfo* v) {
    if (!v || !app_.voices) return;
    const brain::Lang l = voiceLang();
    app_.voices->select(l, v->id);  // saved: the next run starts with it
    const auto list = app_.voices->voicesFor(l);
    const auto it = std::find(list.begin(), list.end(), v);
    if (it != list.end()) voiceCursor_ = static_cast<int>(it - list.begin());
    notice_ = "voice: " + v->id;
    noticeUntil_ = sim_.clock.nowMs() + 3000;
    std::printf("toy-sim: voice %s = %s\n", brain::toString(l), v->id.c_str());
    std::fflush(stdout);
    previewVoice();
}

void Window::previewVoice() {
    if (!app_.link || app_.voice != app_.voices) return;
    const brain::Lang l = voiceLang();
    app_.link->preview(l == brain::Lang::Ru ? "Привет! Теперь у меня такой голос." : "Hi! This is my new voice.", l);
}

void Window::pitchChanged(int now, bool hear) {
    char msg[48];
    std::snprintf(msg, sizeof msg, "pitch %+d semitones", now);
    notice_ = msg;
    noticeUntil_ = sim_.clock.nowMs() + 3000;
    std::printf("toy-sim: voice %s\n", msg);
    std::fflush(stdout);
    if (hear && app_.link && app_.voice == app_.voices) {
        const brain::Lang l = voiceLang();
        app_.link->preview(l == brain::Lang::Ru ? "Вот так я теперь говорю!" : "This is how I sound now!", l);
    }
}

void Window::drawVoices(int x, int y) {
    const int lh = 18;
    const int bottom = disp_.y + std::max(disp_.h, kMinH - 2 * kPad);
    const brain::Lang l = voiceLang();
    text(x, y, l == brain::Lang::Ru ? "VOICES: RUSSIAN" : "VOICES: ENGLISH", kAccent);
    y += lh + 6;
    const auto list = app_.voices->voicesFor(l);
    const brain::VoiceInfo* cur = app_.voices->current(l);
    const int perPage = std::max(1, (bottom - y - 90) / (2 * lh));
    const int first = std::clamp(voiceCursor_ - perPage / 2, 0, std::max(0, static_cast<int>(list.size()) - perPage));
    for (int i = first; i < static_cast<int>(list.size()) && i < first + perPage; ++i) {
        const brain::VoiceInfo& v = *list[static_cast<size_t>(i)];
        if (i == voiceCursor_) {
            SDL_Rect r{x - 4, y - 3, kPanelW - 4, 2 * lh - 2};
            SDL_SetRenderDrawColor(ren_, 50, 56, 70, 255);
            SDL_RenderFillRect(ren_, &r);
        }
        text(x, y, &v == cur ? ">" : " ", kGreen);
        utext(x + 12, y - 2, v.label() + (v.multilingual() ? "  RU+EN" : ""), &v == cur ? kGreen : kText,
              kPanelW - 16, 1);
        y += lh - 2;
        utext(x + 12, y - 2, v.licence, kDim, kPanelW - 16, 1);
        y += lh + 2;
    }
    y = std::max(y + 8, bottom - 70);
    text(x, y, "Up/Down pick   Enter choose + hear", kDim);
    y += lh - 2;
    text(x, y, "V next  Shift+V list  Ctrl+V studio", kDim);
    y += lh - 2;
    char pt[48];
    std::snprintf(pt, sizeof pt, "[ ] pitch, now %+d semitones", app_.voices->pitch());
    text(x, y, pt, kDim);
    y += lh - 2;
    text(x, y, "F4 back   (saved for next time)", kDim);
}

void Window::drawPanel(int x, int y) {
    drawMenuButton(x);
    if (logView_ && app_.conversation) {
        drawLog(x, y);
        return;
    }
    if (markView_ && app_.link) {
        drawMark(x, y);
        return;
    }
    if (notesView_ && app_.feedback) {
        drawNotes(x, y);
        return;
    }
    if (memoryView_ && app_.scenario) {
        drawMemory(x, y);
        return;
    }
    if (voiceView_ && app_.voices) {
        drawVoices(x, y);
        return;
    }
    const auto& st = app_.core.status();
    const auto info = sim_.eyes.info();
    const auto pw = sim_.power.status();
    const int lh = 18;
    char tmp[128];

    text(x, y, "SMART TOY SIMULATOR", kAccent);
    y += lh + 6;
    if (app_.device) {
        // Device mode: where the front device connects, and how the link is.
        const auto ds = app_.device->stats();
        led(x, y, ds.connected, kGreen);
        text(x + 16, y, "Device", kDim);
        if (ds.connected) {
            std::snprintf(tmp, sizeof tmp, "%s %s", ds.hello.device.c_str(), ds.peer.c_str());
            text(x + 90, y, tmp, kGreen);
            y += lh;
            std::snprintf(tmp, sizeof tmp, "rtt %s  rssi %d  up %llu  down %llu",
                          ds.rttMs < 0 ? "?" : (std::to_string(ds.rttMs) + " ms").c_str(), app_.device->rssi(),
                          static_cast<unsigned long long>(ds.framesIn), static_cast<unsigned long long>(ds.framesOut));
            text(x + 90, y, tmp, kText);
        } else {
            text(x + 90, y, "waiting", kYellow);
            y += lh;
            text(x + 16, y, app_.device->url(), kText);
            if (!app_.device->token().empty()) {
                y += lh;
                text(x + 16, y, "token " + app_.device->token(), kDim);
            }
        }
        y += lh + 6;
    }

    std::snprintf(tmp, sizeof tmp, "%dx%d %s  zoom %s", info.width, info.height,
                  info.shape == hal::DisplayShape::Round ? "round" : "rect", zoomLabel().c_str());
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
    std::snprintf(tmp, sizeof tmp, "%s  mood %s%s  %s", core::toString(st.expression), core::toString(st.faceMood),
                  st.faceMoodLevel > 0.01f ? "" : " (faded)", st.bit == core::Bit::None ? "" : core::toString(st.bit));
    text(x + 90, y, tmp, kText);
    y += lh;
    text(x, y, "Feels", kDim);
    std::snprintf(tmp, sizeof tmp, "energy %d%%  joy %+d  bored %d%%", static_cast<int>(st.drives.energy * 100.0f + 0.5f),
                  static_cast<int>(std::lround(st.drives.joy * 100.0f)), static_cast<int>(st.drives.boredom * 100.0f + 0.5f));
    text(x + 90, y, tmp, kText);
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
    if (!app_.scenario) {
        text(x + 90, y, "offline (parrot)", kText);
        y += lh + 8;
    } else {
        const auto& pr = app_.scenario->profile();
        std::snprintf(tmp, sizeof tmp, "introduction %s", brain::toString(pr.lang));
        text(x + 90, y, tmp, kText);
        y += lh;
        text(x, y, "Voice", kDim);
        const brain::VoiceInfo* cv = app_.voices ? app_.voices->current(pr.lang) : nullptr;
        std::string vl = app_.voice != app_.voices ? std::string(app_.voice->name()) : cv ? cv->label() : "babble";
        if (app_.voices && app_.voices->pitch() != 0) {
            char pt[16];
            std::snprintf(pt, sizeof pt, " %+d", app_.voices->pitch());
            vl += pt;
        }
        utext(x + 90, y - 2, vl, kText, kPanelW - 90, 1);
        y += lh;
        text(x, y, "Hearing", kDim);
        text(x + 90, y, std::string(app_.hearing) + " + typed", kText);
        y += lh;
        drawLlm(x, y);
        y += lh;
        text(x, y, "Step", kDim);
        text(x + 90, y, brain::toString(app_.scenario->step()), st.awaitingAnswer ? kYellow : kText);
        y += lh;
        std::string facts = pr.childName.empty() ? "?" : pr.childName;
        facts += " / " + (pr.toyName.empty() ? std::string("?") : pr.toyName);
        if (pr.age) facts += " / " + std::to_string(pr.age);
        facts += " / band " + std::string(brain::toString(app_.scenario->band())) + (pr.bandOverride.empty() ? "" : "*");
        if (!pr.colourId.empty()) facts += " / " + pr.colourId;
        if (!pr.animal.empty()) facts += " / " + pr.animal;
        text(x, y, "Profile", kDim);
        utext(x + 90, y - 2, facts, kText, kPanelW - 90, 1);
        y += lh;
        std::snprintf(tmp, sizeof tmp, "%zu things  (F3 to see)", pr.memories.size());
        text(x, y, "Memory", kDim);
        text(x + 90, y, tmp, kText);
        y += lh + 4;
        text(x, y, "Toy", kGreen);
        y += utext(x + 40, y - 2, st.caption, kText, kPanelW - 44, 4) + 4;
        text(x, y, "Child", kAccent);
        const std::string heard = app_.link->lastHeard();
        y += std::max(lh, utext(x + 48, y - 2, heard, kText, kPanelW - 52, 2)) + 4;
        if (typing_) {
            y += typedBox(x, y, 1, 4) - 22;
        } else {
            SDL_Rect box{x, y, kPanelW - 8, 22};
            SDL_SetRenderDrawColor(ren_, 40, 44, 52, 255);
            SDL_RenderFillRect(ren_, &box);
            text(x + 4, y + 4, "Enter: type what the child says", kDim);
        }
        y += 30;
    }

    const char* help[] = {
        "Space / hold click  squeeze",
        "Enter  child says (typed words)",
        "S stop   M mute   C shutter  F5 restart",
        "Up/Down temp  Left/Right battery",
        "P charger  R round/rect  +/- zoom",
        "1-5 presets  F2 screenshot  F3 memory",
        "V voice  Shift+V list  Ctrl+V voice studio",
        "X mark line  L log  F6 marks  B band",
        "G face plush/classic/eye  F7 next mood",
        "I eye panel: info/text",
        "F4 voices  [ ] pitch  ? all keys  Esc quit",
    };
    for (const char* h : help) {
        text(x, y, h, kDim);
        y += lh - 2;
    }
    if (!notice_.empty() && sim_.clock.nowMs() < noticeUntil_) text(x, y + 6, notice_, kYellow);
}

int Window::windowW() const {
    int w = 0, h = 0;
    SDL_GetWindowSize(win_, &w, &h);
    return w;
}

int Window::windowH() const {
    int w = 0, h = 0;
    SDL_GetWindowSize(win_, &w, &h);
    return h;
}

void Window::fill(const SDL_Rect& r, Color c, Uint8 alpha) {
    SDL_SetRenderDrawColor(ren_, c.r, c.g, c.b, alpha);
    SDL_RenderFillRect(ren_, &r);
}

void Window::frame(const SDL_Rect& r, Color c) {
    SDL_SetRenderDrawColor(ren_, c.r, c.g, c.b, 255);
    SDL_RenderDrawRect(ren_, &r);
}

namespace {

// Keeps the cursor row on screen: the first row to show.
int scrollFirst(int cursor, int first, int rows, int n) {
    if (cursor < first) first = cursor;
    if (cursor >= first + rows) first = cursor - rows + 1;
    return std::clamp(first, 0, std::max(0, n - rows));
}

void popUtf8(std::string& s) {
    while (!s.empty()) {
        const auto c = static_cast<unsigned char>(s.back());
        s.pop_back();
        if ((c & 0xC0) != 0x80) break;
    }
}

constexpr Color kPanelBg{34, 37, 44};
constexpr Color kRowBg{50, 56, 70};
constexpr Color kFieldBg{44, 48, 58};
}  // namespace

// ---- Shift+V: voice drop-down ------------------------------------------------

void Window::openVoiceDrop() {
    voiceDrop_ = true;
    studio_ = help_ = false;
    const auto list = app_.voices->voicesFor(voiceLang());
    const auto it = std::find(list.begin(), list.end(), app_.voices->current(voiceLang()));
    dropCursor_ = it == list.end() ? 0 : static_cast<int>(it - list.begin());
    dropFirst_ = 0;
}

void Window::voiceDropKey(const SDL_KeyboardEvent& e) {
    const SDL_Keycode k = e.keysym.sym;
    const auto list = app_.voices->voicesFor(voiceLang());
    const int n = static_cast<int>(list.size());
    if (k == SDLK_UP && n) dropCursor_ = (dropCursor_ + n - 1) % n;
    else if (k == SDLK_DOWN && n) dropCursor_ = (dropCursor_ + 1) % n;
    else if (k == SDLK_PAGEUP && n) dropCursor_ = std::max(0, dropCursor_ - 8);
    else if (k == SDLK_PAGEDOWN && n) dropCursor_ = std::min(n - 1, dropCursor_ + 8);
    else if ((k == SDLK_RETURN || k == SDLK_KP_ENTER || k == SDLK_SPACE) && n) {
        voiceDrop_ = false;
        chooseVoice(list[static_cast<size_t>(dropCursor_)]);
    } else if (k == SDLK_ESCAPE || k == SDLK_v) {
        voiceDrop_ = false;
    }
}

void Window::voiceDropClick(int x, int y) {
    const auto list = app_.voices->voicesFor(voiceLang());
    for (size_t i = 0; i < dropRows_.size(); ++i) {
        if (!inside(dropRows_[i], x, y)) continue;
        const size_t at = static_cast<size_t>(dropFirst_) + i;
        voiceDrop_ = false;
        if (at < list.size()) chooseVoice(list[at]);
        return;
    }
    if (!inside(dropBox_, x, y)) voiceDrop_ = false;  // a click outside folds it
}

void Window::drawVoiceDrop() {
    const brain::Lang l = voiceLang();
    const auto list = app_.voices->voicesFor(l);
    const brain::VoiceInfo* cur = app_.voices->current(l);
    const int n = static_cast<int>(list.size());
    const int rowH = 20;
    const int x = disp_.x + disp_.w + 2 * kPad - 6;
    const int y = kPad + 24;
    const int w = kPanelW + 4;
    const int rows = std::max(1, std::min(n, (windowH() - y - 60) / rowH));
    dropCursor_ = std::clamp(dropCursor_, 0, std::max(0, n - 1));
    dropFirst_ = scrollFirst(dropCursor_, dropFirst_, rows, n);
    dropBox_ = {x, y, w, 28 + std::max(1, std::min(n, rows)) * rowH + 24};
    fill(dropBox_, kPanelBg, 250);
    frame(dropBox_, kAccent);
    text(x + 8, y + 7, l == brain::Lang::Ru ? "CHOOSE A VOICE: RUSSIAN" : "CHOOSE A VOICE: ENGLISH", kAccent);
    dropRows_.clear();
    int ry = y + 28;
    if (n == 0) text(x + 8, ry + 3, "No voices: the toy babbles.", kDim);
    for (int i = dropFirst_; i < n && i < dropFirst_ + rows; ++i) {
        const brain::VoiceInfo& v = *list[static_cast<size_t>(i)];
        const SDL_Rect row{x + 2, ry, w - 4, rowH};
        dropRows_.push_back(row);
        if (i == dropCursor_) fill(row, kRowBg);
        text(x + 8, ry + 3, &v == cur ? ">" : " ", kGreen);
        std::string label = v.label() + (v.multilingual() ? "  RU+EN" : "");
        if (!v.gender.empty()) label += "  " + v.gender;
        utext(x + 22, ry + 1, label, &v == cur ? kGreen : kText, w - 30, 1);
        ry += rowH;
    }
    if (n > rows) {
        char more[48];
        std::snprintf(more, sizeof more, "%d-%d of %d", dropFirst_ + 1, std::min(n, dropFirst_ + rows), n);
        text(x + w - 8 - static_cast<int>(std::strlen(more)) * kGlyphW, y + 7, more, kDim);
    }
    text(x + 8, dropBox_.y + dropBox_.h - 20, "Up/Down  Enter choose + hear  Esc close", kDim);
}

// ---- Ctrl+V: voice studio ----------------------------------------------------

void Window::openStudio() {
    studio_ = true;
    voiceDrop_ = help_ = false;
    modelOpen_ = false;
    pitchDrag_ = false;
    studioFocus_ = kModelField;
    loadFavourites();
    syncTextInput();
}

void Window::loadFavourites() {
    if (favesLoaded_) return;
    std::string t;
    if (app_.favouritesStore && app_.favouritesStore->load(t)) faves_ = brain::parseFavourites(t);
    favesLoaded_ = true;
}

void Window::closeStudio() {
    studio_ = false;
    modelOpen_ = false;
    pitchDrag_ = false;
    syncTextInput();
}

void Window::syncTextInput() {
    if (typing_ || (studio_ && studioFocus_ == kNameField)) SDL_StartTextInput();
    else SDL_StopTextInput();
}

void Window::persistFavourites() {
    if (app_.favouritesStore) app_.favouritesStore->save(brain::serializeFavourites(faves_));
}

void Window::saveFavourite() {
    std::string name = faveName_;
    while (!name.empty() && name.back() == ' ') name.pop_back();
    while (!name.empty() && name.front() == ' ') name.erase(name.begin());
    if (name.empty()) name = "Favourite " + std::to_string(faves_.size() + 1);
    const brain::VoiceFavourite fav = app_.voices->favourite(name);
    auto it = std::find_if(faves_.begin(), faves_.end(), [&](const brain::VoiceFavourite& f) { return f.name == name; });
    if (it != faves_.end()) *it = fav;  // the same name again: updated
    else it = faves_.insert(faves_.end(), fav);
    favesCursor_ = static_cast<int>(it - faves_.begin());
    persistFavourites();
    faveName_.clear();
    say("saved favourite \"" + name + "\"");
}

void Window::applyFavourite(int i) {
    if (i < 0 || i >= static_cast<int>(faves_.size())) return;
    const brain::VoiceFavourite& f = faves_[static_cast<size_t>(i)];
    favesCursor_ = i;
    if (!app_.voices->apply(f)) {
        say("favourite \"" + f.name + "\": its voices are not on this PC (pitch set)");
        return;
    }
    const brain::VoiceInfo* v = app_.voices->current(voiceLang());
    char pt[16];
    std::snprintf(pt, sizeof pt, " %+d", f.pitch);
    say("favourite \"" + f.name + "\": " + (v ? v->id : std::string("babble")) + pt);
    previewVoice();
}

void Window::pitchFromMouse(int x, bool save) {
    if (pitchTrack_.w <= 0) return;
    const float t = std::clamp((x - pitchTrack_.x) / static_cast<float>(pitchTrack_.w), 0.0f, 1.0f);
    const int lo = brain::VoiceSettings::kMinPitch, hi = brain::VoiceSettings::kMaxPitch;
    app_.voices->setPitch(lo + static_cast<int>(std::lround(t * (hi - lo))), save);
}

void Window::studioKey(const SDL_KeyboardEvent& e) {
    const SDL_Keycode k = e.keysym.sym;
    const bool shift = (e.keysym.mod & KMOD_SHIFT) != 0;
    const bool enter = k == SDLK_RETURN || k == SDLK_KP_ENTER;
    if (k == SDLK_v && (e.keysym.mod & KMOD_CTRL)) {
        closeStudio();
        return;
    }
    if (k == SDLK_ESCAPE) {
        if (modelOpen_) modelOpen_ = false;
        else closeStudio();
        return;
    }
    if (k == SDLK_TAB) {
        modelOpen_ = false;
        studioFocus_ = (studioFocus_ + (shift ? kFieldCount - 1 : 1)) % kFieldCount;
        syncTextInput();
        return;
    }
    const brain::Lang l = voiceLang();
    switch (studioFocus_) {
        case kModelField: {
            const auto list = app_.voices->voicesFor(l);
            const int n = static_cast<int>(list.size());
            if (!n) return;
            if (!modelOpen_) {
                if (enter || k == SDLK_SPACE || k == SDLK_DOWN || k == SDLK_UP) {
                    const auto it = std::find(list.begin(), list.end(), app_.voices->current(l));
                    modelCursor_ = it == list.end() ? 0 : static_cast<int>(it - list.begin());
                    modelOpen_ = true;
                }
                return;
            }
            if (k == SDLK_UP) modelCursor_ = (modelCursor_ + n - 1) % n;
            else if (k == SDLK_DOWN) modelCursor_ = (modelCursor_ + 1) % n;
            else if (k == SDLK_PAGEUP) modelCursor_ = std::max(0, modelCursor_ - 8);
            else if (k == SDLK_PAGEDOWN) modelCursor_ = std::min(n - 1, modelCursor_ + 8);
            else if (enter || k == SDLK_SPACE) {
                modelOpen_ = false;
                chooseVoice(list[static_cast<size_t>(std::clamp(modelCursor_, 0, n - 1))]);
            }
            return;
        }
        case kPitchField: {
            int step = 0;
            if (k == SDLK_LEFT || k == SDLK_DOWN || k == SDLK_LEFTBRACKET) step = -1;
            if (k == SDLK_RIGHT || k == SDLK_UP || k == SDLK_RIGHTBRACKET) step = 1;
            if (k == SDLK_HOME) step = -100;
            if (k == SDLK_END) step = 100;
            if (k == SDLK_0) step = -app_.voices->pitch();
            if (step) pitchChanged(app_.voices->setPitch(app_.voices->pitch() + step), !e.repeat);
            else if (enter || k == SDLK_SPACE) pitchChanged(app_.voices->pitch(), true);  // hear it again
            return;
        }
        case kNameField:
            if (enter) saveFavourite();
            else if (k == SDLK_BACKSPACE) popUtf8(faveName_);
            return;
        case kSaveField:
            if (enter || k == SDLK_SPACE) saveFavourite();
            return;
        case kFavesField: {
            const int n = static_cast<int>(faves_.size());
            if (!n) return;
            if (k == SDLK_UP) favesCursor_ = (favesCursor_ + n - 1) % n;
            else if (k == SDLK_DOWN) favesCursor_ = (favesCursor_ + 1) % n;
            else if (enter || k == SDLK_SPACE) applyFavourite(favesCursor_);
            else if (k == SDLK_DELETE || k == SDLK_BACKSPACE) {
                const std::string gone = faves_[static_cast<size_t>(favesCursor_)].name;
                faves_.erase(faves_.begin() + favesCursor_);
                favesCursor_ = std::clamp(favesCursor_, 0, std::max(0, n - 2));
                persistFavourites();
                say("removed favourite \"" + gone + "\"");
            }
            return;
        }
        default: return;
    }
}

void Window::studioClick(int x, int y) {
    const brain::Lang l = voiceLang();
    if (modelOpen_) {
        const auto list = app_.voices->voicesFor(l);
        for (size_t i = 0; i < modelRows_.size(); ++i) {
            if (!inside(modelRows_[i], x, y)) continue;
            const size_t at = static_cast<size_t>(modelFirst_) + i;
            modelOpen_ = false;
            if (at < list.size()) chooseVoice(list[at]);
            return;
        }
        modelOpen_ = false;  // a click outside the list folds it
        if (!inside(modelBox_, x, y)) return;
        studioFocus_ = kModelField;
        syncTextInput();
        return;
    }
    if (inside(modelBox_, x, y)) {
        studioFocus_ = kModelField;
        const auto list = app_.voices->voicesFor(l);
        const auto it = std::find(list.begin(), list.end(), app_.voices->current(l));
        modelCursor_ = it == list.end() ? 0 : static_cast<int>(it - list.begin());
        modelOpen_ = !list.empty();
    } else if (inside({pitchTrack_.x - 8, pitchTrack_.y - 10, pitchTrack_.w + 16, pitchTrack_.h + 20}, x, y)) {
        studioFocus_ = kPitchField;
        pitchDrag_ = true;
        pitchFromMouse(x, false);
    } else if (inside(nameBox_, x, y)) {
        studioFocus_ = kNameField;
    } else if (inside(saveBtn_, x, y)) {
        studioFocus_ = kSaveField;
        saveFavourite();
    } else {
        for (size_t i = 0; i < faveRows_.size(); ++i) {
            if (!inside(faveRows_[i], x, y)) continue;
            studioFocus_ = kFavesField;
            applyFavourite(favesFirst_ + static_cast<int>(i));
            break;
        }
    }
    syncTextInput();
}

void Window::studioWheel(int dy) {
    if (modelOpen_) {
        const int n = static_cast<int>(app_.voices->voicesFor(voiceLang()).size());
        if (n) modelCursor_ = std::clamp(modelCursor_ - dy, 0, n - 1);
    } else if (studioFocus_ == kPitchField) {
        pitchChanged(app_.voices->setPitch(app_.voices->pitch() + (dy > 0 ? 1 : -1)), false);
    } else if (!faves_.empty()) {
        favesCursor_ = std::clamp(favesCursor_ - dy, 0, static_cast<int>(faves_.size()) - 1);
    }
}

void Window::drawStudio() {
    const brain::Lang l = voiceLang();
    const auto list = app_.voices->voicesFor(l);
    const brain::VoiceInfo* cur = app_.voices->current(l);
    const int W = windowW(), H = windowH();
    fill({0, 0, W, H}, {10, 11, 14}, 200);
    const SDL_Rect box{kPad, kPad, W - 2 * kPad, H - 2 * kPad};
    fill(box, kPanelBg, 252);
    frame(box, kAccent);
    const int lh = 18;
    const int colW = (box.w - 3 * kPad) / 2;
    const int lx = box.x + kPad, rx = lx + colW + kPad;
    int y = box.y + 12;
    text(lx, y, l == brain::Lang::Ru ? "VOICE STUDIO: RUSSIAN" : "VOICE STUDIO: ENGLISH", kAccent, 1);
    text(box.x + box.w - kPad - 21 * kGlyphW, y, "Ctrl+V or Esc: close", kDim);
    y += lh + 10;

    const auto focusFrame = [&](const SDL_Rect& r, int field) {
        if (studioFocus_ == field) {
            frame({r.x - 2, r.y - 2, r.w + 4, r.h + 4}, kAccent);
            frame({r.x - 3, r.y - 3, r.w + 6, r.h + 6}, kAccent);
        }
    };

    // Model drop-down (unfolded at the end, over everything else).
    text(lx, y, "Model", kDim);
    y += lh;
    modelBox_ = {lx, y, colW, 24};
    fill(modelBox_, kFieldBg);
    frame(modelBox_, {70, 76, 88});
    utext(lx + 6, y + 3, cur ? cur->label() : std::string("babble (no voice)"), kText, colW - 30, 1);
    text(lx + colW - 16, y + 6, modelOpen_ ? "^" : "v", kAccent);
    focusFrame(modelBox_, kModelField);
    y += 24 + 12;

    // Details of the model: the highlighted one while the list is open.
    const brain::VoiceInfo* shown = cur;
    if (modelOpen_ && !list.empty()) shown = list[static_cast<size_t>(std::clamp(modelCursor_, 0, static_cast<int>(list.size()) - 1))];
    text(lx, y, modelOpen_ ? "DETAILS (highlighted)" : "DETAILS", kAccent);
    y += lh + 2;
    const auto field = [&](const char* k, const std::string& v, int lines) {
        text(lx, y, k, kDim);
        y += std::max(lh, utext(lx + 76, y - 2, v.empty() ? "-" : v, kText, colW - 76, lines)) + 2;
    };
    if (!shown) {
        text(lx, y, "No voice for this language: the toy babbles.", kDim);
        y += lh;
    } else {
        field("Name", shown->name, 1);
        field("Id", shown->id, 1);
        field("Engine", shown->engine, 1);
        field("Gender", shown->gender, 1);
        field("Speaks", shown->multilingual() ? "Russian and English" : shown->ru ? "Russian" : "English", 1);
        field("Model", shown->model, 4);
        field("Licence", shown->licence, 4);
        field("Status", shown == cur ? "speaking now" : "Enter to choose and hear", 1);
    }
    y += 8;

    // Pitch slider.
    const int lo = brain::VoiceSettings::kMinPitch, hi = brain::VoiceSettings::kMaxPitch;
    const int pitch = app_.voices->pitch();
    char pt[64];
    std::snprintf(pt, sizeof pt, "Pitch  %+d semitones%s", pitch,
                  pitch == brain::VoiceSettings::kDefaultPitch ? " (default)" : pitch == 0 ? " (as recorded)" : "");
    text(lx, y, pt, studioFocus_ == kPitchField ? kText : kDim);
    y += lh + 8;
    pitchTrack_ = {lx + 8, y + 6, colW - 16, 6};
    fill(pitchTrack_, {60, 64, 74});
    const auto px = [&](int v) { return pitchTrack_.x + pitchTrack_.w * (v - lo) / (hi - lo); };
    fill({pitchTrack_.x, pitchTrack_.y, px(pitch) - pitchTrack_.x, pitchTrack_.h}, kAccent);
    for (int v = lo; v <= hi; ++v)
        fill({px(v), pitchTrack_.y + 9, 1, v == 0 || v == brain::VoiceSettings::kDefaultPitch ? 7 : 4}, kDim);
    const SDL_Rect knob{px(pitch) - 5, pitchTrack_.y - 7, 11, 20};
    fill(knob, pitchDrag_ ? kYellow : kText);
    focusFrame({pitchTrack_.x - 6, pitchTrack_.y - 8, pitchTrack_.w + 12, 22}, kPitchField);
    y += 30;
    char ends[16];
    std::snprintf(ends, sizeof ends, "%+d", lo);
    text(pitchTrack_.x - 4, y, ends, kDim);
    std::snprintf(ends, sizeof ends, "%+d", hi);
    text(pitchTrack_.x + pitchTrack_.w - 16, y, ends, kDim);
    text(px(0) - 3, y, "0", kDim);
    y += lh + 12;

    // Name + save.
    text(lx, y, "Save as favourite", kDim);
    y += lh;
    nameBox_ = {lx, y, colW - 96, 24};
    fill(nameBox_, studioFocus_ == kNameField ? Color{60, 66, 80} : kFieldBg);
    frame(nameBox_, {70, 76, 88});
    if (faveName_.empty() && studioFocus_ != kNameField) {
        text(lx + 6, y + 6, "name this setup", kDim);
    } else {
        const bool caret = studioFocus_ == kNameField && (sim_.clock.nowMs() / 500) % 2 == 0;
        utext(lx + 6, y + 3, faveName_ + (caret ? "|" : " "), kText, nameBox_.w - 12, 1);
    }
    focusFrame(nameBox_, kNameField);
    saveBtn_ = {lx + colW - 84, y, 84, 24};
    fill(saveBtn_, studioFocus_ == kSaveField ? Color{40, 120, 128} : Color{36, 90, 96});
    text(saveBtn_.x + (84 - 4 * kGlyphW) / 2, y + 6, "Save", kText);
    focusFrame(saveBtn_, kSaveField);

    // Favourites, on the right.
    int fy = box.y + 12 + lh + 10;
    char head[48];
    std::snprintf(head, sizeof head, "FAVOURITES (%zu)", faves_.size());
    text(rx, fy, head, kAccent);
    fy += lh + 4;
    const int rowH = 2 * lh + 4;
    favesBox_ = {rx, fy, colW, box.y + box.h - 60 - fy};
    fill(favesBox_, {28, 31, 37});
    focusFrame(favesBox_, kFavesField);
    faveRows_.clear();
    const int n = static_cast<int>(faves_.size());
    const int rows = std::max(1, favesBox_.h / rowH);
    favesCursor_ = std::clamp(favesCursor_, 0, std::max(0, n - 1));
    favesFirst_ = scrollFirst(favesCursor_, favesFirst_, rows, n);
    if (n == 0) {
        utext(rx + 8, fy + 6, "Nothing saved yet. Pick a model and a pitch, name them on the left and press Save.",
              kDim, colW - 16, 3);
    }
    const brain::VoiceFavourite now = app_.voices->favourite("");
    const auto labelOf = [&](const std::string& id) {
        if (id.empty()) return std::string("-");
        const brain::VoiceInfo* v = app_.voices->find(id);
        return v ? v->label() : id + " (not on this PC)";
    };
    for (int i = favesFirst_; i < n && i < favesFirst_ + rows; ++i) {
        const brain::VoiceFavourite& f = faves_[static_cast<size_t>(i)];
        const SDL_Rect row{rx + 2, fy + (i - favesFirst_) * rowH + 2, colW - 4, rowH - 2};
        faveRows_.push_back(row);
        if (i == favesCursor_ && studioFocus_ == kFavesField) fill(row, kRowBg);
        const bool active = f.ru == now.ru && f.en == now.en && f.pitch == now.pitch;
        char p2[16];
        std::snprintf(p2, sizeof p2, "  %+d", f.pitch);
        text(row.x + 6, row.y + 3, active ? ">" : " ", kGreen);
        utext(row.x + 20, row.y + 1, f.name + p2, active ? kGreen : kYellow, row.w - 26, 1);
        const std::string voices = f.ru == f.en ? labelOf(f.ru) : "RU " + labelOf(f.ru) + "  EN " + labelOf(f.en);
        utext(row.x + 20, row.y + lh + 1, voices, kDim, row.w - 26, 1);
    }
    if (n > rows) {
        char more[48];
        std::snprintf(more, sizeof more, "%d-%d of %d", favesFirst_ + 1, std::min(n, favesFirst_ + rows), n);
        text(rx + colW - static_cast<int>(std::strlen(more)) * kGlyphW, box.y + 12 + lh + 10, more, kDim);
    }
    text(rx, favesBox_.y + favesBox_.h + 8, "Click or Enter: use it   Del: remove", kDim);

    // Keys.
    text(lx, box.y + box.h - 26,
         "Tab next field   Up/Down/Enter lists   Left/Right pitch   type a name, Enter saves", kDim);

    // The unfolded model list goes on top.
    modelRows_.clear();
    if (modelOpen_ && !list.empty()) {
        const int rh = 20;
        const int top = modelBox_.y + modelBox_.h + 2;
        const int ln = static_cast<int>(list.size());
        const int rows2 = std::max(1, std::min(ln, (box.y + box.h - 40 - top) / rh));
        modelCursor_ = std::clamp(modelCursor_, 0, ln - 1);
        modelFirst_ = scrollFirst(modelCursor_, modelFirst_, rows2, ln);
        const SDL_Rect drop{modelBox_.x, top, modelBox_.w, rows2 * rh + 4};
        fill(drop, kPanelBg, 255);
        frame(drop, kAccent);
        for (int i = modelFirst_; i < ln && i < modelFirst_ + rows2; ++i) {
            const brain::VoiceInfo& v = *list[static_cast<size_t>(i)];
            const SDL_Rect row{drop.x + 2, top + 2 + (i - modelFirst_) * rh, drop.w - 4, rh};
            modelRows_.push_back(row);
            if (i == modelCursor_) fill(row, kRowBg);
            text(row.x + 4, row.y + 3, &v == cur ? ">" : " ", kGreen);
            utext(row.x + 18, row.y + 1, v.label() + (v.multilingual() ? "  RU+EN" : ""), &v == cur ? kGreen : kText,
                  row.w - 24, 1);
        }
    }
}

// ---- ? / F1: all keys ----------------------------------------------------------

void Window::drawHelp() {
    struct Key {
        const char* key;
        const char* what;
    };
    struct Group {
        const char* title;
        std::vector<Key> keys;
    };
    std::vector<Group> groups;
    for (const auto& a : simActions()) {
        if (groups.empty() || std::strcmp(groups.back().title, a.group) != 0) groups.push_back({a.group, {}});
        groups.back().keys.push_back({*a.keys ? a.keys : "(menu)", a.label});
    }
    const int W = windowW(), H = windowH();
    fill({0, 0, W, H}, {10, 11, 14}, 200);
    const SDL_Rect box{kPad, kPad, W - 2 * kPad, H - 2 * kPad};
    fill(box, kPanelBg, 252);
    frame(box, kAccent);
    const int lh = 17;
    const int colW = (box.w - 3 * kPad) / 2;
    text(box.x + kPad, box.y + 12, "KEYBOARD SHORTCUTS", kAccent);
    text(box.x + box.w - kPad - 28 * kGlyphW, box.y + 12, "? / F1 / Esc / click: close", kDim);
    // Two columns, filled top to bottom.
    int col = 0;
    int y = box.y + 44;
    const int top = y;
    for (const auto& g : groups) {
        const int need = (static_cast<int>(g.keys.size()) + 1) * lh + 10;
        if (col == 0 && y + need > box.y + box.h - 16) {
            col = 1;
            y = top;
        }
        const int x = box.x + kPad + col * (colW + kPad);
        text(x, y, g.title, kYellow);
        y += lh + 2;
        for (const auto& k : g.keys) {
            text(x + 8, y, k.key, kText);
            utext(x + 8 + 20 * kGlyphW, y - 2, k.what, kDim, colW - 8 - 20 * kGlyphW, 1);
            y += lh;
        }
        y += 10;
    }
}

// ---- The Menu button -----------------------------------------------------------

void Window::drawMenuButton(int panelX) {
    menuButton_ = {panelX + kPanelW - 76, kPad - 4, 72, 20};
    fill(menuButton_, menu_ ? kRowBg : kFieldBg);
    frame(menuButton_, menu_ ? kAccent : kDim);
    // Three bars, then the word (the font has no ☰).
    for (int i = 0; i < 3; ++i) fill({menuButton_.x + 8, menuButton_.y + 5 + 4 * i, 12, 2}, kText);
    text(menuButton_.x + 26, menuButton_.y + 4, "Menu", kText);
}

std::vector<int> Window::menuItems() const {
    std::vector<int> v;
    const auto& t = simActions();
    for (size_t i = 0; i < t.size(); ++i)
        if (t[i].inMenu) v.push_back(static_cast<int>(i));
    return v;
}

std::string Window::menuState(const ActionInfo& a) const {
    using A = ActionId;
    auto box = [](bool on) { return std::string(on ? "[x]" : "[ ]"); };
    switch (a.id) {
        case A::Mute: return box(sim_.muteSwitch);
        case A::Shutter: return box(sim_.shutterSwitch);
        case A::Lively: return box(app_.core.character().config().lively);
        case A::Charger: return box(sim_.power.state().charging);
        case A::RoundScreen: return box(sim_.eyes.info().shape == hal::DisplayShape::Round);
        case A::AutoRotate: return box(autoRotate_);
        case A::Drawing: return furWanted_ && !furTrouble_.empty() ? "not here" : box(furWanted_);
        case A::Quality: return qualityId_ ? "high" : "fast";
        case A::LaptopSpeaker: return box(app_.device && app_.device->laptopSpeakerWanted());
        case A::Llm: return app_.llm ? box(llmOn_) : "no keys";
        case A::OpenTalk: return app_.canOpenTalk ? box(app_.openTalk) : "no recognizer";
        case A::Band:
            return app_.scenario ? std::string(brain::toString(app_.scenario->band())) +
                                       (app_.scenario->profile().bandOverride.empty() ? " auto" : "")
                                 : "";
        case A::Face: return core::toString(app_.core.status().face);
        case A::Zoom: return zoomLabel();
        case A::CloudSync: {
            if (!app_.cloudMarks) return "off";
            const size_t n = app_.cloudMarks->pending();
            return n ? std::to_string(n) + " waiting" : "none waiting";
        }
        default: return "";
    }
}

void Window::drawMenu() {
    const auto items = menuItems();
    const auto& t = simActions();
    const auto ctx = actionContext();
    const int n = static_cast<int>(items.size());
    const int rowH = 18;
    const int w = kPanelW - 20;
    const int x = menuButton_.x + menuButton_.w - w;
    const int y = menuButton_.y + menuButton_.h + 4;
    // Group headers take a row too: count what fits.
    const int maxH = windowH() - y - kPad;
    menuCursor_ = std::clamp(menuCursor_, 0, std::max(0, n - 1));
    int rows = std::max(4, (maxH - 30) / rowH - 7);  // room for up to 7 headers
    rows = std::min(rows, n);
    menuFirst_ = scrollFirst(menuCursor_, menuFirst_, rows, n);
    // Height: rows plus the headers among them.
    int headers = 0;
    for (int i = menuFirst_; i < menuFirst_ + rows; ++i) {
        const char* g = t[static_cast<size_t>(items[static_cast<size_t>(i)])].group;
        if (i == menuFirst_ || std::strcmp(g, t[static_cast<size_t>(items[static_cast<size_t>(i - 1)])].group) != 0) ++headers;
    }
    menuBox_ = {x, y, w, 8 + (rows + headers) * rowH + 24};
    fill(menuBox_, kPanelBg, 252);
    frame(menuBox_, kAccent);
    menuRows_.clear();
    int ry = y + 6;
    for (int i = menuFirst_; i < menuFirst_ + rows; ++i) {
        const ActionInfo& a = t[static_cast<size_t>(items[static_cast<size_t>(i)])];
        if (i == menuFirst_ || std::strcmp(a.group, t[static_cast<size_t>(items[static_cast<size_t>(i - 1)])].group) != 0) {
            text(x + 8, ry + 3, a.group, kYellow);
            ry += rowH;
        }
        const SDL_Rect row{x + 2, ry, w - 4, rowH};
        menuRows_.push_back({row, i});
        const bool ok = available(a, ctx);
        if (i == menuCursor_) fill(row, kRowBg);
        const std::string state = menuState(a);
        const int keysW = static_cast<int>(std::strlen(a.keys)) * kGlyphW;
        const int stateW = static_cast<int>(state.size()) * kGlyphW;
        utext(x + 14, ry + 1, a.label, ok ? kText : kDim, w - 40 - keysW - stateW, 1);
        if (!state.empty()) text(x + w - 16 - keysW - stateW, ry + 3, state, ok ? kGreen : kDim);
        text(x + w - 8 - keysW, ry + 3, a.keys, kDim);
        ry += rowH;
    }
    text(x + 8, menuBox_.y + menuBox_.h - 18, "click or Enter: run   Esc: close", kDim);
}

void Window::runMenuRow(int i) {
    const auto items = menuItems();
    if (i < 0 || i >= static_cast<int>(items.size())) return;
    const ActionInfo& a = simActions()[static_cast<size_t>(items[static_cast<size_t>(i)])];
    if (!available(a, actionContext())) return;
    // Pages and one-off actions close the menu; settings keep it open.
    if (a.kind == ActionKind::View || a.kind == ActionKind::Do) menu_ = false;
    runAction(a.id, a.id == ActionId::Preset ? 0 : 1);
}

void Window::menuClick(int x, int y) {
    for (const auto& [r, i] : menuRows_)
        if (inside(r, x, y)) {
            menuCursor_ = i;
            runMenuRow(i);
            return;
        }
    if (!inside(menuBox_, x, y)) menu_ = false;  // a click elsewhere closes it
}

void Window::menuKey(const SDL_KeyboardEvent& k) {
    const int n = static_cast<int>(menuItems().size());
    switch (k.keysym.sym) {
        case SDLK_UP: if (n) menuCursor_ = (menuCursor_ + n - 1) % n; break;
        case SDLK_DOWN: if (n) menuCursor_ = (menuCursor_ + 1) % n; break;
        case SDLK_RETURN:
        case SDLK_KP_ENTER: runMenuRow(menuCursor_); break;
        case SDLK_ESCAPE: menu_ = false; break;
        default: break;
    }
}

void Window::menuWheel(int dy) {
    const int n = static_cast<int>(menuItems().size());
    if (n) menuCursor_ = std::clamp(menuCursor_ - dy, 0, n - 1);
}

// ---- L: the conversation log ---------------------------------------------------

void Window::openLog(bool open) {
    logView_ = open && app_.conversation && app_.link;
    if (!logView_) return;
    memoryView_ = voiceView_ = notesView_ = markView_ = false;
    logScroll_ = 0;
    logSel_ = app_.conversation->newestToy();
}

void Window::logMove(int dir) {
    logSel_ = app_.conversation->nextToy(logSel_, dir);
    logFollow_ = true;
}

void Window::markLogLine() {
    // By id: a line that left the history is refused, never swapped for another.
    if (!logSel_ || app_.conversation->indexOf(logSel_) < 0 || !app_.link->said(logSel_)) {
        say("that line is too old to mark");
        return;
    }
    markId_ = logSel_;
    markFromLog_ = true;
    markReason_ = -1;
    markView_ = true;
    logView_ = false;
}

bool Window::logKey(const SDL_KeyboardEvent& k) {
    switch (k.keysym.sym) {
        case SDLK_UP: logMove(-1); break;
        case SDLK_DOWN: logMove(1); break;
        case SDLK_PAGEUP: logScroll_ += 5; break;
        case SDLK_PAGEDOWN: logScroll_ = std::max(0, logScroll_ - 5); break;
        case SDLK_RETURN:
        case SDLK_KP_ENTER: markLogLine(); break;
        case SDLK_ESCAPE:
        case SDLK_l: logView_ = false; break;
        default: return false;
    }
    return true;
}

bool Window::logClick(int x, int y) {
    for (const auto& [r, id] : logRows_)
        if (inside(r, x, y)) {
            if (id == logSel_) markLogLine();  // a second click marks it
            else logSel_ = id;
            return true;
        }
    return false;
}

void Window::drawLog(int x, int y) {
    const int lh = core::lineHeight(core::FontSize::Small);
    const int bottom = disp_.y + std::max(disp_.h, kMinH - 2 * kPad) - 40;
    text(x, y, "CONVERSATION", kAccent);
    y += 24;
    logRows_.clear();
    const auto& lines = app_.conversation->lines();
    if (lines.empty()) {
        text(x, y, "Nothing said yet: talk to the toy.", kDim);
    } else {
        // Lay out from the newest up; logScroll_ hides that many lines at the bottom.
        struct Row { int line, h; };
        const int textW = kPanelW - 8 - 46;
        const int n = static_cast<int>(lines.size());
        const int room = bottom - y;
        auto heightOf = [&](int i) {
            const ConvLine& l = lines[static_cast<size_t>(i)];
            const int textLines = std::min(4, static_cast<int>(core::wrapText(core::FontSize::Small, l.text, textW).size()));
            return textLines * lh + (l.toy ? lh : 0) + 6;
        };
        // The oldest line that fits when sc lines are hidden at the bottom.
        auto firstShown = [&](int sc) {
            int used = 0, i = n - 1 - sc;
            for (; i >= 0; --i) {
                if (used + heightOf(i) > room) break;
                used += heightOf(i);
            }
            return i + 1;
        };
        logScroll_ = std::clamp(logScroll_, 0, std::max(0, n - 1));
        const int sel = app_.conversation->indexOf(logSel_);
        if (logFollow_ && sel >= 0) {
            // Only when the selection moved: bring it into view, then let the wheel be.
            if (sel > n - 1 - logScroll_) logScroll_ = n - 1 - sel;
            while (logScroll_ < n - 1 && firstShown(logScroll_) > sel) ++logScroll_;
        }
        logFollow_ = false;
        std::vector<Row> rows;
        int used = 0;
        for (int i = n - 1 - logScroll_; i >= 0; --i) {
            const int h = heightOf(i);
            if (used + h > room) break;
            used += h;
            rows.push_back({i, h});
        }
        int ry = y + room - used;
        for (auto it = rows.rbegin(); it != rows.rend(); ++it) {
            const ConvLine& l = lines[static_cast<size_t>(it->line)];
            const SDL_Rect r{x - 4, ry - 2, kPanelW - 4, it->h - 2};
            if (l.toy) {
                logRows_.push_back({r, l.saidId});
                if (l.saidId == logSel_) fill(r, kRowBg);
            }
            text(x, ry + 2, l.toy ? "toy" : "child", l.toy ? kAccent : kYellow);
            const int used2 = utext(x + 46, ry, l.text, l.toy ? kText : kDim, textW, 4);
            if (l.toy) {
                std::string meta = l.source;
                if (l.mark) meta = std::string("v ") + brain::describe(*l.mark) + "   " + meta;
                utext(x + 46, ry + used2, meta, l.mark ? kGreen : kDim, textW, 1);
            }
            ry += it->h;
        }
    }
    text(x, bottom + 8, "Up/Down line  Enter or click: mark", kDim);
    text(x, bottom + 24, "PgUp/PgDn scroll  Esc or L close", kDim);
}

void Window::drawQuitAsk() {
    const int W = windowW(), H = windowH();
    fill({0, 0, W, H}, {10, 11, 14}, 170);
    const SDL_Rect box{W / 2 - 170, H / 2 - 40, 340, 80};
    fill(box, kPanelBg, 252);
    frame(box, kAccent);
    text(box.x + 20, box.y + 20, "Quit the simulator?", kText);
    text(box.x + 20, box.y + 48, "Enter or Y: quit    Esc or N: stay", kDim);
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

companion3d::State Window::companionState() const {
    const auto& st = app_.core.status();
    companion3d::State state;
    state.character=companionId_; state.action=companionAction_; state.material=materialId_; state.quality=qualityId_;
    state.time=static_cast<float>(sim_.clock.nowMs()-(companionAction_||preview_?companionActionStart_:0))*.001f;
    state.rotation=companionAngle_+(autoRotate_?state.time*.35f:0.f);
    state.mouth=st.mouthOpen; state.mood=st.faceMoodLevel; state.emotion=static_cast<int>(st.faceMood);
    state.bit=static_cast<int>(st.bit);state.bitPhase=st.bitPhase;state.awaiting=st.awaitingAnswer;
    state.hearing=st.hearLevel;state.beat=st.songBeat;
    const float touched=static_cast<float>(sim_.clock.nowMs()-earTouchedAt_)*.001f;
    if(earTouched_&&touched<1.2f){state.touch=earTouched_;state.touchAge=touched;}
    state.listening=st.mode==core::Mode::Listening;state.thinking=st.mode==core::Mode::Thinking;
    state.speaking=st.mode==core::Mode::Speaking;state.resting=st.mode==core::Mode::Resting;
    state.petted=petted_;
    companion3d::showAs(state,preview_,state.time);
    return state;
}

const std::vector<uint8_t>* Window::drawFur(const companion3d::State& state, int size) {
    if (companionId_ != 0 || !furWanted_ || !furTrouble_.empty() || !companion3d::coatOf(materialId_)) {
        petted_ = 0;
        return nullptr;
    }
    if (!fur_ && !(fur_ = FurRenderer::create(furTrouble_))) {
        std::fprintf(stderr, "toy-sim: soft fur is off (%s); the processor draws Trumbo\n", furTrouble_.c_str());
        return nullptr;
    }
    const uint64_t now = sim_.clock.nowMs();
    const float dt = furAt_ ? std::min(.1f, static_cast<float>(now - furAt_) * .001f) : .033f;
    if (furAt_ && now > furAt_ && now - furAt_ < 2000) furFps_ += (1000.f / static_cast<float>(now - furAt_) - furFps_) * (furFps_ > 0 ? .08f : 1.f);
    furAt_ = now;
    const bool hand = strokedAt_ && now - strokedAt_ < 900;
    petted_ += ((hand ? 1.f : 0.f) - petted_) * (1 - std::exp(-dt * (hand ? 4.f : 1.5f)));

    const uint64_t start = SDL_GetPerformanceCounter();
    furRig_.pose(state);
    furHand_.relax(dt);
    const auto* pixels = fur_->draw(furRig_, furHand_, state, {size, (qualityId_ ? 2.f : 1.5f) * furPace_.pixels(), furPace_.layers()}, dt);
    const float ms = static_cast<float>(SDL_GetPerformanceCounter() - start) * 1000.f / static_cast<float>(SDL_GetPerformanceFrequency());
    if (!pixels) furTrouble_ = "drawing failed";
    else if (furPace_.drawn(ms)) furTrouble_ = "the graphics chip is too slow";
    if (!furTrouble_.empty()) {
        std::fprintf(stderr, "toy-sim: soft fur is off (%s, %s)\n", furTrouble_.c_str(), fur_->chip().c_str());
        fur_.reset();
        petted_ = 0;
        return nullptr;
    }
    return pixels;
}

std::optional<companion3d::CoatHit> Window::furUnder(int x, int y) {
    const SDL_Rect r = companionRect();
    return furHand_.pick(furRig_, static_cast<float>(x - r.x) / r.w, static_cast<float>(y - r.y) / r.h, {companionState().rotation});
}

void Window::handDown(int x, int y) {
    const SDL_Point at{x, y};
    if (companionId_ < 0 || !SDL_PointInRect(&at, &disp_)) return;
    handAt_ = furShown() ? furUnder(x, y) : std::nullopt;
    handStrokes_ = handAt_.has_value();
    handTurns_ = !handStrokes_;
    handX_ = x;
}

void Window::handMove(int x, int y) {
    if (handTurns_) {
        companionAngle_ = std::remainder(companionAngle_ + static_cast<float>(x - handX_) * 4.9f / static_cast<float>(companionRect().w), 6.2831853f);
        handX_ = x;
    } else if (furShown()) {
        const auto hit = furUnder(x, y);
        if (!hit) return;
        if (handAt_ && !furHand_.stroke(furRig_, handAt_->at, hit->at)) return;
        if (handAt_) strokedAt_ = sim_.clock.nowMs();
        handAt_ = hit;
    }
}

void Window::render() {
    // High-DPI screens (Retina, Windows scaling): the drawable has more pixels
    // than the window has points. Draw in points, as the layout and the mouse
    // use them, so the window is filled and text keeps its size.
    int winW = 0, winH = 0, outW = 0, outH = 0;
    SDL_GetWindowSize(win_, &winW, &winH);
    if (winW > 0 && winH > 0 && SDL_GetRendererOutputSize(ren_, &outW, &outH) == 0)
        SDL_RenderSetScale(ren_, static_cast<float>(outW) / winW, static_cast<float>(outH) / winH);
    SDL_SetRenderDrawColor(ren_, 24, 26, 30, 255);
    SDL_RenderClear(ren_);

    if(companionId_>=0){
        const companion3d::State state=companionState();
        const SDL_Rect dst=companionRect();
        // As many pixels as the screen shows; the processor keeps to its two sizes.
        int size=std::clamp(winW>0?dst.w*outW/winW:dst.w,120,1200);
        const std::vector<uint8_t>* pixels=drawFur(state,size);
        furShown_=pixels!=nullptr;
        if(!pixels){
            companion_.build(state);
            size=qualityId_?480:360;
            companionRaster_.draw(companion_,size);
            pixels=&companionRaster_.pixels;
        }
        if(!companionTex_||companionSize_!=size){
            if(companionTex_)SDL_DestroyTexture(companionTex_);
            companionTex_=SDL_CreateTexture(ren_,SDL_PIXELFORMAT_RGBA32,SDL_TEXTUREACCESS_STREAMING,size,size);
            companionSize_=size;
        }
        if(companionTex_){
            SDL_UpdateTexture(companionTex_,nullptr,pixels->data(),size*4);
            SDL_RenderCopy(ren_,companionTex_,nullptr,&dst);
        }
        text(disp_.x,disp_.y-42,std::string(companion3d::characterName(companionId_))+" / "+companion3d::materialName(materialId_),kAccent);
        if(companionId_==0&&companion3d::coatOf(materialId_)&&furWanted_)
            text(disp_.x,disp_.y-24,furShown_?"graphics chip, "+std::to_string(static_cast<int>(std::lround(furFps_)))+" FPS":"processor: "+furTrouble_.substr(0,static_cast<size_t>(std::max(0,disp_.w/kGlyphW-11))),kDim);
    } else {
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
    }
    text(disp_.x,disp_.y+disp_.h+8,"F8 character  F9 material  F10 quality",kText);
    text(disp_.x,disp_.y+disp_.h+26,"F11 rotate  F12 movement  , . turn  G original",kDim);
    if(furShown())text(disp_.x,disp_.y+disp_.h+44,"right button: stroke his fur, beside him: turn",kDim);
    drawPanel(disp_.x + disp_.w + 2 * kPad, kPad);
    if (voiceDrop_ && app_.voices) drawVoiceDrop();
    if (studio_ && app_.voices) drawStudio();
    if (menu_) drawMenu();
    if (help_) drawHelp();
    if (quitAsk_) drawQuitAsk();
    SDL_RenderPresent(ren_);
}

// ---- The page (docs/protocols/sim-ui-v1.md) ------------------------------------

void Window::pageTick(uint64_t now) {
    for (const auto& m : server_->take()) {
        if (m.joined) {
            pageFace_ = 0;  // a new page has no picture yet
            server_->send("{\"t\":\"hello\"}", m.client);
            if (app_.pageLog)
                for (const auto& l : app_.pageLog->lines())
                    if (l.n <= pageLine_) server_->send(pageLineJson(l), m.client);
            if (!pageInfo_.empty()) server_->send(pageInfo_, m.client);
            if (!pageLive_.empty()) server_->send(pageLive_, m.client);
            continue;
        }
        brain::json::Value v;
        if (brain::json::parse(m.text, v) && v.isObject()) pageCommand(v);
    }
    if (app_.pageLog)
        for (const auto& l : app_.pageLog->lines())
            if (l.n > pageLine_) {
                pageLine_ = l.n;
                server_->send(pageLineJson(l));
            }
    if (app_.models)
        for (const auto& r : app_.models->takeTested())
            // Through toU32: a page drops its connection at broken UTF-8.
            server_->send("{\"t\":\"llm-tested\",\"request\":" + std::to_string(r.request) + ",\"status\":" + std::to_string(r.answer.status) +
                          ",\"text\":" + brain::json::quote(brain::toUtf8(brain::toU32(r.answer.status ? r.answer.body.substr(0, 1 << 20) : r.answer.error))) + "}");
    if (app_.scenarios)
        for (const auto& e : app_.scenarios->take()) server_->send(e);
    if (now - pageLiveAt_ >= 80) {
        pageLiveAt_ = now;
        std::string live = pageLive(app_);
        if (live != pageLive_) server_->send(pageLive_ = std::move(live));
    }
    if (!pageInfoAt_ || now - pageInfoAt_ >= 500) {
        pageInfoAt_ = now;
        loadFavourites();
        std::vector<std::string> names;
        for (const auto& f : faves_) names.push_back(f.name);
        std::string info = pageInfo(app_, pageLooks(), names);
        if (info != pageInfo_) server_->send(pageInfo_ = std::move(info));
    }
    if (noticeUntil_ != pageNotice_ && !notice_.empty()) {
        pageNotice_ = noticeUntil_;
        server_->send("{\"t\":\"notice\",\"text\":" + brain::json::quote(notice_) + "}");
    }
    // The drawn face changes only when the core draws it: not sent twice.
    if (companionId_ >= 0) pageFace_ = 0;
    const bool sameFace = pageFace_ && pageFace_ == sim_.eyes.frames() && pageFaceLight_ == sim_.eyes.brightness();
    if (now - pagePictureAt_ >= 30 && !sameFace && server_->pictureWanted()) {
        pagePictureAt_ = now;
        pagePicture();
        if (app_.perf) app_.perf->picture();
    }
    // The window was closed: so is the simulator. A reload comes back sooner.
    if (server_->clients()) pageSeen_ = now;
    else if (pageSeen_ && now - pageSeen_ > 5000) running_ = false;
}

void Window::pagePicture() {
    if (companionId_ >= 0) {
        const companion3d::State state = companionState();
        int size = std::clamp(pageSize_, 480, 1200);
        const std::vector<uint8_t>* pixels = drawFur(state, size);
        furShown_ = pixels != nullptr;
        if (!pixels) {
            companion_.build(state);
            size = 480;
            companionRaster_.draw(companion_, size);
            pixels = &companionRaster_.pixels;
        }
        server_->sendPicture(size, size, false, pixels->data());
        return;
    }
    const int w = sim_.eyes.frameWidth(), h = sim_.eyes.frameHeight();
    if (!w || !h) return;
    const auto& frame = sim_.eyes.frame();  // RGB565
    const unsigned light = sim_.eyes.brightness();
    facePixels_.resize(static_cast<size_t>(w) * static_cast<size_t>(h) * 4);
    for (size_t i = 0; i < frame.size() && i * 4 + 3 < facePixels_.size(); ++i) {
        const unsigned c = frame[i], r = c >> 11, g = c >> 5 & 63, b = c & 31;
        facePixels_[i * 4] = static_cast<uint8_t>((r << 3 | r >> 2) * light / 100);
        facePixels_[i * 4 + 1] = static_cast<uint8_t>((g << 2 | g >> 4) * light / 100);
        facePixels_[i * 4 + 2] = static_cast<uint8_t>((b << 3 | b >> 2) * light / 100);
        facePixels_[i * 4 + 3] = 255;
    }
    pageFace_ = sim_.eyes.frames();
    pageFaceLight_ = sim_.eyes.brightness();
    server_->sendPicture(w, h, sim_.eyes.info().shape == hal::DisplayShape::Round, facePixels_.data());
}

PageLooks Window::pageLooks() const {
    PageLooks k;
    k.character = companionId_;
    k.material = materialId_;
    k.quality = qualityId_;
    k.movement = companionAction_;
    k.preview = preview_;
    k.graphicsChip = furWanted_;
    k.autoRotate = autoRotate_;
    k.rotation = static_cast<int>(std::lround(std::remainder(companionAngle_, 2 * kPi) * 180 / kPi));
    if (furShown()) k.drawnBy = "Graphics chip, " + std::to_string(std::lround(furFps_)) + " pictures a second";
    else k.drawnBy = companionId_ == 0 && furWanted_ && !furTrouble_.empty() ? "Processor (" + furTrouble_ + ")" : "Processor";
    k.micLabel = micLabel_;
    return k;
}

void Window::pageCommand(const brain::json::Value& m) {
    using A = ActionId;
    const std::string t = m.getString("t");
    pageInfoAt_ = 0;  // show what it changed at once
    const auto at = [&m](const char* k) { return static_cast<int>(std::lround(std::clamp(m[k].num(), -1.0, 2.0) * 1000)); };
    if (t == "talk") {
        if (!releaseAt_) apply(m["on"].boolean() ? "squeeze_down" : "squeeze_up");
    } else if (t == "stop") {
        apply("stop");
    } else if (t == "mute") {
        app_.muteAgain = false;
        apply(m["on"].boolean() ? "mute_on" : "mute_off");
    } else if (t == "say") {
        sayAsChild(m.getString("text"));
    } else if (t == "restart") {
        runAction(A::StartOver);
    } else if (t == "quit") {
        running_ = false;  // smart-toy sim stop: everything is saved on the way out
    } else if (t == "tap") {
        runAction(A::Tap);
        touchEar({at("x"), at("y")});
    } else if (t == "hand") {
        const std::string what = m.getString("do");
        if (what == "down") handDown(at("x"), at("y"));
        else if (what == "move") handMove(at("x"), at("y"));
        else handTurns_ = handStrokes_ = false;
    } else if (t == "view") {
        pageSize_ = std::clamp(static_cast<int>(m["size"].num()), 1, 4096) / 8 * 8;
    } else if (t == "set") {
        pageSet(m.getString("id"), m["value"]);
    } else if (t == "check-llm") {
        if (m["defaults"].boolean()) {
            if (app_.models) app_.models->checkDefaults();
        } else if (app_.checkLlm) app_.checkLlm();
    } else if ((t == "llm-test" || t == "llm-use") && app_.models) {
        ModelChoice c;
        c.own = m.getString("use") == "own";
        c.base = m.getString("base");
        c.model = m.getString("model");
        c.first = m.getString("first");
        c.firstModel = m.getString("firstModel");
        c.key = app_.models->keyFor(c.base, m.getString("key"), m["keepKey"].boolean());
        const int request = static_cast<int>(std::clamp(m["request"].num(), 0.0, 1e9));
        if (t == "llm-test") {
            app_.models->test(request, c);
        } else {
            std::string text;
            const bool ok = app_.models->use(c, text);
            if (ok) {
                // From the next turn on; one that is thinking keeps its own chain.
                app_.llm = app_.chain = app_.models->chain();
                app_.llmOn = llmOn_ = app_.llm != nullptr;
                if (app_.link) app_.link->setUnderstander(app_.llm);
                llmCheckedAt_ = sim_.clock.nowMs();
            }
            server_->send("{\"t\":\"llm-used\",\"request\":" + std::to_string(request) + ",\"ok\":" + (ok ? "true" : "false") +
                          ",\"text\":" + brain::json::quote(text) + "}");
        }
    } else if (t == "sync") {
        runAction(A::CloudSync);
    } else if (t == "mark") {
        if (app_.pageLog) server_->send(pageMark(app_, *app_.pageLog, m));
    } else if (t == "state" && app_.state) {
        bool changed = false;
        const std::string answer = app_.state->command(m, app_.opt.now.empty() ? localTimeString() : app_.opt.now, changed);
        server_->send("{\"t\":\"state\",\"request\":" + std::to_string(static_cast<long>(m["request"].num())) + "," + answer + "}");
        if (changed) app_.core.beginAgain();
    } else if (t == "perf") {
        const int days = std::clamp(static_cast<int>(m["days"].num()), 1, 90);
        server_->send("{\"t\":\"perf\",\"request\":" + std::to_string(static_cast<long>(m["request"].num())) + ",\"on\":" +
                      (app_.perf ? "true" : "false") + ",\"rows\":[" + (app_.perf ? app_.perf->rows(days) : "") + "]}");
    } else if (t == "scenarios") {
        if (app_.scenarios)
            if (const std::string answer = app_.scenarios->command(m); !answer.empty()) server_->send(answer);
    } else if (t == "note" && app_.feedback) {
        // Switches one of the saved marks off or on, or deletes it. The line guards against an old list.
        auto& notes = app_.feedback->notes();
        const double i = m["index"].num();
        if (i < 0 || i >= static_cast<double>(notes.size())) return;
        const auto it = notes.begin() + static_cast<std::ptrdiff_t>(i);
        if (it->line != m.getString("line")) return;
        if (m.getString("do") == "delete") notes.erase(it);
        else it->active = !it->active;
        saveFeedback(app_);
    }
}

void Window::pageSet(const std::string& id, const brain::json::Value& v) {
    using A = ActionId;
    const std::string word = v.str();
    const int number = v.isNumber() ? static_cast<int>(std::lround(std::clamp(v.num(), -1e6, 1e6))) : std::atoi(word.c_str());
    const bool on = v.boolean();
    auto& power = sim_.power.state();
    if (id == "lang") {
        if (app_.scenario && word != brain::toString(app_.scenario->lang())) sayAsChild(word == "en" ? "speak English" : "говори по-русски");
    } else if (id == "voice" && app_.voices) {
        chooseVoice(app_.voices->find(word));
    } else if (id == "pitch" && app_.voices) {
        app_.voices->setPitch(number);
    } else if (id == "tryVoice") {
        previewVoice();
    } else if (id == "favourite" && app_.voices) {
        applyFavourite(number);
    } else if (id == "keepVoice" && app_.voices) {
        const auto* now = app_.voices->current(voiceLang());
        char pitch[8];
        std::snprintf(pitch, sizeof pitch, " %+d", app_.voices->pitch());
        faveName_ = (now ? now->name : std::string("babble")) + pitch;
        saveFavourite();
    } else if (id == "band" && app_.scenario) {
        app_.scenario->setBandOverride(word);
    } else if (id == "character") {
        companionId_ = word == "face" ? -1 : 0;
    } else if (id == "material") {
        materialId_ = companion3d::validMaterial(number);
        furPace_.reset();
    } else if (id == "quality") {
        qualityId_ = std::clamp(number, 0, 1);
        furPace_.reset();
    } else if (id == "drawing") {
        if (furWanted_ != (number == 0)) runAction(A::Drawing);
    } else if (id == "rotation") {
        companionAngle_ = static_cast<float>(std::clamp(number, -180, 180) * kPi / 180);
    } else if (id == "autoRotate") {
        autoRotate_ = on;
    } else if (id == "movement") {
        companionAction_ = std::clamp(number, 0, 8);
        companionActionStart_ = sim_.clock.nowMs();
    } else if (id == "preview") {
        preview_ = std::clamp(number, 0, 11);
        companionActionStart_ = sim_.clock.nowMs();
    } else if (id == "face") {
        core::FaceStyle style;
        if (core::parseFaceStyle(word, style)) app_.core.setFaceStyle(style);
    } else if (id == "screen") {
        for (size_t i = 0; i < presets().size(); ++i)
            if (word == presets()[i].name) runAction(A::Preset, static_cast<int>(i) + 1);
    } else if (id == "lively") {
        app_.core.setLively(on);
    } else if (id == "shutter") {
        apply(on ? "shutter_close" : "shutter_open");
    } else if (id == "battery") {
        power.batteryPercent = static_cast<uint8_t>(std::clamp(number, 0, 100));
    } else if (id == "temperature") {
        power.temperatureC = static_cast<float>(std::clamp(number, -10, 90));
    } else if (id == "charging") {
        power.charging = on;
    } else if (id == "llmOn") {
        if (on != llmOn_) runAction(A::Llm);
    } else if (id == "openTalk") {
        if (on != app_.openTalk) runAction(A::OpenTalk);
    } else if (id == "laptopSpeaker") {
        if (app_.device && on != app_.device->laptopSpeakerWanted()) runAction(A::LaptopSpeaker);
    } else if (id == "shake") {
        runAction(A::Shake);
    } else if (id == "hold") {
        runAction(A::Hold);
    }
}

int Window::run() {
    if (!init()) {
        shutdown();
        return 1;
    }
    uint64_t lastRender = 0;
    std::string lastStatus;
    while (running_) {
        const uint64_t now = sim_.clock.nowMs();
        // With the page there is no window here, only a request to quit; asking
        // macOS for events is not cheap.
        if (!page_ || now - pageEventsAt_ >= 50) {
            pageEventsAt_ = now;
            SDL_Event e;
            while (SDL_PollEvent(&e)) handle(e);
        }
        for (const auto& ev : app_.script.due(now, app_.core.status().mode == core::Mode::Idle))
            apply(ev.command.c_str(), ev.arg);
        if (releaseAt_ && now >= releaseAt_) {
            releaseAt_ = 0;
            apply("squeeze_up");
            if (app_.muteAgain) apply("mute_on");
            app_.muteAgain = false;
        }
        if (const std::string warn = takeVoiceWarning(); !warn.empty()) {
            std::fprintf(stderr, "toy-sim: %s\n", warn.c_str());
            notice_ = warn;
            noticeUntil_ = now + 8000;
        }
        // The cloud sender's news (already logged by it): a warning stays longer.
        if (app_.cloudMarks)
            if (const std::string n = app_.cloudMarks->takeNotice(); !n.empty()) {
                notice_ = n;
                noticeUntil_ = now + (n.find("WARNING") != std::string::npos ? 10000 : 4000);
            }

        // The panel's resolution changed under the user: a device linked (its
        // panel replaces the laptop's) or unlinked, or a script resized it.
        // Keep the panel's size on screen, so the window does not jump.
        const auto info = sim_.eyes.info();
        if (info.width != laidW_ || info.height != laidH_) {
            const int before = std::max(laidW_, laidH_), after = std::max<int>(info.width, info.height);
            if (before > 0 && after > 0) zoom_ = zoom_ * static_cast<float>(before) / static_cast<float>(after);
            if (std::fabs(zoom_ - std::round(zoom_)) < 1e-3f) zoom_ = std::round(zoom_);  // back on a step
            layout();
        }

        // The status light: look every five minutes, every minute while nobody answers.
        if (app_.chain && app_.checkLlm && llmOn_) {
            const bool down = [this] {
                for (const auto& h : app_.chain->health())
                    if (h.state == "ready" || h.state == "unchecked") return false;
                return true;
            }();
            if (now - llmCheckedAt_ > (down ? 60000u : 300000u)) {
                llmCheckedAt_ = now;
                app_.checkLlm();
            }
        }
        app_.micLevel = micLevel_;
        app_.micOpen = cap_ != 0;
        app_.speakerOpen = play_ != 0;

        app_.core.setTalkAhead(app_.farSpeaker() ? 480 : 120);
        app_.core.tick();
        if (app_.device) app_.device->tick();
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
        if (page_) {
            pageTick(now);
        } else if (now - lastRender >= (companionId_>=0?33u:16u)) {
            render();
            if (app_.perf) app_.perf->picture();
            lastRender = now;
        }
        if (app_.perf) app_.perf->tick();
        SDL_Delay(page_ ? 5 : 2);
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
