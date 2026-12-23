// An LLM that understands the child, with an ordered fallback chain across
// providers and, past the last one, the offline rule-based script.
//
// Every provider is spoken to through its OpenAI-compatible chat API, so one
// client covers Groq, Cloudflare Workers AI, Google Gemini and OpenRouter.
// Free-tier model line-ups change every few months, so models are not fixed
// in code: on first use each provider's model list is fetched and the first
// match from a preference list is taken (newest stable version first).
//
// Failures move on to the next provider within one time budget:
//   401/403        key refused -> provider off for this run
//   429            rate limit  -> provider rests (Retry-After, 60 s; 1 h for a daily quota)
//   404            model gone  -> look the model up again after 60 s
//   400            retry once without optional parameters, then rest 60 s
//   5xx, timeout   rest 30 s
//   bad answer     try the next provider
// Keys are only ever put in an Authorization header; they are never logged.
//
// Local models (llama.cpp's llama-server, Ollama) speak the same API on the
// same machine: no key, no quota, no network. They come last in the default
// order, as the fallback when offline or out of quota (a 4B model misreads
// children more often than the online ones); "local" first in an order list
// makes them the first choice. A local server that is not running is noticed on the first try
// and left alone for ten minutes; one that is too slow rests for two, so the
// online providers answer meanwhile (toy/tools/get-llm.*, docs in toy/README).
#pragma once

#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "toy/brain/understanding.hpp"

namespace toy::brain {

struct HttpResponse {
    int status = 0;          // 0: no response (network error, timeout)
    std::string body;
    std::string error;       // transport error text when status == 0
    int retryAfterSec = 0;   // Retry-After header, if any
};

// HTTPS transport. The simulator uses WinHTTP on Windows and libcurl on
// Linux; tests use a fake.
class HttpClient {
public:
    using Headers = std::vector<std::pair<std::string, std::string>>;
    virtual ~HttpClient() = default;
    virtual HttpResponse request(const std::string& method, const std::string& url, const Headers& headers,
                                 const std::string& body, int timeoutMs) = 0;
};

struct ProviderConfig {
    std::string name;        // "groq"
    std::string chatUrl;     // .../chat/completions
    std::string modelsUrl;   // model list (OpenAI "data[].id" or Cloudflare "result[].name")
    std::string apiKey;
    std::string keyFrom;     // where the key was found, for people to read; never the key
    std::string model;       // fixed model id; empty: pick from the list
    std::vector<std::string> prefer;  // substrings, best first; a model must match one
    std::vector<std::string> avoid;   // substrings that rule a model out
    bool jsonMode = true;    // send response_format {"type":"json_object"}
    std::string reasoningEffort;      // sent as reasoning_effort when non-empty
    std::vector<std::string> reasoningModels;  // ...but only for models containing one of these
    bool local = false;      // a model server on this machine (no key; slow to load, may be absent)
    int timeoutMs = 0;       // longest single request; 0: the chain's default
};

// Where local model servers listen by default.
constexpr const char* kLlamaCppUrl = "http://127.0.0.1:8080";
constexpr const char* kOllamaUrl = "http://127.0.0.1:11434";
// The model name toy/tools/get-llm gives the toy's own copy (Ollama alias or
// llama-server --alias); taken first when a server offers several.
constexpr const char* kLocalModelAlias = "smart-toy";

// The providers this code knows, in the default order, built from whichever
// keys are present. secret(name) returns "" when a key is missing.
//   GROQ_API_KEY
//   CLOUDFLARE_AI_TOKEN (or CLOUDFLARE_API_KEY) + CLOUDFLARE_ACCOUNT_ID
//   OPENROUTER_API_KEY  (":free" models only)
//   GEMINI_API_KEY (or GOOGLE_API_KEY)
// and, last, the local servers whose address is given (not secrets, but read
// the same way; the simulator fills in the default addresses):
//   TOY_LLAMACPP_URL    e.g. http://127.0.0.1:8080  -> provider "llamacpp"
//   TOY_OLLAMA_URL      e.g. http://127.0.0.1:11434 -> provider "ollama"
//   TOY_LOCAL_LLM_MODEL a fixed model name for both (default: pick from the list)
//   TOY_LOCAL_LLM_TIMEOUT_MS  longest local answer (default 10000)
// order: provider names to use, in order; empty = default order. "local"
// stands for llamacpp,ollama.
std::vector<ProviderConfig> knownProviders(const std::function<std::string(const std::string&)>& secret,
                                           const std::vector<std::string>& order = {});

// Picks the model from a list of ids, by cfg.prefer / cfg.avoid. "" if none.
std::string chooseModel(const ProviderConfig& cfg, const std::vector<std::string>& ids);

// The models of a provider that suit the toy (cfg.prefer / cfg.avoid), the one
// it would take itself first, for comparing them. Asks the provider for its
// list (no quota used). Empty with a reason in error when there is none.
std::vector<std::string> suitableModels(HttpClient& http, const ProviderConfig& cfg, std::string& error);

// The instructions and the per-turn message (exposed for tests and tuning).
// The instructions end with how to talk at the child's age band and the
// grown-ups' notes (ctx.band, ctx.notes).
std::string systemPrompt(const DialogueContext& ctx = {});
std::string userMessage(const DialogueContext& ctx, const std::string& utterance);
// The same for lines written ahead of time (write()), and its answer.
std::string writerPrompt(const DialogueContext& ctx);
std::string writerMessage(const DialogueContext& ctx, const std::vector<LineOrder>& orders);
std::vector<WrittenLine> parseLines(const std::string& modelText);
// Turns the model's text into a checked Understanding (nullopt if unusable).
std::optional<Understanding> parseUnderstanding(const std::string& modelText, const DialogueContext& ctx,
                                                const std::string& utterance);

// One request to a provider, for a grown-up's comment and the daily analysis.
// Never holds a key. The system prompt is long and mostly the same from turn
// to turn, so calls name it by a hash and the text is kept once.
struct LlmCall {
    std::string at;          // ISO UTC time it started
    std::string provider, model;
    std::string outcome;     // "ok", "unusable answer", "rate-limited"...
    int status = 0;          // HTTP status; 0: no answer
    int attempt = 1;         // 2: sent again without optional parameters
    int64_t ms = 0;          // time to the whole answer
    int limitMs = 0;         // how long it was allowed
    size_t requestBytes = 0, responseBytes = 0;
    int promptTokens = 0, completionTokens = 0;  // as the provider counted them; 0: not told
    std::string system;      // hash of the system prompt
    std::string user;        // the per-turn message
    std::string response;    // the body, capped
    std::string error;       // transport error text
    std::string noReaction;  // Understanding::noReaction
    bool ahead = false;      // lines written for later (write()), not an answer to a turn
};

std::string callJson(const LlmCall& c);

// How a provider is doing now, for the status light.
struct ProviderHealth {
    std::string name, model, keyFrom;
    std::string state;       // "ready", "unchecked", "resting", "off"
    std::string why;         // why it rests or is off
    int64_t restMs = 0;      // time left to rest
    int calls = 0, failures = 0;  // this run
    int64_t lastMs = 0, averageMs = 0;  // of the answers that worked
    std::string lastOkAt, lastErrorAt, lastError;
    bool local = false;
};

class LlmChain : public Understander {
public:
    using Log = std::function<void(const std::string&)>;
    using Clock = std::function<int64_t()>;  // milliseconds, monotonic

    LlmChain(HttpClient& http, std::vector<ProviderConfig> providers, Log log = {}, Clock clock = {});

    const char* name() const override { return "llm"; }
    std::optional<Understanding> understand(const DialogueContext& ctx, const std::string& utterance) override;
    // One request to the first online provider that is ready, on nobody's
    // time: a turn that comes meanwhile does not wait for it. Local models are
    // left free for turns.
    std::vector<WrittenLine> write(const DialogueContext& ctx, const std::vector<LineOrder>& orders) override;

    // Looks up models now (e.g. on a background thread at start-up) so the
    // first answer is not slowed down, and has each local server load its
    // model and read the instructions once (the server keeps them cached).
    // Local providers are skipped by understand() while they warm up.
    // Returns how many providers are usable.
    int prepare();

    // Whole-turn budget and the longest single request.
    void setBudgetMs(int totalMs, int perRequestMs) {
        budgetMs_ = totalMs;
        requestMs_ = perRequestMs;
    }
    size_t providerCount() const { return providers_.size(); }
    // Called with every request made and its system prompt, on the thread that
    // made it. Set before the first request; must not call back into the chain.
    void setOnCall(std::function<void(const LlmCall&, const std::string& system)> f) { onCall_ = std::move(f); }
    // Forgets the rests (not a refused key), so that one slow answer does not
    // cost a model under test its next turns.
    void wake();
    // "groq:openai/gpt-oss-20b cloudflare:off(key refused)" for status lines.
    std::string describe();
    std::string lastProblem() const override;

    // Status and history. These never wait for a running request, so a
    // window can ask on every frame.
    std::vector<ProviderHealth> health() const;
    // {"state":"online|limited|offline|unchecked","checkedAt":"…","providers":[…]}
    // online: the first choice is ready; limited: only a later one is.
    std::string healthJson() const;
    // {"prompts":{"<hash>":"…"},"calls":[…]}, newest last, at most maxBytes of
    // JSON (the oldest calls are left out first).
    std::string traceJson(size_t maxBytes = 120 * 1024) const;
    // Asks each provider for its model list (free, no quota used), so the
    // status is current without a child's turn. Blocks: run it on a thread.
    void check();

private:
    struct State {
        ProviderConfig cfg;
        std::string model;
        bool disabled = false;
        std::string why;           // reason it is off or resting
        int64_t restUntil = 0;
        bool sendExtras = true;    // response_format / reasoning_effort accepted
        bool looked = false;       // model list fetched at least once
    };
    static constexpr int kWriteMs = 8000;
    static constexpr size_t kKeepCalls = 16;
    static constexpr size_t kMaxResponse = 6 * 1024;

    bool ensureModel(State& s, int64_t deadline);
    int requestLimit(const State& s) const { return s.cfg.timeoutMs > 0 ? s.cfg.timeoutMs : requestMs_; }
    // Whether its model takes reasoning_effort.
    static bool reasons(const State& s);
    HttpClient::Headers headers(const State& s, bool json) const;
    void transportFailed(State& s, const HttpResponse& r, int64_t took, int limit);
    std::optional<Understanding> ask(State& s, const DialogueContext& ctx, const std::string& utterance,
                                     int64_t deadline);
    void rest(State& s, int64_t ms, const std::string& why);
    int64_t now() const;
    void log(const std::string& line) const;
    // Copies the providers' state to health_ (mutex_ held).
    void publish();
    void record(const State& s, LlmCall call, const std::string& system);
    void addProblem(const State& s);

    HttpClient& http_;
    std::vector<State> providers_;
    Log log_;
    Clock clock_;
    std::function<void(const LlmCall&, const std::string&)> onCall_;
    int budgetMs_ = 6000;
    int requestMs_ = 4500;
    std::mutex mutex_;                // held during a whole turn
    mutable std::mutex infoMutex_;    // only for the copies below, held briefly
    struct Info {
        ProviderHealth health;
        int64_t restUntil = 0;
        int64_t totalMs = 0;
        int okCalls = 0;
    };
    std::vector<Info> info_;          // one per provider, same order
    std::vector<LlmCall> calls_;      // oldest first
    std::vector<std::pair<std::string, std::string>> prompts_;  // hash -> text
    std::string problem_;
    std::string checkedAt_;
};

// "2026-12-22T10:11:12.345Z", for logs.
std::string isoUtcNow();

}  // namespace toy::brain
