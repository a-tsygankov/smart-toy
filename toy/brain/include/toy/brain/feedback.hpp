// Grown-up marks on what the toy said (ADR 0003, part 2).
//
// A grown-up marks one of the toy's lines as wrong for the child (in the
// simulator now, in the parent app over P01 `feedback.add` later), with a
// reason, an optional note and an optional better line. The brain keeps the
// marks as notes (`brain.feedback` in storage, apart from the profile, so
// "start over" keeps them) and uses them three ways:
//
//  - F1 rules: the notes go into the LLM prompt as rules a grown-up gave.
//  - F3 examples: a better line becomes "instead of X say Y".
//  - F2 block: a marked built-in joke or riddle is never picked again, and a
//    model reply that repeats a marked line is dropped (scripted line used).
//
// Notes can only make the toy stricter: they never lift a safety rule.
// Scope (owner's choice): rude, scary, not funny, wrong fact and other apply
// to every child in the family; too hard, too easy and wrong for age apply
// to the child the line was said to.
#pragma once

#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "toy/brain/text.hpp"

namespace toy::brain {

enum class MarkReason : uint8_t { TooHard, TooEasy, Scary, Rude, NotFunny, WrongForAge, WrongFact, Other };

// "too_hard", "too_easy", "scary", "rude", "not_funny", "wrong_for_age", "wrong_fact", "other"
const char* toString(MarkReason r);
bool parseMarkReason(const std::string& s, MarkReason& out);
const std::vector<MarkReason>& allMarkReasons();
// Short words for a list or a menu: "too hard", "scary"...
const char* describe(MarkReason r);
// Whether a mark for this reason applies to the whole family by default.
bool familyWide(MarkReason r);

// What the toy said, and where the words came from.
struct SaidLine {
    std::string text;
    Lang lang = Lang::Ru;
    // "joke.ru.3", "riddle.en.7", "animal.ru.2" (built-in items), "llm:groq/…"
    // (a model's words), "script" (the toy's own lines).
    std::string source;
};

struct FeedbackNote {
    std::string day;        // "2026-12-14"
    std::string child;      // the child it applies to; "" = every child in the family
    MarkReason reason = MarkReason::Other;
    std::string line;       // what the toy said
    std::string source;     // SaidLine::source
    std::string note;       // the grown-up's words (may be empty)
    std::string better;     // a better line (may be empty)
    Lang lang = Lang::Ru;
    std::string band;       // the age band it was said in ("5-6")
    bool active = true;
};

class FeedbackBook {
public:
    static constexpr size_t kMaxNotes = 100;
    // The longest note and better line, in characters. The forms that take
    // them count up to this and stop, so nothing is cut without being seen.
    static constexpr size_t kMaxNoteChars = 500;
    // How much of each goes into the LLM prompt (kept small: free quotas).
    static constexpr size_t kPromptNoteChars = 300;
    // How many notes go into one prompt (newest first).
    static constexpr size_t kPromptNotes = 12;

    // Adds a mark on a line said to `child`; the scope follows the reason
    // unless `familyScope` says otherwise. The texts are cleaned (one line,
    // capped). Returns the stored note, or nullopt if there is nothing to mark.
    std::optional<FeedbackNote> mark(const SaidLine& said, MarkReason reason, const std::string& child,
                                     const std::string& note, const std::string& better, const std::string& band,
                                     const std::string& day, std::optional<bool> familyScope = std::nullopt);

    const std::vector<FeedbackNote>& notes() const { return notes_; }
    std::vector<FeedbackNote>& notes() { return notes_; }
    bool empty() const { return notes_.empty(); }

    // Active notes that apply to this child, newest first, at most `limit`.
    std::vector<FeedbackNote> forChild(const std::string& child, size_t limit = kPromptNotes) const;
    // Built-in item ids the child must not hear again.
    std::set<std::string> blockedItems(const std::string& child) const;
    // The text is (nearly) a line a grown-up marked for this child.
    bool repeatsMarked(const std::string& text, const std::string& child) const;

    // Line-based text: one "note=" line per note, fields joined by '|'.
    std::string serialize() const;
    static FeedbackBook parse(const std::string& text);

private:
    std::vector<FeedbackNote> notes_;  // oldest first
};

// Share of the shorter text's words found in the other (0..1).
double wordOverlap(const std::string& a, const std::string& b);

}  // namespace toy::brain
