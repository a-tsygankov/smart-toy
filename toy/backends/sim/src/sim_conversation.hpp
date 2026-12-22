#pragma once

// The run's conversation as the window's log shows it (L): what the child
// said and what the toy said, oldest first. Toy lines carry the id the brain
// link gave them (LocalBrainLink::said), so any of them can be marked while
// it is still in the link's history. Not saved: the marks are.

#include <cstdint>
#include <deque>
#include <mutex>
#include <optional>
#include <string>

#include "toy/brain/feedback.hpp"

namespace toy::sim {

struct ConvLine {
    bool toy = false;
    std::string text;
    std::string source;    // the toy's: "script", "joke.ru.3", "llm:groq/…"
    uint32_t saidId = 0;   // the toy's line id; 0 for the child
    std::optional<brain::MarkReason> mark;  // marked in this run
};

class Conversation {
public:
    // who: "toy" or "child" (logSpeech's other kinds, such as "llm", are left out).
    void add(const std::string& who, const std::string& text, const std::string& source, uint32_t saidId);
    // Drops the toy lines older than oldestSaidId (no longer in the link's
    // history) and the child's lines before the first toy line kept.
    void trim(uint32_t oldestSaidId);
    void setMark(uint32_t saidId, brain::MarkReason r);
    const std::deque<ConvLine>& lines() const { return lines_; }
    // The window selects a toy line by its said id, so trimming never moves
    // the selection to another line. -1 / 0 when there is none.
    int indexOf(uint32_t saidId) const;
    uint32_t newestToy() const;
    // The toy line next to saidId (dir -1 older, +1 newer); itself at either
    // end. A gone (trimmed) id gives the oldest toy line kept.
    uint32_t nextToy(uint32_t saidId, int dir) const;

private:
    std::deque<ConvLine> lines_;
};

// Everything the run logged (the conversation, the LLM's own lines, warnings)
// with the time, for a mark's context. Any thread may add.
class Trail {
public:
    static constexpr size_t kMax = 400;
    void add(const std::string& who, const std::string& text, const std::string& source = "", uint32_t saidId = 0);
    // JSON array of the lines around the toy's line saidId (30 before, 10
    // after) and the last 60, oldest first.
    std::string json(uint32_t saidId) const;

private:
    struct Line {
        std::string at, who, text, source;
        uint32_t saidId = 0;
    };
    mutable std::mutex m_;
    std::deque<Line> lines_;
};

}  // namespace toy::sim
