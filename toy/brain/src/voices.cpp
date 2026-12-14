#include "toy/brain/voices.hpp"

#include <algorithm>
#include <cstdlib>

#include "toy/brain/voice_effects.hpp"

namespace toy::brain {

std::string VoiceInfo::label() const {
    if (engine.empty() || engine == name) return name;
    return name + " (" + engine + ")";
}

std::string VoiceSettings::serialize() const {
    std::string s;
    if (!ru.empty()) s += "voice.ru=" + ru + "\n";
    if (!en.empty()) s += "voice.en=" + en + "\n";
    s += "voice.pitch=" + std::to_string(pitch) + "\n";
    return s;
}

VoiceSettings VoiceSettings::parse(const std::string& text) {
    VoiceSettings v;
    size_t at = 0;
    while (at < text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = line.substr(0, eq);
        const std::string value = line.substr(eq + 1);
        if (key == "voice.ru") v.ru = value;
        else if (key == "voice.en") v.en = value;
        else if (key == "voice.pitch") {
            char* stop = nullptr;
            const long p = std::strtol(value.c_str(), &stop, 10);
            if (stop != value.c_str())
                v.pitch = static_cast<int>(std::clamp<long>(p, kMinPitch, kMaxPitch));
        }
    }
    return v;
}

VoiceBox::VoiceBox(ProfileStore* store) : store_(store) {}

void VoiceBox::add(VoiceInfo info, Factory make) {
    for (size_t i = 0; i < infos_.size(); ++i) {
        if (infos_[i].id == info.id) {  // same id again: the newer registration wins
            infos_[i] = std::move(info);
            entries_[i] = Entry{std::move(make), nullptr};
            return;
        }
    }
    infos_.push_back(std::move(info));
    entries_.push_back(Entry{std::move(make), nullptr});
}

const VoiceInfo* VoiceBox::find(const std::string& id) const {
    for (const auto& v : infos_)
        if (v.id == id) return &v;
    return nullptr;
}

std::vector<const VoiceInfo*> VoiceBox::voicesFor(Lang l) const {
    std::vector<const VoiceInfo*> out;
    for (const auto& v : infos_)
        if (v.speaks(l)) out.push_back(&v);
    return out;
}

void VoiceBox::load() {
    std::string text;
    if (store_ && store_->load(text)) settings_ = VoiceSettings::parse(text);
}

void VoiceBox::persist() {
    if (store_) store_->save(settings_.serialize());
}

const VoiceInfo* VoiceBox::current(Lang l) const {
    if (const VoiceInfo* v = find(settings_.forLang(l)); v && v->speaks(l)) return v;
    for (const auto& v : infos_)
        if (v.speaks(l)) return &v;
    return nullptr;
}

bool VoiceBox::select(Lang l, const std::string& id, bool save) {
    const VoiceInfo* v = find(id);
    if (!v || !v->speaks(l)) return false;
    settings_.forLang(l) = id;
    if (v->multilingual()) settings_.forLang(l == Lang::Ru ? Lang::En : Lang::Ru) = id;
    if (save) persist();
    return true;
}

const VoiceInfo* VoiceBox::cycle(Lang l, int step, bool save) {
    const auto list = voicesFor(l);
    if (list.empty()) return nullptr;
    const VoiceInfo* cur = current(l);
    const auto it = std::find(list.begin(), list.end(), cur);
    const int n = static_cast<int>(list.size());
    int i = it == list.end() ? 0 : static_cast<int>(it - list.begin());
    i = ((i + step) % n + n) % n;
    select(l, list[static_cast<size_t>(i)]->id, save);
    return list[static_cast<size_t>(i)];
}

int VoiceBox::setPitch(int semitones, bool save) {
    settings_.pitch = std::clamp(semitones, VoiceSettings::kMinPitch, VoiceSettings::kMaxPitch);
    if (save) persist();
    return settings_.pitch;
}

Voice* VoiceBox::instance(const std::string& id) {
    for (size_t i = 0; i < infos_.size(); ++i) {
        if (infos_[i].id != id) continue;
        Entry& e = entries_[i];
        if (!e.voice && e.make) e.voice = e.make();
        return e.voice.get();
    }
    return nullptr;
}

void VoiceBox::start(const std::string& text, Lang lang, uint32_t sampleRate) {
    if (active_) active_->cancel();
    const VoiceInfo* info = current(lang);
    Voice* v = info ? instance(info->id) : nullptr;
    if (!v) v = &babble_;
    name_ = info && v != &babble_ ? info->label() : "babble";
    active_ = v;
    activeRate_ = sampleRate;
    v->start(text, lang, sampleRate);
}

bool VoiceBox::poll(std::vector<int16_t>& pcm) {
    if (!active_) return false;
    if (!active_->poll(pcm)) return false;
    active_ = nullptr;
    pcm = shiftPitch(pcm, activeRate_, settings_.pitch);  // one character for every engine
    return true;
}

void VoiceBox::cancel() {
    if (active_) active_->cancel();
    active_ = nullptr;
}

}  // namespace toy::brain
