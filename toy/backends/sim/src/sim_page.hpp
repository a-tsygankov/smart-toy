#pragma once

// What toy-sim tells its page and how it reads the page's marks
// (docs/protocols/sim-ui-v1.md). No SDL here, so it is unit-tested
// (tests/sim_page_tests.cpp); the window itself is in sdl_window.cpp.

#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#include "toy/brain/json.hpp"

namespace toy::sim {

struct App;

struct PageLine {
    uint32_t n = 0;           // its number in this run, from 1
    std::string who;          // toy | child | llm
    std::string text;
    std::string source;       // the toy's: "script", "joke.ru.3", "llm:groq/…"
    uint32_t saidId = 0;      // the toy's line id; 0 for the others
};

// The run's lines as the page shows them, the last 300.
class PageLog {
public:
    static constexpr size_t kMax = 300;
    void add(const std::string& who, const std::string& text, const std::string& source, uint32_t saidId);
    const std::deque<PageLine>& lines() const { return lines_; }
    const PageLine* find(uint32_t n) const;
    // The toy's line at or before n: its id, for the log around it.
    uint32_t saidNear(uint32_t n) const;

private:
    std::deque<PageLine> lines_;
    uint32_t last_ = 0;
};

std::string pageLineJson(const PageLine& l);

// The parts of the picture only the window knows.
struct PageLooks {
    int character = 0, material = 1, quality = 0, movement = 0, preview = 0;  // character -1: the original face
    bool graphicsChip = true, autoRotate = false;
    int rotation = 0;         // degrees, -180..180
    std::string drawnBy;      // "Graphics chip, 28 pictures a second"
    std::string micLabel;
};

// What changes all the time: {"t":"live",…}.
std::string pageLive(App& app);
// Everything else: settings, indicators, memory, marks: {"t":"info",…}.
std::string pageInfo(App& app, const PageLooks& looks, const std::vector<std::string>& favourites);
// {"t":"mark",…} from the page: saves it and gives the answer {"t":"marked",…}.
std::string pageMark(App& app, const PageLog& log, const brain::json::Value& m);

}  // namespace toy::sim
