// Maths practice that remembers (ADR 0018): how a child's sums went, and which
// hard ones come back when. Plain counts and fixed gaps between repeats; nothing
// here judges the child, and none of it is sent to a model.
#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace toy::brain {

// One sum: 12+9, 12-9, 7x4, 28:4 (always without a remainder).
struct Sum {
    char op = 0;  // '+', '-', 'x', ':'; 0: none
    int a = 0, b = 0;

    int answer() const { return op == '-' ? a - b : op == 'x' ? a * b : op == ':' ? a / b : a + b; }
    std::string key() const;  // "7x4"
    static std::optional<Sum> parse(const std::string& key);
    // 7x4 and 4x7 are the same thing to learn.
    bool same(const Sum& o) const {
        return op == o.op && ((a == o.a && b == o.b) || ((op == '+' || op == 'x') && a == o.b && b == o.a));
    }
};

// Alone: right at the first try. Helped: right after a hint or a second try.
// Told: the toy said the answer.
enum class SumOutcome { Alone, Helped, Told };

struct HardSum {
    Sum sum;
    int stage = 0;     // how many repeats in a row went well
    std::string due;   // "2026-12-25": when it may come back
    std::string last;  // the day it was last asked
};

// Counts of one month and one kind of sum.
struct MathsMonth {
    std::string month;  // "2026-12"
    char op = 0;
    int alone = 0, helped = 0, told = 0;
};

// "2026-12-24" and 7 -> "2026-12-31"; "" if the day is unreadable.
std::string addDays(const std::string& day, int days);

struct Practice {
    bool on = true;  // a grown-up can switch it off: nothing is noted or repeated
    // Homework (ADR 0021): when hints do not help, the toy says the answer. A
    // grown-up can switch that off.
    bool tellAnswers = true;
    std::vector<HardSum> hard;
    std::vector<MathsMonth> months;

    static constexpr size_t kMaxHard = 60;
    static constexpr int kKeepDays = 365;    // hard sums not asked for so long are dropped
    static constexpr int kKeepMonths = 12;   // this month and the eleven before

    // Notes how a sum went. Without a readable day nothing is noted.
    void record(const Sum& s, SumOutcome o, const std::string& today);
    // The hard sum waiting longest, among those that fit.
    std::optional<Sum> due(const std::string& today, const std::function<bool(const Sum&)>& fits) const;
    // Drops what is too old. True if anything went.
    bool expire(const std::string& today);
    // Adding and taking away go well: at least 20 alone, and four out of five.
    bool readyForMore() const;

    // Lines of the profile (profile.cpp): sum=, maths=, practice=, homework=.
    std::string serialize() const;
    // False if the key is not one of these. A broken value is dropped.
    bool read(const std::string& key, const std::string& value);
};

}  // namespace toy::brain
