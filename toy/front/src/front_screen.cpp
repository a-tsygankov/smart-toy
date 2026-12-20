#include "toy/front/front_screen.hpp"

#include <algorithm>
#include <cmath>

#include "toy/core/goggle_eye.hpp"
#include "toy/core/plush_face.hpp"
#include "toy/core/text.hpp"

namespace toy::front {

using core::Expression;
using core::rgb565;

uint32_t EyeAnimator::rand() {
    // xorshift32
    rng_ ^= rng_ << 13;
    rng_ ^= rng_ >> 17;
    rng_ ^= rng_ << 5;
    return rng_;
}

void EyeAnimator::animate(core::EyePose& pose, const FaceState& face, float level, float brightness, bool speaking,
                          uint64_t now, bool ownGaze) {
    constexpr uint64_t kBlinkMs = 160;
    const float dt = lastMs_ ? std::min(0.2f, static_cast<float>(now - lastMs_) / 1000.0f) : 0.0f;
    lastMs_ = now;

    // Blink every 2.5-6 s, sometimes twice; never while the lids are meant to be shut.
    if (nextBlinkMs_ == 0) nextBlinkMs_ = now + 1500 + rand() % 2000;
    if (now >= nextBlinkMs_) {
        const uint64_t into = now - nextBlinkMs_;
        if (into < kBlinkMs) {
            pose.blink = 1.0f - std::fabs(2.0f * static_cast<float>(into) / kBlinkMs - 1.0f);
        } else if (doubleBlink_) {
            doubleBlink_ = false;
            nextBlinkMs_ = now + 120;
        } else {
            doubleBlink_ = rand() % 5 == 0;
            nextBlinkMs_ = now + 2500 + rand() % 3500;
        }
    }

    // Gaze: the laptop's look, or a glance somewhere new every 1.5-4 s.
    if (face.hasLook) {
        targetX_ = face.lookX;
        targetY_ = face.lookY;
    } else if (!ownGaze) {
        targetX_ = targetY_ = 0.0f;
    } else if (now >= nextGlanceMs_) {
        const bool centre = rand() % 3 == 0;
        targetX_ = centre ? 0.0f : (static_cast<float>(rand() % 1000) / 1000.0f - 0.5f) * 1.0f;
        targetY_ = centre ? 0.0f : (static_cast<float>(rand() % 1000) / 1000.0f - 0.5f) * 0.6f;
        nextGlanceMs_ = now + 1500 + rand() % 2500;
    }
    // Quick saccade: about 90 % of the way in 100 ms.
    const float k = dt > 0 ? 1.0f - std::exp(-dt / 0.045f) : 1.0f;
    gazeX_ += (targetX_ - gazeX_) * k;
    gazeY_ += (targetY_ - gazeY_) * k;
    pose.lookX = gazeX_;
    pose.lookY = gazeY_;

    // The mouth follows what the speaker is playing right now.
    const float target = speaking ? level : 0.0f;
    mouthOpen_ += (target - mouthOpen_) * (target > mouthOpen_ ? 0.7f : 0.45f);
    if (mouthOpen_ < 0.01f) mouthOpen_ = 0.0f;
    pose.mouthOpen = mouthOpen_;
    pose.level = speaking ? level : 0.0f;
    pose.mouthWide = speaking ? brightness : 0.5f;
}

FrontScreen::FrontScreen(hal::DisplayInfo panel, int scale) : scale_(std::max(1, scale)) {
    info_ = panel;
    info_.width = static_cast<uint16_t>(panel.width / scale_);
    info_.height = static_cast<uint16_t>(panel.height / scale_);
    // FrontScreen already draws at panel/scale, so the eye draws at its full
    // detail into the smaller buffer (its own setScale stays 1).
    styles_.emplace_back("eye", std::make_unique<core::GoggleEyeRenderer>());
    styles_.emplace_back("plush", std::make_unique<core::PlushFaceRenderer>());
    styles_.emplace_back("classic", std::make_unique<core::EyesRenderer>());
}

void FrontScreen::addStyle(const std::string& name, std::unique_ptr<core::FaceRenderer> r) {
    for (auto& s : styles_)
        if (s.first == name) {
            s.second = std::move(r);
            return;
        }
    styles_.emplace_back(name, std::move(r));
}

std::vector<std::string> FrontScreen::styles() const {
    std::vector<std::string> v;
    for (const auto& s : styles_) v.push_back(s.first);
    return v;
}

core::FaceRenderer& FrontScreen::renderer(const std::string& style) {
    for (auto& s : styles_)
        if (s.first == style) return *s.second;
    return *styles_.front().second;
}

int FrontScreen::brightness(const FrontSession& s) const {
    const FaceState& f = s.face();
    if (f.panelOff) return 0;
    if (!s.welcomed()) return 60;
    return f.dim ? std::min(f.brightness, 10) : f.brightness;
}

void FrontScreen::draw(std::vector<uint16_t>& fb, const FrontSession& s, const Playout& p, uint64_t now) {
    const FaceState& f = s.face();
    fb.assign(static_cast<size_t>(info_.width) * info_.height, 0);
    if (f.panelOff && s.welcomed()) return;

    const PlayoutStats ps = p.stats();
    const bool speaking = ps.playing;
    core::EyePose pose;
    pose.nowMs = now;

    if (!s.welcomed()) {
        // No laptop yet: a sleepy face and a status line.
        core::FaceRenderer& r = renderer(f.style);
        const bool panels = std::string(r.name()) == "eye";
        pose.expression = Expression::Sleepy;
        anim_.animate(pose, FaceState{}, 0, 0.5f, false, now, !panels);
        pose.shiftY = -0.08f;
        if (panels && f.pageShown) {
            pose.panel = f.pageTitle.empty() ? core::FacePanel::Text : core::FacePanel::Info;
            pose.panelTitle = f.pageTitle;
            pose.panelLines = f.pageLines;
        }
        r.draw(fb, info_, pose);
        std::string line = s.localLine();
        if (line.empty()) {
            switch (s.localState()) {
                case LocalState::NoWifi: line = "Connect me to Wi-Fi"; break;
                case LocalState::JoiningWifi: line = "Wi-Fi..."; break;
                case LocalState::LookingForLaptop: line = "Looking for the laptop..."; break;
                case LocalState::Connecting: line = "Connecting..."; break;
                case LocalState::Linked: line = "Hello?"; break;
            }
        }
        if (!f.pageShown) drawCaption(fb, line, false, now);
        if (f.pageShown && !panels) drawPage(fb, f.pageTitle, f.pageLines);
        return;
    }

    pose.expression = f.muted ? Expression::Muted : f.expression;
    if (speaking && pose.expression == Expression::Neutral) pose.expression = Expression::Talking;
    if (f.dim && pose.expression == Expression::Neutral) pose.expression = Expression::Sleepy;
    pose.mood = f.mood;
    pose.moodLevel = f.moodLevel;
    core::FaceRenderer& r = renderer(f.style);
    // The goggle eye has its own saccades and shows pages inside its pupil.
    const bool panels = std::string(r.name()) == "eye";
    anim_.animate(pose, f, p.level(), p.brightness(), speaking, now, !panels);
    pose.hearLevel = s.micWanted() ? hearLevel_ : 0.0f;
    if (panels && f.pageShown) {
        pose.panel = f.pageTitle.empty() ? core::FacePanel::Text : core::FacePanel::Info;
        pose.panelTitle = f.pageTitle;
        pose.panelLines = f.pageLines;
    }
    if (pose.expression == Expression::Thinking && !f.hasLook)
        pose.lookX = 0.5f * std::sin(static_cast<float>(now % 100000) / 300.0f);

    const core::DisplayScene& scene = f.scene;
    pose.shiftY = core::SceneRenderer::eyeShift(scene);
    if (scene.kind == core::SceneKind::Colour) {
        pose.background = core::rgb565From(scene.rgb);
        pose.customSkin = true;
        pose.skinRgb = scene.rgb;
        pose.flatSkin = true;
    } else if (f.hasAccent) {
        const auto pastel = [](uint32_t c) { return (c + (255 - c) * 2 / 5) & 0xFF; };
        pose.customSkin = true;
        pose.skinRgb = (pastel(f.accentRgb >> 16) << 16) | (pastel((f.accentRgb >> 8) & 0xFF) << 8) |
                       pastel(f.accentRgb & 0xFF);
    }
    if (f.hasAccent) {
        pose.customIris = true;
        pose.iris = core::rgb565From(f.accentRgb);
    }
    r.draw(fb, info_, pose);
    if (!(panels && f.pageShown))  // the eye's page fills the panel: no scene over it
        scene_.draw(fb, info_, scene, false, f.hasAccent ? core::rgb565From(f.accentRgb) : rgb565(90, 200, 210), now);
    const bool sceneUsesBottom = scene.kind != core::SceneKind::Eyes &&
                                 (scene.kind != core::SceneKind::Celebrate || !scene.text.empty());
    if (!f.caption.empty() && !f.pageShown) drawCaption(fb, f.caption, sceneUsesBottom, now);
    if (f.pageShown && !panels) drawPage(fb, f.pageTitle, f.pageLines);
    // The device's own marker whenever it is sending microphone audio (spec §9).
    if (s.micWanted()) drawMicDot(fb);
}

namespace {
// Width of the round panel's row at y (whole width for a rectangle).
int rowWidth(const hal::DisplayInfo& info, int y) {
    if (info.shape != hal::DisplayShape::Round) return info.width;
    const float r = info.width / 2.0f;
    const float dy = (y + 0.5f) - info.height / 2.0f;
    const float t = r * r - dy * dy;
    return t > 0 ? static_cast<int>(2.0f * std::sqrt(t)) : 0;
}

void darken(std::vector<uint16_t>& fb, int w, int x0, int y0, int x1, int y1) {
    for (int y = std::max(0, y0); y < y1; ++y)
        for (int x = std::max(0, x0); x < std::min(w, x1); ++x) {
            uint16_t& px = fb[static_cast<size_t>(y) * w + x];
            px = static_cast<uint16_t>((px >> 2) & 0x39E7);  // a quarter of each channel
        }
}
}  // namespace

std::vector<std::string> FrontScreen::captionPage(const std::vector<std::string>& wrapped, uint64_t elapsedMs) {
    constexpr size_t lines = 3;
    if (wrapped.size() <= lines) return wrapped;
    const size_t pages = (wrapped.size() + lines - 1) / lines;
    const size_t page = std::min<size_t>(pages - 1, static_cast<size_t>(elapsedMs / kCaptionPageMs));
    const size_t first = page * lines;
    std::vector<std::string> out(wrapped.begin() + static_cast<std::ptrdiff_t>(first),
                                 wrapped.begin() + static_cast<std::ptrdiff_t>(std::min(wrapped.size(), first + lines)));
    if (page + 1 < pages) out.back() += "...";
    return out;
}

void FrontScreen::drawCaption(std::vector<uint16_t>& fb, const std::string& text, bool top, uint64_t nowMs) {
    if (text.empty()) return;
    if (text != captionText_) {
        captionText_ = text;
        captionSince_ = nowMs;
    }
    const int w = info_.width, h = info_.height;
    const int lh = core::lineHeight(core::FontSize::Small);
    // Under the face, or above it when the scene already uses the bottom
    // (a name, a number, a colour). Up to three lines, each kept inside the
    // round panel: the block is wrapped to its narrowest row.
    const int lines = 3;
    const int y = top ? static_cast<int>(h * 0.08f) : static_cast<int>(h * 0.68f);
    const int narrowest = top ? y : y + lh * lines;
    const int maxW = std::max(40, rowWidth(info_, narrowest) - 24);
    auto wrapped = core::wrapText(core::FontSize::Small, text, maxW);
    wrapped = captionPage(wrapped, nowMs - captionSince_);
    darken(fb, w, 0, y - 3, w, y + lh * static_cast<int>(wrapped.size()) + 3);
    for (size_t i = 0; i < wrapped.size(); ++i) {
        const int tw = core::textWidth(core::FontSize::Small, wrapped[i]);
        core::drawText(fb, w, h, (w - tw) / 2, y + static_cast<int>(i) * lh, core::FontSize::Small, wrapped[i],
                       rgb565(245, 245, 245));
    }
}

void FrontScreen::drawPage(std::vector<uint16_t>& fb, const std::string& title, const std::vector<std::string>& lines) {
    const int w = info_.width, h = info_.height;
    darken(fb, w, 0, 0, w, h);
    const int lhL = core::lineHeight(core::FontSize::Large);
    const int lhS = core::lineHeight(core::FontSize::Small);
    std::vector<std::string> wrapped;
    int y = static_cast<int>(h * 0.18f);
    for (const auto& l : lines) {
        const int yy = y + lhL + lhS * static_cast<int>(wrapped.size());
        for (auto& part : core::wrapText(core::FontSize::Small, l, std::max(40, rowWidth(info_, yy) - 36)))
            wrapped.push_back(part);
    }
    const int maxLines = std::max(1, (h - y - lhL - static_cast<int>(h * 0.12f)) / lhS);
    if (static_cast<int>(wrapped.size()) > maxLines) wrapped.resize(static_cast<size_t>(maxLines));
    if (!title.empty()) {
        const int tw = core::textWidth(core::FontSize::Large, title);
        core::drawText(fb, w, h, (w - tw) / 2, y, core::FontSize::Large, title, rgb565(255, 214, 64));
    }
    y += lhL + 4;
    for (const auto& l : wrapped) {
        const int tw = core::textWidth(core::FontSize::Small, l);
        core::drawText(fb, w, h, (w - tw) / 2, y, core::FontSize::Small, l, rgb565(235, 235, 235));
        y += lhS;
    }
}

void FrontScreen::drawMicDot(std::vector<uint16_t>& fb) {
    const int w = info_.width, h = info_.height;
    const float cx = w / 2.0f, cy = h * 0.06f + 8, r = std::max(4.0f, w * 0.018f);
    for (int y = static_cast<int>(cy - r - 1); y <= static_cast<int>(cy + r + 1); ++y)
        for (int x = static_cast<int>(cx - r - 1); x <= static_cast<int>(cx + r + 1); ++x) {
            if (x < 0 || y < 0 || x >= w || y >= h) continue;
            const float d = std::hypot(x + 0.5f - cx, y + 0.5f - cy);
            if (d <= r) fb[static_cast<size_t>(y) * w + x] = rgb565(235, 40, 40);
        }
}

}  // namespace toy::front

namespace toy::front {

namespace {
constexpr int kPickerTop = 50;   // first row, in drawn pixels (233 on the AMOLED)
constexpr int kPickerRowH = 38;

std::string osLabel(const std::string& os) {
    if (os == "windows") return "Windows";
    if (os == "macos") return "Mac";
    if (os == "linux") return "Linux";
    return os;
}

void fillRect(std::vector<uint16_t>& fb, int w, int h, int x0, int y0, int x1, int y1, uint16_t c) {
    for (int y = std::max(0, y0); y < std::min(h, y1); ++y)
        for (int x = std::max(0, x0); x < std::min(w, x1); ++x) fb[static_cast<size_t>(y) * w + x] = c;
}

// Cuts s (UTF-8) until it fits maxW pixels, adding "..." when cut.
std::string fit(const std::string& s, int maxW) {
    if (core::textWidth(core::FontSize::Small, s) <= maxW) return s;
    std::string t = s;
    while (!t.empty() && core::textWidth(core::FontSize::Small, t + "...") > maxW) {
        t.pop_back();
        while (!t.empty() && (static_cast<unsigned char>(t.back()) & 0xC0) == 0x80) t.pop_back();  // whole letters
        if (!t.empty() && (static_cast<unsigned char>(t.back()) & 0xC0) == 0xC0) t.pop_back();
    }
    return t + "...";
}
}  // namespace

void FrontScreen::drawPicker(std::vector<uint16_t>& fb, const SimList& list, const std::string& linkedKey,
                             const std::string& footer, size_t firstRow) {
    const int w = info_.width, h = info_.height;
    fb.assign(static_cast<size_t>(w) * h, rgb565(12, 14, 20));
    const auto title = std::string(list.entries().empty() ? "Looking for simulators..." : "Choose a simulator");
    core::drawText(fb, w, h, (w - core::textWidth(core::FontSize::Small, title)) / 2, kPickerTop - 26,
                   core::FontSize::Small, title, rgb565(250, 210, 60));
    const auto& e = list.entries();
    for (int r = 0; r < kPickerRows && firstRow + r < e.size(); ++r) {
        const SimEntry& s = e[firstRow + r];
        const int y = kPickerTop + r * kPickerRowH;
        const int rw = std::min(rowWidth(info_, y), rowWidth(info_, y + kPickerRowH)) - 16;
        const int x0 = (w - rw) / 2;
        const bool linked = s.key() == linkedKey;
        fillRect(fb, w, h, x0, y + 2, x0 + rw, y + kPickerRowH - 2,
                 linked ? rgb565(30, 70, 50) : rgb565(34, 38, 50));
        std::string top = s.label();
        if (!s.beacon.toy.empty()) top += " (" + s.beacon.toy + ")";
        std::string sub = osLabel(s.beacon.os);
        if (linked) sub += sub.empty() ? "linked" : " - linked";
        else if (s.beacon.busy) sub += (sub.empty() ? "busy: " : " - busy: ") + s.beacon.device;
        else if (!s.beacon.state.empty()) sub += (sub.empty() ? "" : " - ") + s.beacon.state;
        if (sub.empty()) sub = s.ip;
        core::drawText(fb, w, h, x0 + 6, y + 3, core::FontSize::Small, fit(top, rw - 12), rgb565(245, 245, 245));
        core::drawText(fb, w, h, x0 + 6, y + 19, core::FontSize::Small, fit(sub, rw - 12),
                       s.beacon.busy && !linked ? rgb565(230, 120, 90) : rgb565(150, 160, 175));
    }
    if (e.size() > firstRow + kPickerRows) {
        const std::string more = "+" + std::to_string(e.size() - firstRow - kPickerRows) + " more";
        core::drawText(fb, w, h, (w - core::textWidth(core::FontSize::Small, more)) / 2,
                       kPickerTop + kPickerRows * kPickerRowH, core::FontSize::Small, more, rgb565(150, 160, 175));
    }
    if (!footer.empty()) {
        const int fy = h - 34;
        const std::string f = fit(footer, rowWidth(info_, fy + 15) - 20);
        core::drawText(fb, w, h, (w - core::textWidth(core::FontSize::Small, f)) / 2, fy, core::FontSize::Small, f,
                       rgb565(120, 130, 145));
    }
}

int FrontScreen::pickerRowAt(const SimList& list, int panelX, int panelY, size_t firstRow) const {
    (void)panelX;  // rows span the panel's width
    const int y = panelY / std::max(1, scale_);
    if (y < kPickerTop) return -1;
    const int r = (y - kPickerTop) / kPickerRowH;
    if (r >= kPickerRows) return -1;
    const size_t i = firstRow + static_cast<size_t>(r);
    return i < list.entries().size() ? static_cast<int>(i) : -1;
}

}  // namespace toy::front
