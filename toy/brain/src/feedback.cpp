#include "toy/brain/feedback.hpp"

#include <algorithm>
#include <sstream>

namespace toy::brain {
namespace {

// One line, no field separator, at most `maxChars` characters.
std::string oneLine(const std::string& text, size_t maxChars) {
    std::u32string out;
    for (char32_t c : toU32(text)) {
        if (c == '\n' || c == '\r' || c == '\t' || c == '|') c = ' ';
        if (c < 0x20) continue;
        if (c == ' ' && (out.empty() || out.back() == ' ')) continue;
        out += c;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    if (out.size() > maxChars) out.resize(maxChars);
    return toUtf8(out);
}

std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        if (c == sep) {
            out.push_back(cur);
            cur.clear();
        } else {
            cur += c;
        }
    }
    out.push_back(cur);
    return out;
}

bool appliesTo(const FeedbackNote& n, const std::string& child) {
    return n.active && (n.child.empty() || matchKey(n.child) == matchKey(child));
}

}  // namespace

const char* toString(MarkReason r) {
    switch (r) {
        case MarkReason::TooHard: return "too_hard";
        case MarkReason::TooEasy: return "too_easy";
        case MarkReason::Scary: return "scary";
        case MarkReason::Rude: return "rude";
        case MarkReason::NotFunny: return "not_funny";
        case MarkReason::WrongForAge: return "wrong_for_age";
        case MarkReason::WrongFact: return "wrong_fact";
        case MarkReason::Other: return "other";
    }
    return "other";
}

bool parseMarkReason(const std::string& s, MarkReason& out) {
    const std::string k = lower(s);
    for (MarkReason r : allMarkReasons()) {
        std::string spaced = toString(r);
        std::replace(spaced.begin(), spaced.end(), '_', ' ');
        if (k == toString(r) || k == spaced) {
            out = r;
            return true;
        }
    }
    return false;
}

const std::vector<MarkReason>& allMarkReasons() {
    static const std::vector<MarkReason> k = {MarkReason::TooHard,  MarkReason::TooEasy,     MarkReason::Scary,
                                              MarkReason::Rude,     MarkReason::NotFunny,    MarkReason::WrongForAge,
                                              MarkReason::WrongFact, MarkReason::Other};
    return k;
}

const char* describe(MarkReason r) {
    switch (r) {
        case MarkReason::TooHard: return "too hard";
        case MarkReason::TooEasy: return "too easy";
        case MarkReason::Scary: return "scary";
        case MarkReason::Rude: return "rude";
        case MarkReason::NotFunny: return "not funny";
        case MarkReason::WrongForAge: return "wrong for the age";
        case MarkReason::WrongFact: return "wrong fact";
        case MarkReason::Other: return "other";
    }
    return "other";
}

bool familyWide(MarkReason r) {
    return !(r == MarkReason::TooHard || r == MarkReason::TooEasy || r == MarkReason::WrongForAge);
}

double wordOverlap(const std::string& a, const std::string& b) {
    const auto wa = words(a), wb = words(b);
    if (wa.empty() || wb.empty()) return 0;
    const auto& shorter = wa.size() <= wb.size() ? wa : wb;
    const auto& longer = wa.size() <= wb.size() ? wb : wa;
    size_t found = 0;
    for (const auto& w : shorter) found += std::find(longer.begin(), longer.end(), w) != longer.end();
    return static_cast<double>(found) / static_cast<double>(shorter.size());
}

std::optional<FeedbackNote> FeedbackBook::mark(const SaidLine& said, MarkReason reason, const std::string& child,
                                               const std::string& note, const std::string& better,
                                               const std::string& band, const std::string& day,
                                               std::optional<bool> familyScope) {
    FeedbackNote n;
    n.line = oneLine(said.text, 300);
    if (n.line.empty()) return std::nullopt;
    n.day = oneLine(day, 10);
    n.reason = reason;
    n.child = familyScope.value_or(familyWide(reason)) ? "" : oneLine(child, 40);
    n.source = oneLine(said.source, 80);
    n.note = oneLine(note, kMaxNoteChars);
    n.better = oneLine(better, kMaxNoteChars);
    n.lang = said.lang;
    n.band = oneLine(band, 8);
    // Marking the same line again replaces the old note.
    notes_.erase(std::remove_if(notes_.begin(), notes_.end(),
                                [&n](const FeedbackNote& o) { return o.line == n.line && o.child == n.child; }),
                 notes_.end());
    if (notes_.size() >= kMaxNotes) {
        auto it = std::find_if(notes_.begin(), notes_.end(), [](const FeedbackNote& o) { return !o.active; });
        notes_.erase(it == notes_.end() ? notes_.begin() : it);
    }
    notes_.push_back(n);
    return n;
}

std::vector<FeedbackNote> FeedbackBook::forChild(const std::string& child, size_t limit) const {
    std::vector<FeedbackNote> out;
    for (auto it = notes_.rbegin(); it != notes_.rend() && out.size() < limit; ++it)
        if (appliesTo(*it, child)) out.push_back(*it);
    return out;
}

std::set<std::string> FeedbackBook::blockedItems(const std::string& child) const {
    std::set<std::string> out;
    for (const auto& n : notes_)
        if (appliesTo(n, child) && !n.source.empty() && n.source != "script" && n.source.rfind("llm", 0) != 0)
            out.insert(n.source);
    return out;
}

bool FeedbackBook::repeatsMarked(const std::string& text, const std::string& child) const {
    if (words(text).size() < 3) return false;  // "Да!" is not a repeat of anything
    for (const auto& n : notes_)
        if (appliesTo(n, child) && wordOverlap(text, n.line) >= 0.7) return true;
    return false;
}

std::string FeedbackBook::serialize() const {
    std::ostringstream o;
    o << "version=1\n";
    // note=day|child|reason|lang|band|active|source|line|note|better
    for (const auto& n : notes_)
        o << "note=" << n.day << "|" << n.child << "|" << toString(n.reason) << "|" << toString(n.lang) << "|"
          << n.band << "|" << (n.active ? 1 : 0) << "|" << n.source << "|" << n.line << "|" << n.note << "|"
          << n.better << "\n";
    return o.str();
}

FeedbackBook FeedbackBook::parse(const std::string& text) {
    FeedbackBook b;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("note=", 0) != 0) continue;
        const auto f = split(line.substr(5), '|');
        if (f.size() < 10) continue;
        FeedbackNote n;
        n.day = f[0];
        n.child = f[1];
        parseMarkReason(f[2], n.reason);
        parseLang(f[3], n.lang);
        n.band = f[4];
        n.active = f[5] != "0";
        n.source = f[6];
        n.line = f[7];
        n.note = f[8];
        n.better = f[9];
        if (!n.line.empty()) b.notes_.push_back(n);
    }
    return b;
}

}  // namespace toy::brain
