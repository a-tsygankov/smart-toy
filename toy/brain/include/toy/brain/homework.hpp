// Homework sums (ADR 0021): a sum the child says aloud, read into numbers, the
// right answer worked out in whole numbers and fractions, and hints that lead to
// it step by step. No model takes part. The dialogue is companion_homework.cpp.
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>

#include "toy/brain/practice.hpp"
#include "toy/brain/text.hpp"

namespace toy::brain {

// A whole number (d = 1) or a fraction, kept as it was said: 2/4 stays 2/4.
struct Ratio {
    int64_t n = 0, d = 1;
    bool equals(const Ratio& o) const { return n * o.d == o.n * d; }
    bool lessThan(const Ratio& o) const { return n * o.d < o.n * d; }
    Ratio reduced() const;
};

// The child's answer: "28", "семь и три в остатке", "три четверти".
struct WorkAnswer {
    Ratio value;
    std::optional<int> remainder;
};
std::optional<WorkAnswer> parseWorkAnswer(const std::string& utterance);

struct Exercise {
    char op = 0;  // '+', '-', 'x', ':'; 0: none
    Ratio a, b;

    static constexpr int kMaxNumber = 1000;     // the biggest number in a sum
    static constexpr int kMaxDenominator = 12;  // the smallest parts in a sum

    bool whole() const { return a.d == 1 && b.d == 1; }
    // Dividing whole numbers gives a whole number and what is left over.
    Ratio value() const;
    int remainder() const { return op == ':' && whole() ? static_cast<int>(a.n % b.n) : 0; }
    bool right(const WorkAnswer& w) const;
    bool same(const Exercise& o) const;
    std::string key() const;  // "7x4", "3/4+1/4"
    static std::optional<Exercise> parse(const std::string& key);
    // Something the toy can work with: not 5 - 7, not 6 : 0.
    bool possible() const;
    // Small enough to do in the head, so it may come back in the sums game.
    std::optional<Sum> forPractice() const;

    std::string say(Lang lang) const;      // "7 умножить на 4"
    std::string caption() const;           // "7 x 4 = ?"
    std::string sayAnswer(Lang lang) const;  // "28", "4, остаток 3", "одна вторая"
    // First what to do, then everything but the last step. Neither says the answer.
    std::string idea(Lang lang) const;
    std::string almost(Lang lang) const;
    // Another sum done the same way. next(n) gives 0..n-1.
    std::optional<Exercise> similar(const std::function<uint32_t(uint32_t)>& next) const;
};

std::string sayRatio(const Ratio& r, Lang lang);  // "28", "3 четвёртых"

// What was found in the child's words.
struct HeardExercise {
    std::optional<Exercise> exercise;
    std::optional<WorkAnswer> answer;  // said along with it: "семь на четыре будет 28"
    bool several = false;   // "5 плюс 3 минус 2": more than one step
    bool noSign = false;    // numbers, and nothing to do with them
    bool decimals = false;  // 3,5
    bool tooBig = false;
};
HeardExercise hearExercise(const std::string& utterance);

// "Помоги с домашкой по математике", "не могу решить пример".
bool asksHomeworkHelp(const std::string& utterance);
// Homework that is not maths: "по русскому", "reading".
bool otherSubject(const std::string& utterance);
// "Сколько будет", "how much is".
bool asksResult(const std::string& utterance);
// "Не понимаю", "I don't get it": a hint is wanted.
bool asksForExplaining(const std::string& utterance);
// Whether any number in the text is this one.
bool saysNumber(const std::string& text, const Ratio& r);

}  // namespace toy::brain
