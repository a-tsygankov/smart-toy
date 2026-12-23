// Tests of local model servers in the LLM chain (llama-server, Ollama): they
// come first, need no key, are left alone when not running or too slow, warm
// up without holding turns, and the online providers still get their time.
// No network: a fake transport and clock.
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <functional>
#include <string>
#include <vector>

#include "sim_llm.hpp"
#include "toy/brain/json.hpp"
#include "toy/brain/llm.hpp"

using namespace toy;

namespace {

int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::fprintf(stderr, "  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                          \
        }                                                                        \
    } while (0)

#define CHECK_EQ(a, b)                                                                    \
    do {                                                                                  \
        const auto& va = (a);                                                             \
        const auto& vb = (b);                                                             \
        if (!(va == vb)) {                                                                \
            std::fprintf(stderr, "  FAIL %s:%d: %s == %s\n", __FILE__, __LINE__, #a, #b); \
            ++failures;                                                                   \
        }                                                                                 \
    } while (0)

bool contains(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }

struct Call {
    std::string method, url, body;
    bool auth = false;
    int timeoutMs = 0;
};

// Answers by URL substring; each rule answers in turn (the last repeats).
// costMs is how long a request takes on the fake clock; a rule may set its own.
class FakeHttp : public brain::HttpClient {
public:
    struct Answer {
        brain::HttpResponse r;
        int costMs = -1;
    };
    struct Rule {
        std::string urlPart;
        std::deque<Answer> answers;
    };
    std::vector<Rule> rules;
    std::vector<Call> calls;
    int64_t* clock = nullptr;
    int costMs = 100;

    void on(const std::string& urlPart, int status, const std::string& body, int cost = -1,
            const std::string& error = "") {
        Answer a;
        a.r.status = status;
        a.r.body = body;
        a.r.error = error;
        a.costMs = cost;
        for (auto& rule : rules)
            if (rule.urlPart == urlPart) {
                rule.answers.push_back(a);
                return;
            }
        rules.push_back({urlPart, {a}});
    }
    void only(const std::string& urlPart, int status, const std::string& body, int cost = -1) {
        for (auto& rule : rules)
            if (rule.urlPart == urlPart) {
                rule.answers.clear();
                Answer a;
                a.r.status = status;
                a.r.body = body;
                a.costMs = cost;
                rule.answers.push_back(a);
                return;
            }
        on(urlPart, status, body, cost);
    }

    brain::HttpResponse request(const std::string& method, const std::string& url, const Headers& headers,
                                const std::string& body, int timeoutMs) override {
        Call c{method, url, body, false, timeoutMs};
        for (const auto& h : headers) c.auth = c.auth || h.first == "Authorization";
        calls.push_back(c);
        for (auto& rule : rules) {
            if (!contains(url, rule.urlPart)) continue;
            Answer a = rule.answers.front();
            if (rule.answers.size() > 1) rule.answers.pop_front();
            int cost = a.costMs >= 0 ? a.costMs : costMs;
            if (cost > timeoutMs) {  // the transport gives up at its time limit
                cost = timeoutMs;
                a.r = {};
                a.r.error = "timeout";
            }
            if (clock) *clock += cost;
            return a.r;
        }
        if (clock) *clock += 1;
        brain::HttpResponse none;
        none.error = "connection refused";
        return none;
    }
    int count(const std::string& urlPart) const {
        int n = 0;
        for (const auto& c : calls) n += contains(c.url, urlPart);
        return n;
    }
};

std::string chatReply(const std::string& content) {
    return "{\"choices\":[{\"message\":{\"role\":\"assistant\",\"content\":" + brain::json::quote(content) + "}}]}";
}

std::function<std::string(const std::string&)> keys(std::vector<std::pair<std::string, std::string>> kv) {
    return [kv](const std::string& name) {
        for (const auto& [k, v] : kv)
            if (k == name) return v;
        return std::string();
    };
}

const char* kAnswer = R"({"intent":"answer","age":6,"lang":"en","reaction":"Six is a great age!"})";
const char* kOllamaModels =
    R"({"object":"list","data":[{"id":"nomic-embed-text:latest"},{"id":"llama3.2:3b"},{"id":"smart-toy:latest"},{"id":"gemma3:4b"}]})";
const char* kLlamaModels = R"({"object":"list","data":[{"id":"gemma-3-4b-it-Q4_K_M.gguf"}]})";
const char* kGeminiModels = R"({"object":"list","data":[{"id":"models/gemini-2.5-flash-lite"}]})";

brain::DialogueContext askAge() {
    brain::DialogueContext c;
    c.lang = brain::Lang::En;
    c.step = "ask_age";
    c.question = "How old are you?";
    return c;
}

void testProviders() {
    // Nothing local unless an address is given; then local last, no key.
    auto none = brain::knownProviders(keys({{"GEMINI_API_KEY", "m"}}));
    CHECK_EQ(none.size(), size_t(1));
    auto all = brain::knownProviders(keys({{"GEMINI_API_KEY", "m"},
                                           {"TOY_LLAMACPP_URL", "http://127.0.0.1:8080/"},
                                           {"TOY_OLLAMA_URL", "http://127.0.0.1:11434/v1"},
                                           {"TOY_LOCAL_LLM_TIMEOUT_MS", "7000"}}));
    CHECK_EQ(all.size(), size_t(3));
    CHECK_EQ(all[0].name, std::string("gemini"));
    CHECK_EQ(all[1].name, std::string("llamacpp"));
    CHECK_EQ(all[1].chatUrl, std::string("http://127.0.0.1:8080/v1/chat/completions"));
    CHECK_EQ(all[2].name, std::string("ollama"));
    CHECK_EQ(all[2].modelsUrl, std::string("http://127.0.0.1:11434/v1/models"));
    CHECK(!all[0].local && all[1].local && all[2].local);
    CHECK(all[1].apiKey.empty());
    CHECK_EQ(all[1].timeoutMs, 7000);
    // "local" in the order stands for both servers.
    auto order = brain::knownProviders(keys({{"GEMINI_API_KEY", "m"}, {"TOY_LLAMACPP_URL", "http://a:1"},
                                             {"TOY_OLLAMA_URL", "http://b:2"}}),
                                       {"local", "gemini"});
    CHECK_EQ(order.size(), size_t(3));
    CHECK_EQ(order[0].name, std::string("llamacpp"));
    CHECK_EQ(order[2].name, std::string("gemini"));
    // A fixed model name.
    auto fixed = brain::knownProviders(keys({{"TOY_OLLAMA_URL", "http://b:2"}, {"TOY_LOCAL_LLM_MODEL", "qwen3:4b"}}));
    CHECK_EQ(fixed.at(0).model, std::string("qwen3:4b"));

    // Model choice: the toy's own copy, else a known small model, else anything.
    const auto& o = all[2];
    CHECK_EQ(brain::chooseModel(o, {"nomic-embed-text:latest", "llama3.2:3b", "smart-toy:latest", "gemma3:4b"}),
             std::string("smart-toy:latest"));
    CHECK_EQ(brain::chooseModel(o, {"llama3.2:3b", "gemma3:4b"}), std::string("gemma3:4b"));
    CHECK_EQ(brain::chooseModel(o, {"nomic-embed-text", "phi4-mini"}), std::string("phi4-mini"));
    CHECK_EQ(brain::chooseModel(o, {"nomic-embed-text"}), std::string(""));
}

void testSimLookup() {
    sim::Secrets s;  // nothing in the file; the environment may hold keys, which is fine here
    auto autoLook = s.lookup("auto");
    if (std::getenv("TOY_LLAMACPP_URL") == nullptr)
        CHECK_EQ(autoLook("TOY_LLAMACPP_URL"), std::string(brain::kLlamaCppUrl));
    if (std::getenv("TOY_OLLAMA_URL") == nullptr) CHECK_EQ(autoLook("TOY_OLLAMA_URL"), std::string(brain::kOllamaUrl));
    auto off = s.lookup("off");
    CHECK(off("TOY_LLAMACPP_URL").empty() && off("TOY_OLLAMA_URL").empty());
    auto url = s.lookup("http://box:9000");
    CHECK_EQ(url("TOY_LLAMACPP_URL"), std::string("http://box:9000"));
}

void testLocalFirst() {
    int64_t clock = 0;
    FakeHttp http;
    http.clock = &clock;
    http.on("11434/v1/models", 200, kOllamaModels, 5);
    http.on("11434/v1/chat", 200, chatReply(kAnswer), 1500);
    http.on("googleapis.com/v1beta/openai/models", 200, kGeminiModels);
    http.on("googleapis.com/v1beta/openai/chat", 200, chatReply(kAnswer));
    brain::LlmChain chain(http,
                          brain::knownProviders(keys({{"GEMINI_API_KEY", "m"},
                                                      {"TOY_LLAMACPP_URL", brain::kLlamaCppUrl},
                                                      {"TOY_OLLAMA_URL", brain::kOllamaUrl}}),
                                                {"local", "gemini"}),
                          {}, [&clock] { return clock; });
    auto u = chain.understand(askAge(), "six");
    CHECK(u.has_value());
    if (u) CHECK(contains(u->source, "ollama/smart-toy:latest"));
    // llama-server is not running: one look, then left alone.
    CHECK_EQ(http.count("8080"), 1);
    CHECK(contains(chain.describe(), "llamacpp:resting"));
    CHECK_EQ(http.count("googleapis"), 0);
    // No key went to a local server.
    for (const auto& c : http.calls)
        if (contains(c.url, "127.0.0.1")) CHECK(!c.auth);
    // The local request may take longer than an online one.
    for (const auto& c : http.calls)
        if (contains(c.url, "11434/v1/chat")) CHECK_EQ(c.timeoutMs, 10000);
    // ...and has room for a model that reasons before it answers.
    for (const auto& c : http.calls)
        if (contains(c.url, "11434/v1/chat")) CHECK(contains(c.body, "\"max_tokens\":1500"));
    // ...but is asked not to.
    for (const auto& c : http.calls)
        if (contains(c.url, "11434/v1/chat")) CHECK(contains(c.body, "\"enable_thinking\":false"));

    // Five minutes later llama-server is still not asked.
    clock += 5 * 60 * 1000;
    chain.understand(askAge(), "six");
    CHECK_EQ(http.count("8080"), 1);
    // Eleven minutes later it is.
    clock += 6 * 60 * 1000;
    chain.understand(askAge(), "six");
    CHECK_EQ(http.count("8080"), 2);
}

// A strict server that refuses unknown fields is asked again without them.
void testStrictLocal() {
    for (const int refusal : {400, 422}) {
        int64_t clock = 0;
        FakeHttp http;
        http.clock = &clock;
        http.on("8080/v1/models", 200, R"({"data":[{"id":"qwen3-32b"}]})");
        http.on("8080/v1/chat", refusal, R"({"error":{"message":"unknown field enable_thinking"}})");
        brain::LlmChain chain(http, brain::knownProviders(keys({{"TOY_LLAMACPP_URL", brain::kLlamaCppUrl}}), {"local"}),
                              [](const std::string&) {}, [&clock] { return clock; });
        chain.understand(askAge(), "six");
        CHECK_EQ(http.count("/v1/chat"), 2);
        CHECK(!contains(http.calls.back().body, "enable_thinking"));
    }
}

void testSlowLocalFallsBack() {
    int64_t clock = 0;
    FakeHttp http;
    http.clock = &clock;
    http.on("11434/v1/models", 200, kOllamaModels, 5);
    http.on("11434/v1/chat", 200, chatReply(kAnswer), 30000);  // much slower than its limit
    http.on("googleapis.com/v1beta/openai/models", 200, kGeminiModels);
    http.on("googleapis.com/v1beta/openai/chat", 200, chatReply(kAnswer), 800);
    std::vector<std::string> logs;
    brain::LlmChain chain(
        http, brain::knownProviders(keys({{"GEMINI_API_KEY", "m"}, {"TOY_OLLAMA_URL", brain::kOllamaUrl}}),
                                    {"local", "gemini"}),
        [&logs](const std::string& l) { logs.push_back(l); }, [&clock] { return clock; });
    const int64_t t0 = clock;
    auto u = chain.understand(askAge(), "six");
    CHECK(u.has_value());
    if (u) CHECK(contains(u->source, "gemini/"));
    // Online providers keep the short limit: their free quotas count tokens.
    for (const auto& c : http.calls)
        if (contains(c.url, "googleapis") && contains(c.url, "/chat")) CHECK(contains(c.body, "\"max_tokens\":600") && !contains(c.body, "enable_thinking"));
    // The local limit (10 s) plus one online answer, not the whole budget lost.
    CHECK(clock - t0 <= 10000 + 5 + 2 * 800 + 200);
    bool slow = false;
    for (const auto& l : logs) slow = slow || contains(l, "too slow");
    CHECK(slow);
    // While it rests the next turn goes straight online.
    const int before = http.count("11434/v1/chat");
    const int64_t t1 = clock;
    CHECK(chain.understand(askAge(), "six").has_value());
    CHECK_EQ(http.count("11434/v1/chat"), before);
    CHECK(clock - t1 < 2000);
    // After two minutes it is tried again and now answers quickly.
    clock += 121000;
    http.only("11434/v1/chat", 200, chatReply(kAnswer), 900);
    u = chain.understand(askAge(), "six");
    CHECK(u && contains(u->source, "ollama/"));
}

void testDefaultOrderOnlineFirst() {
    int64_t clock = 0;
    FakeHttp http;
    http.clock = &clock;
    http.on("11434/v1/models", 200, kOllamaModels, 5);
    http.on("11434/v1/chat", 200, chatReply(kAnswer), 1500);
    http.on("googleapis.com/v1beta/openai/models", 200, kGeminiModels);
    http.on("googleapis.com/v1beta/openai/chat", 200, chatReply(kAnswer), 600);
    brain::LlmChain chain(
        http, brain::knownProviders(keys({{"GEMINI_API_KEY", "m"}, {"TOY_OLLAMA_URL", brain::kOllamaUrl}})), {},
        [&clock] { return clock; });
    auto u = chain.understand(askAge(), "six");
    CHECK(u && contains(u->source, "gemini/"));
    CHECK_EQ(http.count("11434/v1/chat"), 0);
    // Offline (or out of quota): the local model answers.
    http.only("googleapis.com/v1beta/openai/chat", 0, "", 5);
    u = chain.understand(askAge(), "six");
    CHECK(u && contains(u->source, "ollama/"));
}

void testLlamaServerAnyModel() {
    int64_t clock = 0;
    FakeHttp http;
    http.clock = &clock;
    http.on("8080/v1/models", 200, kLlamaModels, 5);
    http.on("8080/v1/chat", 200, chatReply(kAnswer), 2000);
    brain::LlmChain chain(http, brain::knownProviders(keys({{"TOY_LLAMACPP_URL", brain::kLlamaCppUrl}})), {},
                          [&clock] { return clock; });
    auto u = chain.understand(askAge(), "six");
    CHECK(u && contains(u->source, "llamacpp/gemma-3-4b-it-Q4_K_M.gguf"));
    if (u) CHECK(u->age && *u->age == 6);
    // JSON mode is asked for; a server that refuses it gets one retry without.
    CHECK(contains(http.calls.back().body, "response_format"));
}

void testWarmUp() {
    int64_t clock = 0;
    FakeHttp http;
    http.clock = &clock;
    http.on("11434/v1/models", 200, kOllamaModels, 5);
    http.on("11434/v1/chat", 200, chatReply("{}"), 8000);  // loading the model
    std::vector<std::string> logs;
    brain::LlmChain chain(http, brain::knownProviders(keys({{"TOY_OLLAMA_URL", brain::kOllamaUrl}})),
                          [&logs](const std::string& l) { logs.push_back(l); }, [&clock] { return clock; });
    CHECK_EQ(chain.prepare(), 1);
    // One short request with the instructions, allowed to take long.
    CHECK_EQ(http.count("11434/v1/chat"), 1);
    const Call& warm = http.calls.back();
    CHECK(contains(warm.body, "\"max_tokens\":1"));
    CHECK(contains(warm.body, "listening part of a soft talking toy"));
    CHECK(warm.timeoutMs >= 60000);
    bool loaded = false;
    for (const auto& l : logs) loaded = loaded || contains(l, "ollama loaded smart-toy:latest");
    CHECK(loaded);
    // Warm: the next turn uses it at once.
    CHECK(contains(chain.describe(), "ollama:smart-toy:latest"));
    http.only("11434/v1/chat", 200, chatReply(kAnswer), 700);
    CHECK(chain.understand(askAge(), "six").has_value());

    // With a named model nothing asks for the list; the warm-up itself tells how it is.
    for (const int status : {200, 401}) {
        FakeHttp named;
        named.clock = &clock;
        named.on("11434/v1/chat", status, status == 200 ? chatReply("{}") : "", 50);
        brain::LlmChain c(named, brain::knownProviders(keys({{"TOY_OLLAMA_URL", brain::kOllamaUrl}, {"TOY_LOCAL_LLM_MODEL", "mine"}})), {},
                          [&clock] { return clock; });
        c.prepare();
        const std::string state = c.health().at(0).state;
        CHECK_EQ(state, std::string(status == 200 ? "ready" : "off"));
    }

    // Not running: prepare finds out, and nothing is sent until the rest ends.
    FakeHttp down;
    down.clock = &clock;
    brain::LlmChain gone(down, brain::knownProviders(keys({{"TOY_OLLAMA_URL", brain::kOllamaUrl}})), {},
                         [&clock] { return clock; });
    CHECK_EQ(gone.prepare(), 0);
    CHECK(!gone.understand(askAge(), "six"));
    CHECK_EQ(down.count("11434"), 1);
}

}  // namespace

int main() {
    testProviders();
    testSimLookup();
    testLocalFirst();
    testStrictLocal();
    testSlowLocalFallsBack();
    testDefaultOrderOnlineFirst();
    testLlamaServerAnyModel();
    testWarmUp();
    if (failures) {
        std::fprintf(stderr, "local llm tests: %d failure(s)\n", failures);
        return 1;
    }
    std::printf("local llm tests: all passed\n");
    return 0;
}
