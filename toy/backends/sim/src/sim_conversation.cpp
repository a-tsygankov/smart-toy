#include "sim_conversation.hpp"

#include "toy/brain/json.hpp"
#include "toy/brain/llm.hpp"

namespace toy::sim {

void Conversation::add(const std::string& who, const std::string& text, const std::string& source,
                       uint32_t saidId) {
    if (who != "toy" && who != "child") return;
    ConvLine l;
    l.toy = who == "toy";
    l.text = text;
    if (l.toy) {
        l.source = source;
        l.saidId = saidId;
    }
    lines_.push_back(std::move(l));
}

void Conversation::trim(uint32_t oldestSaidId) {
    // Find the first toy line still kept; everything before it goes.
    size_t keep = lines_.size();
    for (size_t i = 0; i < lines_.size(); ++i) {
        if (lines_[i].toy && lines_[i].saidId >= oldestSaidId) {
            keep = i;
            break;
        }
    }
    if (keep == lines_.size()) return;  // no toy line kept yet: nothing to anchor on
    // The child's lines just before that toy line stay with it (the question it answered).
    size_t from = keep;
    while (from > 0 && !lines_[from - 1].toy) --from;
    lines_.erase(lines_.begin(), lines_.begin() + static_cast<std::ptrdiff_t>(from));
}

void Conversation::setMark(uint32_t saidId, brain::MarkReason r) {
    if (!saidId) return;
    for (auto& l : lines_)
        if (l.toy && l.saidId == saidId) l.mark = r;
}

int Conversation::indexOf(uint32_t saidId) const {
    if (!saidId) return -1;
    for (size_t i = 0; i < lines_.size(); ++i)
        if (lines_[i].toy && lines_[i].saidId == saidId) return static_cast<int>(i);
    return -1;
}

uint32_t Conversation::newestToy() const {
    for (auto it = lines_.rbegin(); it != lines_.rend(); ++it)
        if (it->toy) return it->saidId;
    return 0;
}

uint32_t Conversation::nextToy(uint32_t saidId, int dir) const {
    const int at = indexOf(saidId);
    if (at < 0) {
        for (const auto& l : lines_)
            if (l.toy) return l.saidId;  // the oldest kept
        return 0;
    }
    for (int i = at + dir; i >= 0 && i < static_cast<int>(lines_.size()); i += dir)
        if (lines_[static_cast<size_t>(i)].toy) return lines_[static_cast<size_t>(i)].saidId;
    return saidId;
}

void Trail::add(const std::string& who, const std::string& text, const std::string& source, uint32_t saidId) {
    std::lock_guard<std::mutex> lock(m_);
    lines_.push_back({brain::isoUtcNow(), who, text, source, saidId});
    if (lines_.size() > kMax) lines_.pop_front();
}

std::string Trail::json(uint32_t saidId) const {
    std::lock_guard<std::mutex> lock(m_);
    const int n = static_cast<int>(lines_.size());
    int about = -1;
    for (int i = 0; i < n; ++i)
        if (saidId && lines_[static_cast<size_t>(i)].saidId == saidId) about = i;
    std::string o = "[";
    for (int i = 0; i < n; ++i) {
        const bool near = about >= 0 && i >= about - 30 && i <= about + 10;
        if (!near && i < n - 60) continue;
        const Line& l = lines_[static_cast<size_t>(i)];
        if (o.size() > 1) o += ",";
        o += "{\"t\":" + brain::json::quote(l.at) + ",\"who\":" + brain::json::quote(l.who) + ",\"text\":" +
             brain::json::quote(l.text);
        if (l.saidId) o += ",\"id\":" + std::to_string(l.saidId) + ",\"source\":" + brain::json::quote(l.source);
        o += "}";
    }
    return o + "]";
}

}  // namespace toy::sim
