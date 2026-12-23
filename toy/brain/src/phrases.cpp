#include "toy/brain/phrases.hpp"

#include <algorithm>

#include "toy/brain/text.hpp"

namespace toy::brain {

namespace {
int letters(const std::string& s) {
    const ScriptCount c = countScripts(s);
    return c.cyrillic + c.latin;
}

bool asks(const std::string& s) { return s.find('?') != std::string::npos; }

uint32_t pauseFor(AgeBand band) {
    switch (band) {
        case AgeBand::Two: return 900;
        case AgeBand::ThreeFour: return 700;
        case AgeBand::FiveSix: return 600;
        case AgeBand::SevenEight: return 500;
        default: return 450;
    }
}
}  // namespace

std::vector<Phrase> splitPhrases(const std::string& say, AgeBand band) {
    constexpr int kShort = 14;  // letters: "Правильно!" stays with what follows
    std::vector<std::string> parts;
    std::string now;
    const std::string closing[] = {"»", "\"", ")", "”"};
    for (size_t i = 0; i < say.size();) {
        const bool ellipsis = say.compare(i, 3, "…") == 0;
        if (!ellipsis && say[i] != '.' && say[i] != '!' && say[i] != '?') {
            now += say[i++];
            continue;
        }
        // All the marks together ("?!", "..."), and a quote that closes after them.
        while (i < say.size()) {
            if (say.compare(i, 3, "…") == 0) {
                now += "…";
                i += 3;
            } else if (say[i] == '.' || say[i] == '!' || say[i] == '?') {
                now += say[i++];
            } else {
                break;
            }
        }
        for (const std::string& c : closing)
            if (say.compare(i, c.size(), c) == 0) {
                now += c;
                i += c.size();
                break;
            }
        // "3.5" and "т.е." are not ends: a sentence is followed by a space.
        if (i < say.size() && say[i] != ' ' && say[i] != '\n') continue;
        while (i < say.size() && (say[i] == ' ' || say[i] == '\n')) ++i;
        if (letters(now) < kShort && i < say.size()) {
            now += ' ';
            continue;
        }
        parts.push_back(now);
        now.clear();
    }
    while (!now.empty() && now.back() == ' ') now.pop_back();
    if (!now.empty()) parts.push_back(now);
    // A short last word goes with the phrase before it.
    if (parts.size() > 1 && letters(parts.back()) < 6) {
        parts[parts.size() - 2] += " " + parts.back();
        parts.pop_back();
    }
    std::vector<Phrase> out;
    for (size_t i = 0; i < parts.size(); ++i) {
        uint32_t pause = 0;
        if (i + 1 < parts.size()) pause = pauseFor(band) + (asks(parts[i]) ? 600 : 0);
        out.push_back({parts[i], pause});
    }
    return out;
}

uint32_t endQuietMs(AgeBand band) {
    switch (band) {
        case AgeBand::Two: return 1300;
        case AgeBand::ThreeFour: return 1100;
        case AgeBand::FiveSix: return 950;
        default: return 850;
    }
}

}  // namespace toy::brain
