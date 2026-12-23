#include "toy/bridge/perf_rows.hpp"

#include "toy/brain/json.hpp"

namespace toy::bridge {

namespace {

class Row {
public:
    Row(const char* type, const std::string& at, const std::string& run) {
        text("t", type);
        text("at", at);
        text("run", run);
    }
    Row& text(const char* k, const std::string& v) { return v.empty() ? *this : raw(k, brain::json::quote(v)); }
    // Below zero: not measured.
    Row& num(const char* k, int64_t v) { return v < 0 ? *this : raw(k, std::to_string(v)); }
    std::string done() const { return s_ + "}"; }

private:
    Row& raw(const char* k, const std::string& v) {
        s_ += (s_.size() > 1 ? ",\"" : "\"") + std::string(k) + "\":" + v;
        return *this;
    }
    std::string s_ = "{";
};

// Why a request failed, in a few fixed words: a provider's own error text can
// name an account.
std::string failure(const brain::LlmCall& c) {
    if (c.outcome == "ok") return "";
    if (c.status == 200) return "unusable answer";
    if (c.status == 429) return c.outcome.find("daily") != std::string::npos ? "daily limit" : "rate limit";
    if (c.status == 401 || c.status == 403) return "key refused";
    if (c.outcome == "optional parameters refused") return "options refused";
    if (c.status == 0) return c.limitMs > 0 && c.ms >= c.limitMs * 9 / 10 ? "too slow" : "no connection";
    return "HTTP " + std::to_string(c.status);
}

}  // namespace

std::string perfCall(const std::string& run, const brain::LlmCall& c) {
    return Row("call", c.at, run)
        .text("provider", c.provider).text("model", c.model).text("for", c.ahead ? "ahead" : "turn")
        .text("failed", failure(c)).num("ms", c.ms)
        .num("out", static_cast<int64_t>(c.requestBytes)).num("in", static_cast<int64_t>(c.responseBytes))
        .num("promptTokens", c.promptTokens > 0 ? c.promptTokens : -1)
        .num("answerTokens", c.completionTokens > 0 ? c.completionTokens : -1)
        .done();
}

std::string perfTurn(const std::string& run, const TurnTrace& t) {
    return Row("turn", t.at, run)
        .text("hearing", t.recognizer).num("audio", t.audioMs).num("hear", t.recogniseMs)
        .text("llm", t.llm).num("think", t.llmMs)
        .text("voice", t.voice).num("make", t.voiceMadeMs).num("speech", t.speechMs).num("total", t.totalMs)
        .done();
}

}  // namespace toy::bridge
