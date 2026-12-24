#include "toy/brain/homework.hpp"

#include <algorithm>
#include <cstdlib>
#include <numeric>
#include <vector>

#include "toy/brain/nlu.hpp"

namespace toy::brain {
namespace {

using Words = std::vector<std::string>;

std::string t(Lang l, const std::string& ru, const std::string& en) { return l == Lang::Ru ? ru : en; }
std::string str(int64_t v) { return std::to_string(v); }

bool in(const std::string& w, std::initializer_list<const char*> list) {
    return std::any_of(list.begin(), list.end(), [&](const char* s) { return w == s; });
}
bool starts(const std::string& w, std::initializer_list<const char*> stems) {
    return std::any_of(stems.begin(), stems.end(), [&](const char* s) { return w.rfind(s, 0) == 0; });
}
bool anyStarts(const Words& ws, std::initializer_list<const char*> stems) {
    return std::any_of(ws.begin(), ws.end(), [&](const std::string& w) { return starts(w, stems); });
}
bool phrase(const Words& ws, std::initializer_list<const char*> phrases) {
    std::string j = " ";
    for (const auto& w : ws) j += w + " ";
    return std::any_of(phrases.begin(), phrases.end(),
                       [&](const char* p) { return j.find(std::string(" ") + p + " ") != std::string::npos; });
}

// Speech recognition writes "7 × 4 = 28" and "3/4" as well as words: the signs
// become words, so that both are read the same way.
struct Text {
    Words ws;
    std::vector<SpokenNumber> numbers;
    bool decimals = false;
};
Text readText(const std::string& utterance) {
    const std::u32string u = toU32(matchKey(utterance));
    auto digit = [&](size_t i) { return i < u.size() && u[i] >= U'0' && u[i] <= U'9'; };
    auto near = [&](size_t i, int step) {  // the first sign that is not a space
        size_t k = i + static_cast<size_t>(step);
        while (k < u.size() && u[k] == U' ') k += static_cast<size_t>(step);
        return k;
    };
    Text out;
    std::u32string s;
    auto put = [&s](const char* w) { s += U' ' + toU32(w) + U' '; };
    for (size_t i = 0; i < u.size(); ++i) {
        const char32_t c = u[i];
        const bool between = i > 0 && digit(near(i, -1)) && digit(near(i, 1));
        if (c == U'×' || c == U'·' || c == U'*' || ((c == U'x' || c == U'х') && between)) put("умножить");
        else if (c == U'+') put("плюс");
        else if ((c == U'-' || c == U'−' || c == U'–' || c == U'—') && between) put("минус");
        else if (c == U'÷' || (c == U':' && between)) put("разделить");
        else if (c == U'/' && between) put("slash");
        else if (c == U'=') put("будет");
        else if (c == U'½') put("1 slash 2");
        else if (c == U'¼') put("1 slash 4");
        else if (c == U'¾') put("3 slash 4");
        else {
            if ((c == U',' || c == U'.') && i > 0 && digit(i - 1) && digit(i + 1)) out.decimals = true;
            s.push_back(c);
        }
    }
    out.ws = words(toUtf8(s));
    out.numbers = spokenNumbers(out.ws);
    return out;
}

// "четвёртая", "четвёртых", "четверть", "quarters" -> 4; 0 for other words.
int partName(const std::string& w) {
    static const std::pair<const char*, int> kNouns[] = {
        {"половина", 2}, {"половину", 2}, {"половины", 2}, {"половиной", 2}, {"треть", 3}, {"трети", 3}, {"третей", 3},
        {"четверть", 4}, {"четверти", 4}, {"четвертей", 4}, {"half", 2}, {"halves", 2}, {"third", 3}, {"thirds", 3},
        {"quarter", 4}, {"quarters", 4}, {"fourth", 4}, {"fourths", 4}, {"fifth", 5}, {"fifths", 5}, {"sixth", 6},
        {"sixths", 6}, {"seventh", 7}, {"sevenths", 7}, {"eighth", 8}, {"eighths", 8}, {"ninth", 9}, {"ninths", 9},
        {"tenth", 10}, {"tenths", 10}, {"eleventh", 11}, {"elevenths", 11}, {"twelfth", 12}, {"twelfths", 12},
        {"fifteenth", 15}, {"fifteenths", 15}, {"twentieth", 20}, {"twentieths", 20}, {"thirtieth", 30}, {"thirtieths", 30}};
    for (const auto& [name, d] : kNouns)
        if (w == name) return d;
    static const std::pair<const char*, int> kStems[] = {
        {"перв", 1}, {"втор", 2}, {"трет", 3}, {"четверт", 4}, {"пят", 5}, {"шест", 6}, {"седьм", 7}, {"восьм", 8}, {"девят", 9},
        {"десят", 10}, {"одиннадцат", 11}, {"двенадцат", 12}, {"тринадцат", 13}, {"четырнадцат", 14}, {"пятнадцат", 15},
        {"шестнадцат", 16}, {"семнадцат", 17}, {"восемнадцат", 18}, {"девятнадцат", 19}, {"двадцат", 20}, {"тридцат", 30},
        {"сороков", 40}, {"пятидесят", 50}, {"шестидесят", 60}, {"семидесят", 70}, {"восьмидесят", 80}, {"девяност", 90},
        {"сот", 100}};
    for (const auto& [stem, d] : kStems) {
        const std::string k = stem;
        if (w.rfind(k, 0) == 0 && in(w.substr(k.size()), {"ая", "ых", "ые", "ую", "ой", "ыми", "ья", "ьих", "ьи", "ью", "ьей"}))
            return d;
    }
    return 0;
}
bool partAlone(const std::string& w) {
    return in(w, {"половина", "половину", "половины", "треть", "четверть", "четверти", "half", "third", "quarter"});
}

struct Operand {
    Ratio v;
    size_t from, to;
};

// The numbers and fractions said, in order.
std::vector<Operand> operands(const Text& x) {
    const Words& ws = x.ws;
    std::vector<Operand> out;
    auto add = [&](Operand o) {
        // "Одна целая и одна четвёртая", "one and a quarter".
        if (o.v.d > 1 && !out.empty() && out.back().v.d == 1) {
            size_t at = out.back().to;
            const bool wholes = at < ws.size() && starts(ws[at], {"цел"});
            if (wholes) ++at;
            const bool linked = at < o.from && in(ws[at], {"и", "and"});
            const bool english = linked && ws[at] == "and";
            if (linked) ++at;
            if (english && at + 1 == o.from && ws[at] == "a") ++at;
            if (at == o.from && (wholes || english)) {
                o.v.n += out.back().v.n * o.v.d;
                o.from = out.back().from;
                out.pop_back();
            }
        }
        out.push_back(o);
    };
    size_t k = 0;
    for (size_t i = 0; i < ws.size();) {
        while (k < x.numbers.size() && x.numbers[k].from < i) ++k;
        if (k >= x.numbers.size() || x.numbers[k].from != i) {
            if (partAlone(ws[i])) add({{1, partName(ws[i])}, i, i + 1});
            ++i;
            continue;
        }
        const SpokenNumber& n = x.numbers[k];
        Operand o{{n.value, 1}, n.from, n.to};
        const SpokenNumber* next = k + 1 < x.numbers.size() ? &x.numbers[k + 1] : nullptr;
        if (n.to < ws.size() && ws[n.to] == "slash" && next && next->from == n.to + 1) {
            if (next->value > n.value && next->value <= 100) o = {{n.value, next->value}, n.from, next->to};
        } else if (n.to < ws.size() && partName(ws[n.to]) > 1) {
            o = {{n.value, partName(ws[n.to])}, n.from, n.to + 1};
        } else if (next && next->from == n.to && next->value >= 20 && next->value < 100 && next->value % 10 == 0 &&
                   next->to < ws.size() && partName(ws[next->to]) && partName(ws[next->to]) < 10) {
            o = {{n.value, next->value + partName(ws[next->to])}, n.from, next->to + 1};  // "семь двадцать четвёртых"
        }
        add(o);
        i = o.to;
    }
    return out;
}

struct Sign {
    char op;
    size_t from, to;
};
// "семью восемь", "дважды два".
int timesWord(const std::string& w) {
    static const std::pair<const char*, int> k[] = {{"дважды", 2}, {"трижды", 3}, {"четырежды", 4}, {"пятью", 5}, {"шестью", 6},
                                                    {"семью", 7}, {"восемью", 8}, {"девятью", 9}};
    for (const auto& [name, n] : k)
        if (w == name) return n;
    return 0;
}

std::vector<Sign> signs(const Words& ws) {
    std::vector<Sign> out;
    for (size_t i = 0; i < ws.size(); ++i) {
        const std::string& w = ws[i];
        char op = 0;
        if (in(w, {"плюс", "plus", "add", "added"}) || starts(w, {"прибав", "сложи", "сумм"})) op = '+';
        else if (in(w, {"минус", "minus", "subtract", "difference"}) ||
                 starts(w, {"отним", "отнят", "вычест", "вычт", "вычит", "разност"}))
            op = '-';
        else if (in(w, {"times", "x", "х"}) || starts(w, {"умнож", "произведени", "multipl"})) op = 'x';
        else if (in(w, {"slash"}) || starts(w, {"раздел", "делит", "подел", "делен", "дели", "divid", "частное"})) op = ':';
        size_t to = i + 1;
        if (w == "take" && i + 1 < ws.size() && ws[i + 1] == "away") {
            op = '-';
            ++to;
        }
        if (!op) continue;
        out.push_back({op, i, to});
        i = to - 1;
    }
    return out;
}

bool isLink(const std::string& w) { return in(w, {"на", "by", "to", "и", "and", "с", "со", "к", "из", "от", "from", "with"}); }

std::vector<int> stepsOf(int a, int b, char op) {
    if (b >= 10) {
        std::vector<int> parts;
        for (int place = 100; place >= 1; place /= 10)
            if (const int v = b / place % 10 * place; v) parts.push_back(v);
        if (b >= 1000) parts.insert(parts.begin(), b / 1000 * 1000);
        if (parts.size() == 1 && b > 10) {  // 30 is 20 and 10
            const int unit = b >= 100 ? 100 : 10;
            if (b > unit) parts = {b - unit, unit};
        }
        return parts;
    }
    const int ones = a % 10;
    if (op == '+' && a > 10 && ones && ones + b > 10) return {10 - ones, b - (10 - ones)};
    if (op == '-' && a > 10 && ones && b > ones) return {ones, b - ones};
    if (b > 1) return {b - 1, 1};
    return {b};
}

std::string ruTimes(int64_t n) {
    const int64_t two = n % 100, one = n % 10;
    return one >= 2 && one <= 4 && (two < 12 || two > 14) ? " раза" : " раз";
}
std::string nTimes(int64_t n, Lang l) { return str(n) + t(l, ruTimes(n), n == 1 ? " time" : " times"); }

// "20, потом 8" with the list's own link word.
std::string inTurn(const std::vector<int>& parts, Lang l) {
    std::string s;
    for (size_t i = 0; i < parts.size(); ++i) s += (i ? t(l, ", потом ", ", then ") : "") + str(parts[i]);
    return s;
}

int64_t lcm(int64_t a, int64_t b) { return a / std::gcd(a, b) * b; }

}  // namespace

Ratio Ratio::reduced() const {
    const int64_t g = std::gcd(n, d);
    return g ? Ratio{n / g, d / g} : *this;
}

std::string sayRatio(const Ratio& r, Lang lang) {
    if (r.d == 1) return str(r.n);
    if (lang == Lang::En) {
        static const char* const k[] = {"half", "third", "quarter", "fifth", "sixth", "seventh", "eighth", "ninth", "tenth",
                                        "eleventh", "twelfth"};
        if (r.d > 12) return str(r.n) + " over " + str(r.d);
        return str(r.n) + " " + (r.d == 2 && r.n != 1 ? "halves" : std::string(k[r.d - 2]) + (r.n == 1 ? "" : "s"));
    }
    static const char* const kOnes[] = {"перв", "втор", "трет", "четвёрт", "пят", "шест", "седьм", "восьм", "девят",
                                        "десят", "одиннадцат", "двенадцат", "тринадцат", "четырнадцат", "пятнадцат",
                                        "шестнадцат", "семнадцат", "восемнадцат", "девятнадцат"};
    static const char* const kTens[] = {"двадцат", "тридцат", "сороков", "пятидесят", "шестидесят", "семидесят",
                                        "восьмидесят", "девяност"};
    static const char* const kTensPlain[] = {"двадцать", "тридцать", "сорок", "пятьдесят", "шестьдесят", "семьдесят",
                                             "восемьдесят", "девяносто"};
    const bool one = r.n % 10 == 1 && r.n % 100 != 11;
    std::string name;
    int64_t d = r.d;
    if (d > 100) {
        if (d >= 200) return str(r.n) + " делить на " + str(d);
        name = "сто ";
        d -= 100;
    }
    if (d == 100) name += "сот";
    else if (d >= 20 && d % 10 == 0) name += kTens[d / 10 - 2];
    else if (d > 20) name += std::string(kTensPlain[d / 10 - 2]) + " " + kOnes[d % 10 - 1];
    else name += kOnes[d - 1];
    const bool third = d % 10 == 3 && d != 13;
    name += third ? (one ? "ья" : "ьих") : (one ? "ая" : "ых");
    return (r.n == 1 ? "одна" : r.n == 2 ? "две" : str(r.n)) + " " + name;
}

Ratio Exercise::value() const {
    switch (op) {
        case '+': return whole() ? Ratio{a.n + b.n, 1} : Ratio{a.n * b.d + b.n * a.d, a.d * b.d}.reduced();
        case '-': return whole() ? Ratio{a.n - b.n, 1} : Ratio{a.n * b.d - b.n * a.d, a.d * b.d}.reduced();
        case 'x': return whole() ? Ratio{a.n * b.n, 1} : Ratio{a.n * b.n, a.d * b.d}.reduced();
        case ':': return whole() ? Ratio{a.n / b.n, 1} : Ratio{a.n * b.d, a.d * b.n}.reduced();
        default: return {};
    }
}

bool Exercise::right(const WorkAnswer& w) const {
    if (const int left = remainder()) {
        if (w.remainder) return w.value.equals(value()) && *w.remainder == left;
        return w.value.d > 1 && w.value.equals({a.n, b.n});  // "три четверти" for 3 : 4
    }
    return w.value.equals(value()) && w.remainder.value_or(0) == 0;
}

bool Exercise::same(const Exercise& o) const {
    return op == o.op && ((a.equals(o.a) && b.equals(o.b)) || ((op == '+' || op == 'x') && a.equals(o.b) && b.equals(o.a)));
}

bool Exercise::possible() const {
    if (!op || a.n < 0 || b.n < 0 || a.d < 1 || b.d < 1) return false;
    if (op == '-' && a.lessThan(b)) return false;
    if (op == ':' && b.n == 0) return false;
    return true;
}

namespace {
std::string ratioKey(const Ratio& r) { return str(r.n) + (r.d == 1 ? "" : "/" + str(r.d)); }
std::optional<Ratio> readRatio(const std::string& s) {
    const size_t bar = s.find('/');
    auto number = [](const std::string& v, int max) -> int {
        if (v.empty() || v.size() > 5 || v.find_first_not_of("0123456789") != std::string::npos) return -1;
        const int n = std::atoi(v.c_str());
        return n <= max ? n : -1;
    };
    const int n = number(s.substr(0, bar), Exercise::kMaxNumber);
    const int d = bar == std::string::npos ? 1 : number(s.substr(bar + 1), Exercise::kMaxDenominator);
    if (n < 0 || d < 1) return std::nullopt;
    return Ratio{n, d};
}
}  // namespace

std::string Exercise::key() const { return op ? ratioKey(a) + op + ratioKey(b) : ""; }

std::optional<Exercise> Exercise::parse(const std::string& key) {
    const size_t at = key.find_first_of("+-x:");
    if (at == std::string::npos) return std::nullopt;
    const auto x = readRatio(key.substr(0, at)), y = readRatio(key.substr(at + 1));
    if (!x || !y) return std::nullopt;
    const Exercise e{key[at], *x, *y};
    return e.possible() ? std::optional<Exercise>(e) : std::nullopt;
}

std::optional<Sum> Exercise::forPractice() const {
    if (!whole() || !possible() || remainder()) return std::nullopt;
    const int x = static_cast<int>(a.n), y = static_cast<int>(b.n);
    auto table = [](int64_t v) { return v >= 2 && v <= 10; };
    const bool fits = op == 'x' ? table(x) && table(y) : op == ':' ? table(y) && table(x / y) : op == '+' ? x + y <= 100 : x <= 100;
    if (!fits || (op != 'x' && op != ':' && (x == 0 || y == 0))) return std::nullopt;
    return Sum{op, x, y};
}

std::string Exercise::say(Lang lang) const {
    const std::string sign = op == '+' ? t(lang, " плюс ", " plus ")
                             : op == '-' ? t(lang, " минус ", " minus ")
                             : op == 'x' ? t(lang, " умножить на ", " times ")
                                         : t(lang, " разделить на ", " divided by ");
    return sayRatio(a, lang) + sign + sayRatio(b, lang);
}

std::string Exercise::caption() const {
    return ratioKey(a) + (op == 'x' ? " x " : std::string(" ") + op + " ") + ratioKey(b) + " = ?";
}

std::string Exercise::sayAnswer(Lang lang) const {
    std::string s = sayRatio(value(), lang);
    if (const int left = remainder()) s += t(lang, ", остаток ", ", remainder ") + str(left);
    return s;
}

std::string Exercise::idea(Lang l) const {
    if (!whole()) {
        if (op == 'x') return t(l, "Верхнее число умножь на верхнее, а нижнее на нижнее.", "Multiply the top numbers, then the bottom numbers.");
        if (op == ':') return t(l, "Переверни вторую дробь и умножь.", "Turn the second fraction upside down and multiply.");
        if (a.d == b.d)
            return op == '+' ? t(l, "Нижние числа одинаковые, их не трогай. Сложи только верхние.",
                                 "The bottom numbers match, so leave them. Add only the top ones.")
                             : t(l, "Нижние числа одинаковые, их не трогай. Вычти только верхние.",
                                 "The bottom numbers match, so leave them. Take away only the top ones.");
        return t(l, "Сначала сделай нижние числа одинаковыми. Подойдёт ", "First make the bottom numbers the same. Try ") +
               str(lcm(a.d, b.d)) + ".";
    }
    int64_t x = a.n, y = b.n;
    if (op == '+' || op == '-') {
        std::string lead;
        if (op == '+' && x < y) {
            std::swap(x, y);
            lead = t(l, "Удобнее начать с большего: ", "It's easier to start with the bigger one: ") + str(x) + ". ";
        }
        if (y == 0) return t(l, "Ноль ничего не меняет.", "Zero changes nothing.");
        const auto parts = stepsOf(static_cast<int>(x), static_cast<int>(y), op);
        const bool add = op == '+';
        if (y < 10 && (parts.size() == 1 || parts[1] == 1) && parts[0] == (y > 1 ? y - 1 : y))
            return lead + (add ? t(l, "Прибавляй по одному. Можно на пальцах.", "Count up one by one. Fingers are fine.")
                               : t(l, "Отнимай по одному. Можно на пальцах.", "Count back one by one. Fingers are fine."));
        if (y < 10)
            return lead + (add ? t(l, "Сначала дойди до круглого числа: прибавь ", "First get to a round number: add ")
                               : t(l, "Сначала дойди до круглого числа: отними ", "First get to a round number: take away ")) +
                   inTurn(parts, l) + ".";
        if (parts.size() == 1) return lead + (add ? t(l, "Прибавь один десяток.", "Add one ten.") : t(l, "Отними один десяток.", "Take away one ten."));
        return lead + (add ? t(l, "Прибавляй по частям: сначала ", "Add it in parts: first ")
                           : t(l, "Отнимай по частям: сначала ", "Take it away in parts: first ")) +
               inTurn(parts, l) + ".";
    }
    if (op == 'x') {
        const int64_t size = std::max(x, y), count = std::min(x, y);
        if (count == 0) return t(l, "Это ноль раз. Сколько тогда всего?", "That is zero times. So how much is there?");
        if (count == 1) return t(l, "Это один раз. Число не меняется.", "That is one time. The number stays the same.");
        if (size == 10 || size == 100 || size == 1000)
            return t(l, "Чтобы умножить на ", "To multiply by ") + str(size) + t(l, ", припиши справа ", ", write ") +
                   (size == 10 ? t(l, "ноль", "a zero") : size == 100 ? t(l, "два нуля", "two zeros") : t(l, "три нуля", "three zeros")) +
                   t(l, ".", " on the right.");
        if (size < 10 || (size <= 12 && count <= 10)) {
            if (count == 2) return t(l, "Это ", "That is ") + str(size) + t(l, " и ещё ", " and another ") + str(size) + ".";
            return t(l, "Это ", "That is ") + nTimes(count, l) + t(l, " по ", " ") + str(size) + t(l, ". Считай по ", ". Count in ") + str(size) +
                   t(l, ": ", "s: ") + str(size) + ", " + str(2 * size) + t(l, " и дальше.", " and so on.");
        }
        const int64_t split = count <= 10 ? size : count, other = count <= 10 ? count : size;
        if (split % 10 == 0)
            return t(l, "Умножь ", "Multiply ") + str(split / 10) + t(l, " на ", " by ") + str(other) +
                   t(l, " и припиши справа ноль.", " and write a zero on the right.");
        return t(l, "Раздели ", "Split ") + str(split) + t(l, " на ", " into ") + str(split - split % 10) + t(l, " и ", " and ") + str(split % 10) +
               t(l, ". Умножь каждую часть на ", ". Multiply each part by ") + str(other) + t(l, " и сложи.", " and add them up.");
    }
    if (y == 1) return t(l, "Если делить на один, число не меняется.", "Dividing by one changes nothing.");
    if (remainder())
        return t(l, "Найди самое большое число до ", "Find the biggest number up to ") + str(x) + t(l, ", которое делится на ", " that divides by ") +
               str(y) + t(l, ". Что останется, то остаток.", ". What is left is the remainder.");
    return t(l, "Подумай: на что умножить ", "Think: what times ") + str(y) + t(l, ", чтобы получилось ", " makes ") + str(x) + "?";
}

std::string Exercise::almost(Lang l) const {
    if (!whole()) {
        auto parts = [&](const Ratio& r, int64_t d) { return Ratio{r.n * (d / r.d), d}; };
        if (op == 'x')
            return t(l, "Сверху ", "On top: ") + str(a.n) + t(l, " умножить на ", " times ") + str(b.n) + t(l, ". Снизу ", ". Below: ") + str(a.d) +
                   t(l, " умножить на ", " times ") + str(b.d) + ".";
        if (op == ':')
            return t(l, "Теперь это ", "Now it is ") + sayRatio(a, l) + t(l, " умножить на ", " times ") + sayRatio(Ratio{b.d, b.n}, l) + ".";
        const int64_t d = lcm(a.d, b.d);
        const Ratio x = parts(a, d), y = parts(b, d);
        auto same = [&](const Ratio& from, const Ratio& to) {
            if (from.d == d) return std::string();
            std::u32string u = toU32(sayRatio(from, l) + t(l, " — это ", " is ") + sayRatio(to, l) + ". ");
            if (u[0] >= U'а' && u[0] <= U'я') u[0] = u[0] - U'а' + U'А';  // starts a sentence
            return toUtf8(u);
        };
        const std::string s = same(a, x) + same(b, y);
        return s + t(l, "Сверху ", "On top: ") + str(x.n) + (op == '+' ? t(l, " плюс ", " plus ") : t(l, " минус ", " minus ")) + str(y.n) +
               t(l, ", снизу остаётся ", ", and below it stays ") + str(d) + ".";
    }
    int64_t x = a.n, y = b.n;
    if (op == '+' || op == '-') {
        if (op == '+' && x < y) std::swap(x, y);
        if (y == 0) return idea(l);
        const auto parts = stepsOf(static_cast<int>(x), static_cast<int>(y), op);
        if (parts.size() == 1) return idea(l);
        std::string s;
        int64_t sum = x;
        for (size_t i = 0; i + 1 < parts.size(); ++i) {
            s += str(sum) + (op == '+' ? t(l, " плюс ", " plus ") : t(l, " минус ", " minus ")) + str(parts[i]);
            sum += op == '+' ? parts[i] : -parts[i];
            s += t(l, " будет ", " is ") + str(sum) + ". ";
        }
        return s + (op == '+' ? t(l, "Осталось прибавить ", "Now add ") : t(l, "Осталось отнять ", "Now take away ")) + str(parts.back()) + ".";
    }
    if (op == 'x') {
        const int64_t size = std::max(x, y), count = std::min(x, y);
        if (count <= 1 || size == 10 || size == 100 || size == 1000) return idea(l);
        if (size < 10 || (size <= 12 && count <= 10)) {
            if (count == 2) return idea(l);
            return nTimes(count - 1, l) + t(l, " по ", " ") + str(size) + t(l, " будет ", " is ") + str(size * (count - 1)) +
                   t(l, ". Прибавь ещё ", ". Add one more ") + str(size) + ".";
        }
        const int64_t split = count <= 10 ? size : count, other = count <= 10 ? count : size;
        if (split % 10 == 0)
            return str(split / 10) + t(l, " умножить на ", " times ") + str(other) + t(l, " будет ", " is ") + str(split / 10 * other) +
                   t(l, ". Осталось приписать ноль.", ". Now write the zero.");
        const int64_t tens = split - split % 10, ones = split % 10;
        return str(tens) + t(l, " умножить на ", " times ") + str(other) + t(l, " будет ", " is ") + str(tens * other) + ". " + str(ones) +
               t(l, " умножить на ", " times ") + str(other) + t(l, " будет ", " is ") + str(ones * other) + t(l, ". Осталось сложить.", ". Now add them up.");
    }
    const int64_t q = x / y;
    if (y == 1) return idea(l);
    if (q == 0) return str(y) + t(l, " не помещается в ", " does not fit into ") + str(x) + t(l, " ни разу. Всё число остаётся.", " at all. The whole number is left.");
    if (q > 10 && x % (10 * y) == 0)
        return t(l, "Раздели ", "Divide ") + str(x / 10) + t(l, " на ", " by ") + str(y) + t(l, " и припиши справа ноль.", " and write a zero on the right.");
    const int64_t tens = (q - 1) / 10 * 10;
    if (tens)
        return nTimes(tens, l) + t(l, " по ", " ") + str(y) + t(l, " — это ", " is ") + str(tens * y) + t(l, ". Осталось ", ". That leaves ") + str(x - tens * y) +
               t(l, ". Сколько раз там ещё помещается ", ". How many more times does ") + str(y) + t(l, "?", " fit?");
    if (remainder())
        return nTimes(q, l) + t(l, " по ", " ") + str(y) + t(l, " — это ", " is ") + str(q * y) + t(l, ". Сколько осталось до ", ". How much is left to get to ") +
               str(x) + "?";
    if (q == 1) return t(l, "Сколько раз ", "How many times does ") + str(y) + t(l, " помещается в ", " fit into ") + str(x) + "?";
    return nTimes(q - 1, l) + t(l, " по ", " ") + str(y) + t(l, " — это ", " is ") + str((q - 1) * y) + t(l, ". До ", ". To get to ") + str(x) +
           t(l, " не хватает ещё ", " you need one more ") + str(y) + ".";
}

std::optional<Exercise> Exercise::similar(const std::function<uint32_t(uint32_t)>& next) const {
    auto near = [&](int64_t v, int by) { return v + static_cast<int64_t>(next(static_cast<uint32_t>(2 * by + 1))) - by; };
    auto cls = [](int64_t v) { return v >= 100 ? 3 : v >= 10 ? 2 : 1; };
    for (int i = 0; i < 80; ++i) {
        Exercise e{op, a, b};
        if (!whole()) {
            for (Ratio* r : {&e.a, &e.b})
                if (r->d > 1) r->n = 1 + static_cast<int64_t>(next(static_cast<uint32_t>(r->d - 1)));
            // Halves leave little to choose from: other parts then.
            if (i > 20)
                for (Ratio* r : {&e.a, &e.b})
                    if (r->d > 1) {
                        const bool shared = a.d == b.d;
                        r->d = std::clamp<int64_t>(shared ? a.d + 1 + i % 3 : near(r->d, 2), 2, kMaxDenominator);
                        r->n = 1 + static_cast<int64_t>(next(static_cast<uint32_t>(r->d - 1)));
                    }
            if ((a.d == b.d) != (e.a.d == e.b.d)) continue;
        } else if (op == ':') {
            const int64_t q = near(a.n / b.n, 2);
            e.b.n = near(b.n, 2);
            if (e.b.n < 2 || q < 1 || cls(e.b.n) != cls(b.n)) continue;
            const int64_t left = remainder() ? 1 + static_cast<int64_t>(next(static_cast<uint32_t>(e.b.n - 1))) : 0;
            e.a.n = q * e.b.n + left;
        } else {
            e.a.n = near(a.n, 4);
            e.b.n = near(b.n, op == 'x' ? 2 : 4);
            if (cls(std::max<int64_t>(e.a.n, 0)) != cls(a.n) || cls(std::max<int64_t>(e.b.n, 0)) != cls(b.n)) continue;
            if (op == 'x' && (e.a.n < 2 || e.b.n < 2)) continue;
            if (op != 'x' && (e.a.n < 1 || e.b.n < 1)) continue;
            // As hard as this one, and not its neighbour.
            if (op == 'x' && std::min(a.n, b.n) > 2 && std::min(e.a.n, e.b.n) < 3) continue;
            if (i < 60 && (e.a.n == a.n || e.b.n == b.n)) continue;
            if (op != 'x' && stepsOf(static_cast<int>(e.a.n), static_cast<int>(e.b.n), op).size() !=
                                 stepsOf(static_cast<int>(a.n), static_cast<int>(b.n), op).size())
                continue;
        }
        if (!e.possible() || e.a.n > kMaxNumber || e.b.n > kMaxNumber || e.same(*this)) continue;
        const Ratio v = e.value();
        // Not the same answer, and nothing that comes to zero.
        if (v.equals(value()) || (v.n == 0 && op != ':')) continue;
        return e;
    }
    return std::nullopt;
}

HeardExercise hearExercise(const std::string& utterance) {
    HeardExercise h;
    const Text x = readText(utterance);
    const Words& ws = x.ws;
    h.decimals = x.decimals;
    const auto os = operands(x);
    auto found = signs(ws);
    // A fraction's bar was read with its number.
    found.erase(std::remove_if(found.begin(), found.end(),
                               [&](const Sign& s) {
                                   return std::any_of(os.begin(), os.end(), [&](const Operand& o) { return s.from > o.from && s.from < o.to; });
                               }),
                found.end());

    struct Hit {
        Exercise e;
        size_t from, to;
    };
    std::vector<Hit> hits;
    for (const Sign& s : found) {
        const Operand *left = nullptr, *before = nullptr, *right = nullptr, *after = nullptr;
        for (const auto& o : os) {
            if (o.to <= s.from) {
                before = left;
                left = &o;
            } else if (o.from >= s.to) {
                if (!right) right = &o;
                else if (!after) after = &o;
            }
        }
        // At most one word may stand between ("7 яблок плюс 3").
        const bool nearLeft = left && left->to + 1 >= s.from;
        const bool nearRight = right && right->from <= s.to + 1 + (right->from > 0 && ws[right->from - 1] == "число" ? 1 : 0);
        auto linked = [&](const Operand* p, const Operand* q) { return p && q && p->to + 1 == q->from && isLink(ws[p->to]); };
        auto between = [&](const Operand* p, const Operand* q, size_t from, size_t to) {
            const std::string& w = ws[p->to];
            const bool turned = s.op == '-' && in(w, {"из", "от", "from"});  // "вычесть 5 из 12"
            hits.push_back({turned ? Exercise{s.op, q->v, p->v} : Exercise{s.op, p->v, q->v}, from, to});
        };
        if (nearLeft && nearRight) hits.push_back({{s.op, left->v, right->v}, left->from, right->to});
        else if (nearRight && linked(right, after)) between(right, after, s.from, after->to);
        else if (nearLeft && linked(before, left)) between(before, left, before->from, s.to);  // "28 на 7 разделить"
    }
    if (found.empty())
        for (size_t i = 0; i < ws.size(); ++i) {
            if (const int n = timesWord(ws[i])) {
                for (const auto& o : os)
                    if (o.from == i + 1) hits.push_back({{'x', {n, 1}, o.v}, i, o.to});
            } else if (ws[i] == "на") {
                for (size_t k = 1; k < os.size(); ++k)
                    if (os[k - 1].to == i && os[k].from == i + 1) hits.push_back({{'x', os[k - 1].v, os[k].v}, os[k - 1].from, os[k].to});
            }
        }
    if (hits.empty()) {
        h.noSign = found.empty() && os.size() >= 2;
        return h;
    }
    Hit hit = hits.front();
    for (size_t i = 1; i < hits.size(); ++i) {
        if (hits[i].e.same(hit.e)) continue;
        // "Семь на четыре, нет, семь на пять": the last one counts.
        bool corrected = false;
        for (size_t k = hits[i - 1].to; k < hits[i].from; ++k)
            corrected = corrected || in(ws[k], {"нет", "ой", "точнее", "вернее", "no", "not", "oops", "sorry"});
        if (!corrected) {
            h.several = true;
            return h;
        }
        hit = hits[i];
    }
    const auto big = [](const Ratio& r) { return r.n > Exercise::kMaxNumber || r.d > Exercise::kMaxDenominator; };
    if (big(hit.e.a) || big(hit.e.b)) {
        h.tooBig = true;
        return h;
    }
    h.exercise = hit.e;
    if (hits.size() == 1 && hit.to < ws.size()) {
        std::string tail;
        for (size_t i = hit.to; i < ws.size(); ++i) tail += ws[i] + " ";
        h.answer = parseWorkAnswer(tail);
    }
    return h;
}

std::optional<WorkAnswer> parseWorkAnswer(const std::string& utterance) {
    const Text x = readText(utterance);
    if (x.decimals) return std::nullopt;
    const auto os = operands(x);
    if (os.empty()) return std::nullopt;
    // "Семь, остаток три", "семь и три в остатке", "7 remainder 3".
    for (size_t i = 0; i < x.ws.size(); ++i) {
        if (!starts(x.ws[i], {"остат", "остал", "remainder", "leftover"}) && !(x.ws[i] == "left" && i + 1 < x.ws.size() && x.ws[i + 1] == "over")) continue;
        std::vector<const Operand*> before, after;
        for (const auto& o : os) (o.from < i ? before : after).push_back(&o);
        const Operand* left = !after.empty() ? after.back() : before.size() >= 2 ? before.back() : nullptr;
        const Operand* whole = !after.empty() ? (before.empty() ? nullptr : before.back()) : before.size() >= 2 ? before[before.size() - 2] : nullptr;
        const bool none = std::any_of(x.ws.begin(), x.ws.end(), [](const std::string& w) { return in(w, {"без", "no", "without"}); });
        if (none && !before.empty() && after.empty()) return WorkAnswer{before.back()->v, 0};
        if (left && whole && left->v.d == 1) return WorkAnswer{whole->v, static_cast<int>(left->v.n)};
        break;
    }
    const bool parts = std::any_of(os.begin(), os.end(), [](const Operand& o) { return o.v.d > 1; });
    if (parts) {
        for (const auto& w : x.ws)
            if (in(w, {"или", "or"})) return std::nullopt;
        for (size_t i = os.size(); i-- > 0;)
            if (os[i].from == 0 || !in(x.ws[os[i].from - 1], {"не", "not"})) return WorkAnswer{os[i].v, {}};
        return std::nullopt;
    }
    std::string said;
    for (const auto& w : x.ws) said += w + " ";
    const auto n = parseNumberAnswer(said);
    if (!n) return std::nullopt;
    return WorkAnswer{{*n, 1}, {}};
}

bool asksHomeworkHelp(const std::string& utterance) {
    const Words ws = words(utterance);
    if (phrase(ws, {"не надо помогать", "не помогай"})) return false;
    const bool help = anyStarts(ws, {"помо", "объясни", "непонят", "проверь", "проверим", "help", "stuck", "check"}) ||
                      phrase(ws, {"не понимаю", "не понял", "не поняла", "не могу", "не получается", "не выходит", "не знаю как",
                                  "can't", "don't understand", "don't get"});
    const bool begin = phrase(ws, {"давай делать", "давай сделаем", "давай решать", "давай решим", "надо делать", "надо сделать", "будем делать",
                                   "нужно сделать", "let's do", "have to do", "need to do"});
    const bool home = anyStarts(ws, {"домашк", "домашн", "homework"}) || phrase(ws, {"с уроками", "уроки делать", "делать уроки", "сделать уроки"});
    const bool maths = help && (anyStarts(ws, {"математ", "пример", "math", "дроб", "fraction"}) || phrase(ws, {"sum", "sums"}));
    // "Помоги Пете, у него пример" is still a call for help; "я сделал домашку" is not.
    if (home && anyStarts(ws, {"сделал", "закончил", "finished", "did"})) return false;
    return (home && (help || begin)) || maths || (home && phrase(ws, {"мне задали", "нам задали", "у меня домашка"}) && !anyStarts(ws, {"посчита"}));
}

bool otherSubject(const std::string& utterance) {
    return anyStarts(words(utterance), {"русск", "чтени", "читат", "английск", "окружающ", "сочинени", "прописи", "литератур", "стих", "рисова",
                                        "reading", "spelling", "english", "science", "history", "essay", "writing", "poem"});
}

bool asksResult(const std::string& utterance) {
    return phrase(words(utterance), {"сколько будет", "сколько это", "сколько получится", "чему равно", "посчитай", "how much is", "what is",
                                     "what's", "what does", "work out"});
}

bool asksForExplaining(const std::string& utterance) {
    const Words ws = words(utterance);
    return anyStarts(ws, {"объясни", "непонят", "explain"}) ||
           phrase(ws, {"не понимаю", "не понял", "не поняла", "don't understand", "don't get it"});
}

bool saysNumber(const std::string& text, const Ratio& r) {
    for (const auto& o : operands(readText(text)))
        if (o.v.equals(r)) return true;
    return false;
}

}  // namespace toy::brain
