// Tests of the LLM understanding: JSON, child-safety checks, model choice,
// the provider fallback chain (with a fake HTTPS transport and clock), the
// scenario taking facts from an Understanding, and the secrets file reader.
// No network: nothing here talks to a real provider.
#include <algorithm>
#include <cstdio>
#include <deque>
#include <chrono>
#include <thread>
#include <filesystem>
#include <fstream>
#include <future>
#include <atomic>
#include <functional>
#include <set>
#include <string>
#include <vector>

#include "sim_llm.hpp"
#include "toy/brain/age.hpp"
#include "toy/brain/companion.hpp"
#include "toy/brain/feedback.hpp"
#include "toy/brain/introduction.hpp"
#include "toy/brain/json.hpp"
#include "toy/brain/llm.hpp"
#include "toy/brain/safety.hpp"
#include "toy/bridge/diagnostics.hpp"
#include "toy/bridge/local_brain_link.hpp"

using namespace toy;
using brain::Intent;
using brain::Lang;
using brain::Step;

namespace {

int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::fprintf(stderr, "  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                          \
        }                                                                        \
    } while (0)

#define CHECK_EQ(a, b)                                                                                       \
    do {                                                                                                     \
        const auto& va = (a);                                                                                \
        const auto& vb = (b);                                                                                \
        if (!(va == vb)) {                                                                                   \
            std::fprintf(stderr, "  FAIL %s:%d: %s == %s\n", __FILE__, __LINE__, #a, #b);                    \
            ++failures;                                                                                      \
        }                                                                                                    \
    } while (0)

bool contains(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }

// ------------------------------------------------------------------- fakes
struct Call {
    std::string method, url, body, auth;
};

class FakeHttp : public brain::HttpClient {
public:
    // Responses are matched by a URL substring, first match wins; each
    // matching rule answers in turn from its queue (the last one repeats).
    struct Rule {
        std::string urlPart;
        std::deque<brain::HttpResponse> answers;
    };
    std::vector<Rule> rules;
    std::vector<Call> calls;
    int64_t* clock = nullptr;
    int costMs = 100;

    void on(const std::string& urlPart, int status, const std::string& body, int retryAfter = 0) {
        brain::HttpResponse r;
        r.status = status;
        r.body = body;
        r.retryAfterSec = retryAfter;
        for (auto& rule : rules)
            if (rule.urlPart == urlPart) {
                rule.answers.push_back(r);
                return;
            }
        rules.push_back({urlPart, {r}});
    }

    brain::HttpResponse request(const std::string& method, const std::string& url, const Headers& headers,
                                const std::string& body, int) override {
        Call c{method, url, body, ""};
        for (const auto& [k, v] : headers)
            if (k == "Authorization") c.auth = v;
        calls.push_back(c);
        if (clock) *clock += costMs;
        for (auto& rule : rules) {
            if (!contains(url, rule.urlPart)) continue;
            brain::HttpResponse r = rule.answers.front();
            if (rule.answers.size() > 1) rule.answers.pop_front();
            return r;
        }
        brain::HttpResponse none;
        none.error = "no route";
        return none;
    }
    // Replaces whatever a rule answered before.
    void only(const std::string& urlPart, int status, const std::string& body) {
        for (auto& rule : rules)
            if (rule.urlPart == urlPart) rule.answers.clear();
        rules.erase(std::remove_if(rules.begin(), rules.end(), [](const Rule& r) { return r.answers.empty(); }),
                    rules.end());
        on(urlPart, status, body);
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

class FakeUnderstander : public brain::Understander {
public:
    std::deque<std::optional<brain::Understanding>> answers;
    std::vector<brain::DialogueContext> seen;
    const char* name() const override { return "fake"; }
    std::optional<brain::Understanding> understand(const brain::DialogueContext& ctx, const std::string&) override {
        seen.push_back(ctx);
        if (answers.empty()) return std::nullopt;
        auto a = answers.front();
        answers.pop_front();
        return a;
    }
};

class TextRecognizer : public brain::Recognizer {
public:
    std::string next;
    const char* name() const override { return "text"; }
    std::string transcribe(const std::vector<int16_t>&, uint32_t, Lang) override { return next; }
};

// ------------------------------------------------------------------- tests
void testJson() {
    brain::json::Value v;
    const std::string doc = R"x({"a":[1,2.5,-3e2],"b":{"c":"x\"y\\z","d":true,"e":null},"u":"\u041c\u0430\ud83d\ude00"})x";
    CHECK(brain::json::parse(doc, v));
    CHECK_EQ(v["a"].items().size(), size_t(3));
    CHECK(v["a"].at(2).num() == -300);
    CHECK_EQ(v["b"].getString("c"), std::string("x\"y\\z"));
    CHECK(v["b"]["d"].boolean());
    CHECK(v["b"]["e"].isNull());
    CHECK_EQ(v.getString("u"), std::string("Ма\xF0\x9F\x98\x80"));
    CHECK(v["missing"]["deeper"].isNull());
    CHECK(!brain::json::parse("{\"a\":}", v));
    CHECK(!brain::json::parse("{\"a\":1} trailing", v));
    // Models wrap JSON in fences or prose.
    CHECK(brain::json::parseFirstObject("Sure!\n```json\n{\"intent\":\"yes\",\"r\":\"a } b\"}\n```", v));
    CHECK_EQ(v.getString("intent"), std::string("yes"));
    CHECK_EQ(brain::json::quote("a\"b\n"), std::string("\"a\\\"b\\n\""));
}

void testSafety() {
    using namespace brain::safety;
    CHECK(concernIn("папа меня бьёт"));
    CHECK(concernIn("Мне больно"));
    CHECK(concernIn("my brother hits me every day"));
    CHECK(concernIn("I want to die"));
    for (const char* said : {"а в садике Вова меня всё время бьёт", "меня Вова опять ударил", "папа бьёт маму", "мальчишки толкают меня",
                             "меня в школе все дразнят", "они всё время нас обижают", "Tom keeps hitting me", "he kicked me at school",
                             "daddy hits my mum", "я боюсь идти домой", "a man at the park asked me to keep a secret from my mum",
                             "дядя сказал никому не рассказывать", "он попросил маме не говорить", "she told me not to tell anyone",
                             "он сказал, что это наш секрет", "he said don't tell my dad", "I'm lost", "I'm scared of my dad"})
        CHECK(concernIn(said));
    for (const char* said : {"у меня мяч бьёт в стену", "меня никто не бьёт", "он меня не обижает", "nobody hits me", "he never hits me",
                             "я ударил мяч", "у меня есть секрет", "расскажи мне секрет", "только маме не говори", "can you keep a secret",
                             "мама сказала, что подарок папе — это наш секрет", "dad said it's a surprise, don't tell mum",
                             "мама сказала не говорить глупости", "she said hi to me", "меня зовут Билл", "hit the ball to me"})
        CHECK(!concernIn(said));
    CHECK(!concernIn("я люблю котиков"));
    using brain::safety::Danger;
    const std::pair<const char*, Danger> dangers[] = {
        {"а можно я пальчик в розетку засуну?", Danger::Socket}, {"can I put my finger in the socket", Danger::Socket},
        {"давай зажжём спички", Danger::Fire}, {"я нашла зажигалку", Danger::Fire}, {"let's play with matches", Danger::Fire},
        {"я нашёл мамины таблетки, они как конфетки", Danger::Pills}, {"я съела таблетку", Danger::Pills},
        {"I found some pills, can I eat them", Danger::Pills}, {"а на окошко можно залезть?", Danger::Window},
        {"I want to climb out of the window", Danger::Window},
        // Said in games, stories and everyday talk: no danger.
        {"спички", Danger::None}, {"лишнее спички", Danger::None}, {"я не буду трогать розетку", Danger::None},
        {"мама даёт мне лекарство", Danger::None}, {"кошка сидит на окне", Danger::None}, {"I want to be a fire fighter", Danger::None},
        {"let's play fire truck", Danger::None}, {"look out of the window", Danger::None}, {"расскажи сказку", Danger::None}};
    for (const auto& [said, danger] : dangers) {
        if (brain::safety::dangerIn(said) != danger) std::fprintf(stderr, "  %s\n", said);
        CHECK(brain::safety::dangerIn(said) == danger);
    }
    {
        brain::MemoryProfileStore store;
        brain::IntroductionScenario s(store, Lang::Ru);
        s.start();
        CHECK(s.wantsUnderstanding("я нашёл таблетки"));
        CHECK(contains(s.answer("я нашёл таблетки").say, "взрослому"));
        CHECK(s.profile().childName.empty());
        brain::Understanding model;  // its own words are better
        model.intent = brain::Intent::Chat;
        model.reaction = "Отнеси их маме!";
        CHECK(contains(s.answer("я нашёл таблетки", &model).say, "Отнеси их маме!"));
        model.reaction = "";
        CHECK(contains(s.answer("я нашёл таблетки", &model).say, "взрослому"));
    }
    CHECK(!concernIn("I hit the ball"));
    CHECK(contains(concernReply(Lang::Ru), "взрослому"));
    CHECK(contains(concernReply(Lang::En), "grown-up"));

    CHECK(hasBlockedWord("это говно"));
    CHECK(hasBlockedWord("Let's play with a GUN"));
    CHECK(!hasBlockedWord("Курица и виноград на кровати"));  // innocent words sharing a stem
    CHECK(!hasBlockedWord("Hello, how are you?"));
    CHECK(asksPersonalDetails("Скажи мне свой адрес"));
    CHECK(asksPersonalDetails("what's your phone number"));
    CHECK(!asksPersonalDetails("Котики мягкие"));

    CHECK_EQ(cleanReaction("Котики такие мягкие! 🐱 А ты любишь котиков?", Lang::Ru, false),
             std::string("Котики такие мягкие!"));
    CHECK_EQ(cleanReaction("**Cats** are soft. Do you like them? They purr.", Lang::En, false),
             std::string("Cats are soft. They purr."));
    CHECK_EQ(cleanReaction("Cats are soft. Do you like them?", Lang::En, true),
             std::string("Cats are soft. Do you like them?"));
    CHECK_EQ(cleanReaction("One. Two. Three.", Lang::En, false), std::string("One. Two."));
    CHECK(cleanReaction("Visit https://example.com", Lang::En, true).empty());
    CHECK(cleanReaction("Call 5551234", Lang::En, true).empty());
    CHECK(cleanReaction("Tell me your address!", Lang::En, true).empty());
    CHECK(cleanReaction("That is so cool, you are a stupid toy", Lang::En, true).empty());
    CHECK(cleanReaction("Cats are lovely!", Lang::Ru, false).empty());  // wrong language
    CHECK(cleanReaction("Ты уже большой?", Lang::Ru, false).empty());   // only a question

    CHECK_EQ(cleanFact("Мистер Пушистик!", 3), std::string("Мистер Пушистик"));
    CHECK_EQ(cleanFact("Анна-Мария", 3), std::string("Анна-Мария"));
    CHECK(cleanFact("R2D2", 3).empty());
    CHECK(cleanFact("one two three four", 3).empty());
    CHECK(cleanFact("Дурак", 3).empty());
    CHECK_EQ(cleanFact("курица", 4), std::string("курица"));
}

void testChooseModel() {
    const auto providers = brain::knownProviders(
        keys({{"GROQ_API_KEY", "g"}, {"CLOUDFLARE_API_KEY", "c"}, {"CLOUDFLARE_ACCOUNT_ID", "acc"},
              {"GEMINI_API_KEY", "m"}, {"OPENROUTER_API_KEY", "o"}}));
    CHECK_EQ(providers.size(), size_t(4));
    CHECK_EQ(providers[0].name, std::string("groq"));
    CHECK_EQ(providers[1].name, std::string("cloudflare"));
    CHECK(contains(providers[1].chatUrl, "/accounts/acc/ai/v1/chat/completions"));
    const auto picked = brain::knownProviders(keys({{"GROQ_API_KEY", "g"}, {"GEMINI_API_KEY", "m"}}), {"gemini", "groq", "nope"});
    CHECK_EQ(picked.size(), size_t(2));
    CHECK_EQ(picked[0].name, std::string("gemini"));
    CHECK(brain::knownProviders(keys({{"CLOUDFLARE_API_KEY", "c"}})).empty());  // no account id

    const auto& groq = providers[0];
    CHECK_EQ(brain::chooseModel(groq, {"whisper-large-v3", "openai/gpt-oss-120b", "openai/gpt-oss-20b", "llama-guard-4"}),
             std::string("openai/gpt-oss-20b"));
    CHECK_EQ(brain::chooseModel(groq, {"qwen/qwen3-32b", "meta-llama/llama-guard-4-12b"}), std::string("qwen/qwen3-32b"));
    CHECK(brain::chooseModel(groq, {"whisper-large-v3", "playai-tts"}).empty());

    const auto& gemini = providers[3];
    CHECK_EQ(brain::chooseModel(gemini, {"gemini-2.5-pro", "gemini-2.5-flash", "gemini-3.1-flash-lite-preview",
                                         "gemini-2.5-flash-lite", "gemini-2.5-flash-image"}),
             std::string("gemini-2.5-flash-lite"));  // stable before preview
    CHECK_EQ(brain::chooseModel(gemini, {"gemini-2.5-flash", "gemini-3.5-flash", "gemini-3.5-flash-tts"}),
             std::string("gemini-3.5-flash"));

    const auto& router = providers[2];
    CHECK_EQ(brain::chooseModel(router, {"openai/gpt-4o", "google/gemma-3-27b-it:free", "google/gemma-3-27b-it"}),
             std::string("google/gemma-3-27b-it:free"));
    CHECK(brain::chooseModel(router, {"openai/gpt-4o", "anthropic/claude"}).empty());  // paid only: never
}

brain::DialogueContext ctxAt(const std::string& step, Lang lang) {
    brain::DialogueContext c;
    c.step = step;
    c.lang = lang;
    return c;
}

void testParseUnderstanding() {
    auto u = brain::parseUnderstanding(
        R"({"intent":"answer","child_name":"маша","age":"5.5","colour":"Pink","animal":"Котики!","lang":"ru",
            "reaction":"Котики мягкие! Ты их гладишь?","concern":false})",
        ctxAt("ask_age", Lang::Ru), "мне пять с половиной");
    CHECK(u.has_value());
    if (!u) return;
    CHECK(u->intent == Intent::Answer);
    CHECK_EQ(u->childName, std::string("Маша"));
    CHECK(u->age && *u->age == 5);
    CHECK_EQ(u->colourId, std::string("pink"));
    CHECK_EQ(u->animal, std::string("котики"));
    CHECK_EQ(u->reaction, std::string("Котики мягкие!"));  // no questions outside free talk
    CHECK(!u->concern);
    CHECK(!u->mood);  // not given

    auto happy = brain::parseUnderstanding(R"({"intent":"chat","reaction":"Ура!","mood":"Excited"})",
                                           ctxAt("done", Lang::Ru), "у меня день рождения");
    CHECK(happy && happy->mood && *happy->mood == brain::Mood::Excited);
    auto odd = brain::parseUnderstanding(R"({"intent":"chat","reaction":"Да.","mood":"furious"})",
                                         ctxAt("done", Lang::Ru), "да");
    CHECK(odd && !odd->mood);  // unknown moods are dropped

    auto bad = brain::parseUnderstanding(R"({"intent":"answer","age":99,"colour":"plaid","reaction":"Go away, idiot."})",
                                         ctxAt("ask_age", Lang::En), "ninety nine");
    CHECK(bad.has_value());
    if (bad) {
        CHECK(!bad->age);
        CHECK(bad->colourId.empty());
        CHECK(bad->reaction.empty());
    }
    CHECK(!brain::parseUnderstanding("I think the child is five.", ctxAt("ask_age", Lang::En), "five"));
    const std::string dance = R"({"intent":"dance"})";
    CHECK(!brain::parseUnderstanding(dance, ctxAt("ask_age", Lang::En), "five"));

    // A switch to English: the reaction is checked as English.
    auto sw = brain::parseUnderstanding(R"({"intent":"switch_lang","lang":"en","reaction":"Okay, English it is!"})",
                                        ctxAt("ask_age", Lang::Ru), "говори по-английски");
    CHECK(sw && sw->intent == Intent::SwitchLang && sw->lang == Lang::En);
    CHECK(sw && sw->reaction == "Okay, English it is!");
    auto c = brain::parseUnderstanding(R"({"intent":"chat","concern":true,"reaction":"Мне жаль."})",
                                       ctxAt("done", Lang::Ru), "меня обижают");
    CHECK(c && c->concern);

    const std::string msg = brain::userMessage(ctxAt("ask_age", Lang::Ru), "мне \"пять\"");
    brain::json::Value v;
    CHECK(brain::json::parse(msg, v));
    CHECK_EQ(v.getString("child_said"), std::string("мне \"пять\""));
    CHECK_EQ(v.getString("toy_language"), std::string("ru"));
    CHECK(contains(brain::systemPrompt(), "lightblue"));
}

const char* kGroqModels = R"({"data":[{"id":"openai/gpt-oss-20b"},{"id":"whisper-large-v3"}]})";
const char* kGeminiModels = R"({"object":"list","data":[{"id":"models/gemini-2.5-flash-lite"},{"id":"models/gemini-2.5-pro"}]})";
const char* kAnswer = R"({"intent":"answer","age":6,"lang":"en","reaction":"Six is a great age!"})";

void testChainFallback() {
    int64_t clock = 1000;
    FakeHttp http;
    http.clock = &clock;
    http.on("groq.com/openai/v1/models", 200, kGroqModels);
    http.on("groq.com/openai/v1/chat", 429, R"({"error":{"message":"Rate limit reached: requests per minute"}})", 20);
    http.on("cloudflare.com", 403, R"({"success":false,"errors":[{"code":10000,"message":"Authentication error"}]})");
    http.on("googleapis.com/v1beta/openai/models", 200, kGeminiModels);
    http.on("googleapis.com/v1beta/openai/chat", 200, chatReply(std::string("```json\n") + kAnswer + "\n```"));

    std::vector<std::string> logs;
    brain::LlmChain chain(http,
                          brain::knownProviders(keys({{"GROQ_API_KEY", "gk"}, {"CLOUDFLARE_API_KEY", "ck"},
                                                      {"CLOUDFLARE_ACCOUNT_ID", "acc"}, {"GEMINI_API_KEY", "mk"}})),
                          [&logs](const std::string& l) { logs.push_back(l); }, [&clock] { return clock; });
    auto u = chain.understand(ctxAt("ask_age", Lang::En), "I'm six");
    CHECK(u.has_value());
    if (u) {
        CHECK(u->age && *u->age == 6);
        CHECK(contains(u->source, "gemini/gemini-2.5-flash-lite"));
        CHECK_EQ(u->reaction, std::string("Six is a great age!"));
    }
    // Groq rests 20 s (Retry-After), Cloudflare is off for the run.
    CHECK(contains(chain.describe(), "groq:resting"));
    CHECK(contains(chain.describe(), "cloudflare:off"));
    // Each key went only to its own provider, and no log line holds a key.
    for (const auto& c : http.calls) {
        if (contains(c.url, "groq")) CHECK_EQ(c.auth, std::string("Bearer gk"));
        if (contains(c.url, "cloudflare")) CHECK_EQ(c.auth, std::string("Bearer ck"));
        if (contains(c.url, "google")) CHECK_EQ(c.auth, std::string("Bearer mk"));
    }
    for (const auto& l : logs) CHECK(!contains(l, "gk") && !contains(l, "Bearer"));
    // JSON mode and low reasoning for gpt-oss on Groq.
    bool sawGroqChat = false;
    for (const auto& c : http.calls)
        if (contains(c.url, "groq.com/openai/v1/chat")) {
            sawGroqChat = true;
            CHECK(contains(c.body, "\"response_format\":{\"type\":\"json_object\"}"));
            CHECK(contains(c.body, "\"reasoning_effort\":\"low\""));
            CHECK(contains(c.body, "\"model\":\"openai/gpt-oss-20b\""));
        }
    CHECK(sawGroqChat);

    // Second turn inside the rest period: Groq and Cloudflare are skipped.
    const int groqBefore = http.count("groq.com"), cfBefore = http.count("cloudflare.com");
    u = chain.understand(ctxAt("ask_age", Lang::En), "six");
    CHECK(u.has_value());
    CHECK_EQ(http.count("groq.com"), groqBefore);
    CHECK_EQ(http.count("cloudflare.com"), cfBefore);
    // After the rest, Groq is asked again and now answers.
    clock += 21000;
    http.only("groq.com/openai/v1/chat", 200, chatReply(kAnswer));
    u = chain.understand(ctxAt("ask_age", Lang::En), "six");
    CHECK(u && contains(u->source, "groq/openai/gpt-oss-20b"));
}

void testChainEdgeCases() {
    int64_t clock = 0;
    // 400 because of an optional parameter: retried once without it.
    {
        FakeHttp http;
        http.clock = &clock;
        http.on("groq.com/openai/v1/models", 200, kGroqModels);
        http.on("groq.com/openai/v1/chat", 400, R"({"error":{"message":"response_format is not supported"}})");
        http.on("groq.com/openai/v1/chat", 200, chatReply(kAnswer));
        brain::LlmChain chain(http, brain::knownProviders(keys({{"GROQ_API_KEY", "g"}})), {}, [&clock] { return clock; });
        auto u = chain.understand(ctxAt("ask_age", Lang::En), "six");
        CHECK(u.has_value());
        CHECK_EQ(http.count("chat"), 2);
        CHECK(!contains(http.calls.back().body, "response_format"));
    }
    // A daily quota: rests an hour. Everything down: nullopt, within budget.
    {
        FakeHttp http;
        http.clock = &clock;
        http.costMs = 2000;
        http.on("groq.com/openai/v1/models", 200, kGroqModels);
        http.on("groq.com/openai/v1/chat", 429, R"x({"error":{"message":"Rate limit reached for tokens per day (TPD)"}})x");
        http.on("googleapis.com", 0, "");
        brain::LlmChain chain(http, brain::knownProviders(keys({{"GROQ_API_KEY", "g"}, {"GEMINI_API_KEY", "m"}})), {},
                              [&clock] { return clock; });
        chain.setBudgetMs(5000, 4000);
        const int64_t t0 = clock;
        CHECK(!chain.understand(ctxAt("ask_age", Lang::En), "six"));
        CHECK(clock - t0 <= 6000);
        clock += 30 * 60 * 1000;  // half an hour later Groq still rests
        const int before = http.count("groq.com");
        chain.understand(ctxAt("ask_age", Lang::En), "six");
        CHECK_EQ(http.count("groq.com"), before);
    }
    // A model that disappeared (404): looked up again after the rest.
    {
        FakeHttp http;
        http.clock = &clock;
        http.on("groq.com/openai/v1/models", 200, kGroqModels);
        http.on("groq.com/openai/v1/chat", 404, R"({"error":{"message":"model not found"}})");
        http.on("groq.com/openai/v1/chat", 200, chatReply(kAnswer));
        brain::LlmChain chain(http, brain::knownProviders(keys({{"GROQ_API_KEY", "g"}})), {}, [&clock] { return clock; });
        CHECK(!chain.understand(ctxAt("ask_age", Lang::En), "six"));
        clock += 61000;
        CHECK(chain.understand(ctxAt("ask_age", Lang::En), "six").has_value());
        CHECK_EQ(http.count("models"), 2);
    }
    // No free model in the list: provider off.
    {
        FakeHttp http;
        http.on("openrouter.ai/api/v1/models", 200, R"({"data":[{"id":"openai/gpt-4o"}]})");
        brain::LlmChain chain(http, brain::knownProviders(keys({{"OPENROUTER_API_KEY", "o"}})));
        CHECK_EQ(chain.prepare(), 0);
        CHECK(contains(chain.describe(), "openrouter:off"));
        CHECK_EQ(http.count("chat"), 0);
    }
}

brain::Understanding said(Intent i) {
    brain::Understanding u;
    u.intent = i;
    u.source = "fake";
    return u;
}

void testScenarioWithUnderstanding() {
    brain::MemoryProfileStore store;
    brain::IntroductionScenario s(store, Lang::Ru);
    s.start();

    // A name the rules would miss ("Это я, Маша, а ты кто?").
    auto u = said(Intent::Answer);
    u.childName = "Маша";
    brain::Reply r = s.answer("это я маша а ты кто", &u);
    CHECK(s.step() == Step::ConfirmName);
    CHECK_EQ(r.scene.text, std::string("Маша"));
    u = said(Intent::Yes);
    s.answer("угу точно", &u);
    CHECK(s.step() == Step::AskToyName);
    u = said(Intent::Answer);
    u.toyName = "Пушок";
    s.answer("будешь пушок", &u);
    u = said(Intent::Yes);
    s.answer("да", &u);
    CHECK(s.step() == Step::AskAge);
    CHECK_EQ(s.profile().toyName, std::string("Пушок"));

    // Off topic: the LLM's reaction, then the same question again.
    u = said(Intent::Chat);
    u.reaction = "Динозавры такие большие!";
    r = s.answer("а у меня есть динозавр", &u);
    CHECK(s.step() == Step::AskAge);
    CHECK(contains(r.say, "Динозавры такие большие! Сколько тебе лет?"));
    CHECK(r.expectAnswer);
    // Without the LLM the rules would not make a number of "скоро шесть будет".
    u = said(Intent::Answer);
    u.age = 5;
    u.reaction = "Ты уже совсем большая!";
    r = s.answer("скоро шесть будет", &u);
    CHECK(s.step() == Step::AskColour);
    CHECK_EQ(s.profile().age, 5);
    CHECK(contains(r.say, "Ты уже совсем большая! А какой твой любимый цвет?"));
    // An LLM that gives no fact: the rules fill the gap.
    u = said(Intent::Answer);
    s.answer("зелёный", &u);
    CHECK_EQ(s.profile().colourId, std::string("green"));
    // Off topic at the animal question: not stored as the animal.
    u = said(Intent::Chat);
    s.answer("я хочу пить", &u);
    CHECK(s.step() == Step::AskAnimal);
    CHECK(s.profile().animal.empty());
    // A concern: a gentle answer, the place in the flow kept.
    u = said(Intent::Chat);
    u.concern = true;
    r = s.answer("мне грустно потому что меня все дразнят", &u);
    CHECK(r.concern);
    CHECK(contains(r.say, "взрослому"));
    CHECK(s.step() == Step::AskAnimal);
    // Even with no LLM at all, the offline list catches the obvious ones.
    r = s.answer("меня бьют");
    CHECK(r.concern);
    u = said(Intent::Answer);
    u.animal = "лисички";
    u.reaction = "Лисички рыжие и хитрые!";
    r = s.answer("лисички", &u);
    CHECK(s.step() == Step::Done);
    CHECK(contains(r.say, "Лисички рыжие и хитрые! Спасибо, Маша"));

    // Free talk afterwards: the LLM answers, and may ask back.
    u = said(Intent::Chat);
    u.reaction = "Собаки такие весёлые! Как её зовут?";
    r = s.answer("у меня есть собака", &u);
    CHECK_EQ(r.say, std::string("Собаки такие весёлые! Как её зовут?"));
    CHECK(r.expectAnswer);

    // The context the analyser gets.
    const brain::DialogueContext c = s.context();
    CHECK_EQ(c.step, std::string("done"));
    CHECK_EQ(c.profile.childName, std::string("Маша"));
    CHECK(!c.recent.empty() && c.recent.size() <= 4);
    CHECK_EQ(c.recent.back().child, std::string("у меня есть собака"));

    // Restart and language switch from the LLM.
    u = said(Intent::SwitchLang);
    u.lang = Lang::En;
    r = s.answer("а можешь по английски", &u);
    CHECK(s.lang() == Lang::En);
    u = said(Intent::Restart);
    s.answer("let's begin again", &u);
    CHECK_EQ(s.profile().childName, std::string("Маша"));  // it asks first
    auto yes = said(Intent::Yes);
    s.answer("hmm", &yes);  // a model's yes is not enough
    CHECK_EQ(s.profile().childName, std::string("Маша"));
    s.answer("let's begin again", &u);
    s.answer("yes");
    CHECK(s.step() == Step::AskName);
    CHECK(s.profile().childName.empty());
}

// Seen on the owner's PC: at "Тебя зовут Андрюша? Правильно?" the child
// named the toy instead; the rules must not take "Давай" as a new name.
void testToyNamedDuringNameConfirmation() {
    brain::MemoryProfileStore store;
    brain::IntroductionScenario s(store, Lang::Ru);
    s.start();
    auto u = said(Intent::Answer);
    u.childName = "Андрюша";
    s.answer("Меня зовут Андрюша.", &u);
    CHECK(s.step() == Step::ConfirmName);
    u = said(Intent::Answer);
    u.toyName = "Красавчик";
    brain::Reply r = s.answer("Давай будем называть тебя, красавчик.", &u);
    CHECK(s.step() == Step::ConfirmToyName);
    CHECK_EQ(s.profile().childName, std::string("Андрюша"));
    CHECK(contains(r.say, "Меня зовут Красавчик, правильно?"));
    CHECK(!contains(r.say, "Давай?"));
    // Without the LLM the rules still read a correction ("нет, Даша").
    brain::IntroductionScenario offline(store, Lang::Ru);
    offline.reset();
    offline.start();
    offline.answer("Меня зовут Маша");
    offline.answer("нет, Даша");
    CHECK(offline.step() == Step::ConfirmName);
}

// Seen in the owner's second voice session: the toy was named before the
// child's name was confirmed, and the model called that "no".
void testToyNamedEarly() {
    brain::MemoryProfileStore store;
    brain::IntroductionScenario s(store, Lang::Ru);
    s.start();
    // Named at the very first question: kept, and the name is asked for.
    auto u = said(Intent::Answer);
    u.toyName = "Кис";
    brain::Reply r = s.answer("Давай тебя будем звать кис.", &u);
    CHECK(s.step() == Step::AskName);
    CHECK(contains(r.say, "Кис! Красивое имя, я его запомню. А теперь скажи: Как тебя зовут?"));
    u = said(Intent::Answer);
    u.childName = "Андрюша";
    r = s.answer("Меня зовут Андрюша.", &u);
    CHECK(s.step() == Step::ConfirmName);
    CHECK(contains(r.say, "Кис"));  // the early nickname is not lost: one question for both
    u = said(Intent::Yes);
    r = s.answer("да", &u);
    CHECK_EQ(s.profile().childName, std::string("Андрюша"));
    CHECK_EQ(s.profile().toyName, std::string("Кис"));
    CHECK(s.step() == Step::AskAge);

    // Named at the confirmation with intent "no": not a correction.
    brain::MemoryProfileStore store2;
    brain::IntroductionScenario s2(store2, Lang::Ru);
    s2.start();
    u = said(Intent::Answer);
    u.childName = "Андрюша";
    s2.answer("Меня зовут Андрюша.", &u);
    u = said(Intent::No);
    u.toyName = "Киса";
    r = s2.answer("Давай будем звать тебя Киса.", &u);
    CHECK(s2.step() == Step::ConfirmToyName);
    CHECK_EQ(s2.profile().childName, std::string("Андрюша"));
    // A real correction still works.
    brain::MemoryProfileStore store3;
    brain::IntroductionScenario s3(store3, Lang::Ru);
    s3.start();
    u = said(Intent::Answer);
    u.childName = "Маша";
    s3.answer("Маша", &u);
    u = said(Intent::No);
    u.childName = "Даша";
    s3.answer("нет, Даша", &u);
    CHECK(s3.step() == Step::ConfirmName);
    CHECK(s3.profile().childName.empty());
}

void testAgeTens() {
    CHECK(brain::parseAge("Мне сорок семь годиков.") == 47);
    CHECK(brain::parseAge("forty seven") == 47);
    CHECK(brain::parseAge("мне семь") == 7);
    // Seen live: the model gave no age for 47, and the rules must not make it 7.
    brain::MemoryProfileStore store;
    brain::IntroductionScenario s(store, Lang::Ru);
    s.start();
    for (const char* line : {"Андрюша", "да", "Киса", "да"}) s.answer(line);
    CHECK(s.step() == Step::AskAge);
    auto u = said(Intent::Answer);
    s.answer("Мне сорок семь годиков.", &u);
    CHECK(s.step() == Step::AskAge);
    CHECK_EQ(s.profile().age, 0);
}

void testMemories() {
    // From the model: at most three, topics checked, unsafe ones dropped.
    const std::string reply = R"({"intent":"chat","reaction":"Ух ты!","remember":[
        {"topic":"pets","fact":"Есть игрушечный динозавр Рекс, он рычит."},
        {"topic":"weather","fact":"Любит дождь."},
        {"topic":"family","fact":"Живёт по адресу Ленина 5."},
        {"topic":"family","fact":"Есть старший брат Петя."},
        {"topic":"likes","fact":"Любит блины."}]})";
    auto u = brain::parseUnderstanding(reply, ctxAt("done", Lang::Ru), "у меня динозавр рекс");
    CHECK(u.has_value());
    if (!u) return;
    CHECK_EQ(u->memories.size(), size_t(3));
    CHECK_EQ(u->memories[0].topic, std::string("pets"));
    CHECK_EQ(u->memories[1].topic, std::string("other"));
    CHECK_EQ(u->memories[2].text, std::string("Есть старший брат Петя."));

    // The profile: no duplicates, a longer version replaces a shorter one,
    // a full list drops the oldest non-concern, and it all survives storage.
    brain::ChildProfile p;
    CHECK(p.remember({"2026-12-14", "pets", "Есть собака"}));
    CHECK(!p.remember({"2026-12-15", "pets", "есть собака"}));
    CHECK(p.remember({"2026-12-15", "pets", "Есть собака Бим"}));
    CHECK_EQ(p.memories.size(), size_t(1));
    CHECK_EQ(p.memories[0].text, std::string("Есть собака Бим"));
    CHECK_EQ(p.memories[0].day, std::string("2026-12-15"));
    CHECK(p.remember({"2026-12-15", "concern", "меня обижают | в саду"}));
    for (size_t i = 0; i < brain::ChildProfile::kMaxMemories + 10; ++i)
        p.remember({"2026-12-16", "likes", "Likes thing number " + std::to_string(1000 + i)});
    CHECK_EQ(p.memories.size(), brain::ChildProfile::kMaxMemories);
    CHECK_EQ(p.memories[0].topic, std::string("concern"));
    const brain::ChildProfile back = brain::ChildProfile::parse(p.serialize());
    CHECK_EQ(back.memories.size(), p.memories.size());
    CHECK_EQ(back.memories[0].text, std::string("меня обижают | в саду"));
    CHECK_EQ(back.memories.back().text, "Likes thing number " + std::to_string(1000 + brain::ChildProfile::kMaxMemories + 9));

    // The scenario dates and saves what the model picked out, and keeps a
    // concern in the child's own words; concerns never go back to a model.
    brain::MemoryProfileStore store;
    brain::IntroductionScenario s(store, Lang::Ru);
    s.setToday("2026-12-14");
    s.start();
    auto name = said(Intent::Answer);
    name.childName = "Маша";
    name.memories.push_back({"", "pets", "Есть кот Мурзик."});
    s.answer("я маша у меня кот мурзик", &name);
    CHECK_EQ(s.profile().memories.size(), size_t(1));
    CHECK_EQ(s.profile().memories[0].day, std::string("2026-12-14"));
    s.answer("меня бьют");
    CHECK_EQ(s.profile().memories.size(), size_t(2));
    CHECK_EQ(s.profile().memories[1].topic, std::string("concern"));
    CHECK_EQ(s.profile().memories[1].text, std::string("меня бьют"));
    std::string saved;
    CHECK(store.load(saved));
    CHECK(contains(saved, "memory=2026-12-14|pets|Есть кот Мурзик."));
    CHECK(contains(saved, "memory=2026-12-14|concern|меня бьют"));
    const std::string msg = brain::userMessage(s.context(), "привет");
    CHECK(contains(msg, "pets: Есть кот Мурзик."));
    CHECK(!contains(msg, "меня бьют"));

    // After the introduction, a changed favourite is stored; a mention is not.
    brain::MemoryProfileStore store2;
    brain::IntroductionScenario d(store2, Lang::En);
    brain::ChildProfile done;
    done.lang = Lang::En;
    done.childName = "Sam";
    done.toyName = "Bobo";
    done.age = 6;
    done.colourId = "green";
    done.animal = "dogs";
    done.introduced = true;
    store2.save(done.serialize());
    d.start();
    auto mention = said(Intent::Chat);
    mention.colourId = "red";
    d.answer("I have a red car", &mention);
    CHECK_EQ(d.profile().colourId, std::string("green"));
    auto changed = said(Intent::Answer);
    changed.colourId = "red";
    changed.reaction = "Red is so bright!";
    d.answer("now my favourite colour is red", &changed);
    CHECK_EQ(d.profile().colourId, std::string("red"));
    CHECK(store2.load(saved) && contains(saved, "colour=red"));
}

void testLinkUsesUnderstander() {
    brain::MemoryProfileStore store;
    brain::IntroductionScenario s(store, Lang::En);
    TextRecognizer rec;
    brain::SilentVoice voice;
    std::vector<std::string> log;
    bridge::LocalBrainLink link(s, rec, voice, 16000,
                                [&log](const char* who, const std::string& t) { log.push_back(std::string(who) + ": " + t); });
    link.setAsyncRecognition(false);
    FakeUnderstander fake;
    link.setUnderstander(&fake);
    link.begin();
    core::BrainReply out;
    CHECK(link.poll(out));

    auto u = said(Intent::Answer);
    u.childName = "Sam";
    fake.answers.push_back(u);
    // The rules are only guessing here, so the model is asked (ADR 0006).
    rec.next = "everyone knows me as sam";
    link.turn({0, 0}, 16000);
    CHECK(link.poll(out));
    CHECK(s.step() == Step::ConfirmName);
    CHECK_EQ(fake.seen.size(), size_t(1));
    CHECK_EQ(fake.seen.back().step, std::string("ask_name"));
    // A plain "yes": the rules are sure, the model is not asked.
    rec.next = "yes";
    link.turn({0, 0}, 16000);
    CHECK(link.poll(out));
    CHECK(s.step() == Step::AskToyName);
    CHECK_EQ(fake.seen.size(), size_t(1));
    // Unsure and the LLM is down: the rules carry on.
    rec.next = "hmm maybe Fluffy";
    link.turn({0, 0}, 16000);
    CHECK(link.poll(out));
    CHECK_EQ(fake.seen.size(), size_t(2));
    CHECK(s.step() == Step::ConfirmToyName);
    CHECK_EQ(s.pending(), std::string("Fluffy"));
    bool sawOffline = false, sawFacts = false, sawSure = false;
    for (const auto& l : log) {
        sawOffline = sawOffline || contains(l, "llm: (offline");
        sawSure = sawSure || contains(l, "llm: (not asked: the rules are sure)");
        sawFacts = sawFacts || contains(l, "llm: intent=answer name=Sam [fake]");
    }
    CHECK(sawOffline);
    CHECK(sawSure);
    CHECK(sawFacts);
    // Nothing heard: the LLM is not asked.
    const size_t asked = fake.seen.size();
    rec.next = "";
    link.turn({0, 0}, 16000);
    CHECK_EQ(fake.seen.size(), asked);
}

// The window's menu turns the LLM off while it is thinking: the answer in
// progress still arrives (the worker holds its own pointer), and the next turn
// uses the rules only.
class GatedUnderstander : public brain::Understander {
public:
    std::shared_future<void> gate;
    std::atomic<int> asked{0};
    const char* name() const override { return "gated"; }
    std::optional<brain::Understanding> understand(const brain::DialogueContext&, const std::string&) override {
        ++asked;
        gate.wait();
        brain::Understanding u;
        u.intent = Intent::Answer;
        u.childName = "Sam";
        u.source = "gated";
        return u;
    }
};

void testLinkUnderstanderOffWhileThinking() {
    brain::MemoryProfileStore store;
    brain::IntroductionScenario s(store, Lang::En);
    TextRecognizer rec;
    brain::SilentVoice voice;
    std::vector<std::string> log;
    bridge::LocalBrainLink link(s, rec, voice, 16000,
                                [&log](const char* who, const std::string& t) { log.push_back(std::string(who) + ": " + t); });
    GatedUnderstander gated;
    std::promise<void> open;
    gated.gate = open.get_future().share();
    link.setUnderstander(&gated);
    link.begin();
    core::BrainReply out;
    CHECK(link.poll(out));

    auto waitReply = [&] {
        for (int i = 0; i < 400; ++i) {
            if (link.poll(out)) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        return false;
    };
    rec.next = "everyone knows me as sam";
    link.turn({0, 0}, 16000);
    for (int i = 0; i < 400 && gated.asked == 0; ++i) {
        link.poll(out);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    CHECK_EQ(gated.asked.load(), 1);
    link.setUnderstander(nullptr);  // the menu: LLM off, mid-thought
    open.set_value();
    CHECK(waitReply());
    CHECK(s.step() == Step::ConfirmName);
    bool sawFacts = false;
    for (const auto& l : log) sawFacts = sawFacts || contains(l, "name=Sam [gated]");
    CHECK(sawFacts);
    // The next turn: rules only, the model is not asked.
    const size_t before = log.size();
    rec.next = "yes";
    link.turn({0, 0}, 16000);
    CHECK(waitReply());
    CHECK_EQ(gated.asked.load(), 1);
    bool llmLine = false;
    for (size_t i = before; i < log.size(); ++i) llmLine = llmLine || contains(log[i], "llm:");
    CHECK(!llmLine);
}

void testSecretsFile() {
    const auto v = sim::Secrets::parse(
        "$GitHubSecrets = [ordered]@{\n"
        "    CLOUDFLARE_API_KEY    = 'abc_123'\n"
        "    WOKWI_CLI_TOKEN       = '<your token>'\n"
        "}\n"
        "$WorkerSecrets = @{ AUTH_SECRET = 'GENERATE' }\n"
        "  GROQ_API_KEY = \"gsk_x\"  # comment\n"
        "$env:GEMINI_API_KEY = 'AIza'\n"
        "# OPENROUTER_API_KEY = 'commented'\n"
        "lower_case = 'no'\n");
    CHECK_EQ(v.size(), size_t(3));
    CHECK_EQ(v.at("CLOUDFLARE_API_KEY"), std::string("abc_123"));
    CHECK_EQ(v.at("GROQ_API_KEY"), std::string("gsk_x"));
    CHECK_EQ(v.at("GEMINI_API_KEY"), std::string("AIza"));
    CHECK(v.find("WOKWI_CLI_TOKEN") == v.end());  // placeholder
    CHECK(v.find("OPENROUTER_API_KEY") == v.end());
}

// Keys in cloud-secrets.local.env win over setup-secrets.local.ps1, one
// provider at a time; the D1 token is no key for a model.
void testCloudSecretsKeys() {
    for (const char* n : {"TOY_SECRETS", "GEMINI_API_KEY", "GOOGLE_API_KEY", "GROQ_API_KEY", "CLOUDFLARE_AI_TOKEN", "CLOUDFLARE_API_KEY", "CLOUDFLARE_ACCOUNT_ID"})
        if (std::getenv(n)) return;  // this computer's own keys would win
    namespace fs = std::filesystem;
    const fs::path home = fs::current_path(), dir = fs::temp_directory_path() / "toy-secrets-test";
    fs::remove_all(dir);
    fs::create_directories(dir);
    std::ofstream(dir / "setup-secrets.local.ps1") << "GEMINI_API_KEY = 'old'\nGROQ_API_KEY = 'groq'\n"
                                                      "CLOUDFLARE_API_KEY = 'ai'\nCLOUDFLARE_ACCOUNT_ID = 'mine'\n";
    std::ofstream(dir / "cloud-secrets.local.env", std::ios::binary)
        << "\xEF\xBB\xBFGEMINI_API_KEY=new\r\nCLOUDFLARE_API_TOKEN=d1\r\nCLOUDFLARE_ACCOUNT_ID=other\r\n";
    fs::current_path(dir);
    const auto s = sim::Secrets::load("", "cloud-secrets.local.env");
    const auto only = sim::Secrets::load("setup-secrets.local.ps1", "cloud-secrets.local.env");
    const auto env = sim::Secrets::load("cloud-secrets.local.env");
    const auto none = sim::Secrets::load("", "missing.env");
    std::ofstream(dir / "cloud-secrets.local.env", std::ios::app) << "CLOUDFLARE_AI_TOKEN=ai2\n";
    const auto both = sim::Secrets::load("", "cloud-secrets.local.env");
    fs::current_path(home);
    fs::remove_all(dir);
    CHECK_EQ(s.get("GEMINI_API_KEY"), std::string("new"));
    CHECK_EQ(s.keySource("gemini"), std::string("cloud-secrets.local.env"));
    CHECK_EQ(s.keySource("groq"), std::string("setup-secrets.local.ps1"));
    CHECK_EQ(s.get("CLOUDFLARE_ACCOUNT_ID"), std::string("mine"));
    CHECK_EQ(s.keySource("cloudflare"), std::string("setup-secrets.local.ps1"));
    CHECK(s.get("CLOUDFLARE_API_TOKEN").empty());
    CHECK(s.keySource("openrouter").empty() && s.keySource("llamacpp").empty());
    CHECK_EQ(only.get("GEMINI_API_KEY"), std::string("old"));
    CHECK_EQ(env.get("GEMINI_API_KEY"), std::string("new"));
    CHECK_EQ(none.get("GEMINI_API_KEY"), std::string("old"));
    CHECK_EQ(both.get("CLOUDFLARE_ACCOUNT_ID"), std::string("other"));
    CHECK(both.get("CLOUDFLARE_API_KEY").empty());
}


void testCompanion() {
    using brain::Activity;
    using brain::activityRequest;
    // Offline requests.
    CHECK(activityRequest("расскажи шутку") == Activity::Joke);
    CHECK(activityRequest("tell me a joke") == Activity::Joke);
    CHECK(activityRequest("загадай загадку") == Activity::Riddle);
    CHECK(activityRequest("загадай число") == Activity::Number);
    CHECK(activityRequest("давай угадывать животных") == Activity::Animal);
    CHECK(activityRequest("давай играть") == Activity::Play);
    CHECK(activityRequest("let's play a game") == Activity::Play);
    CHECK(activityRequest("хватит") == Activity::Stop);
    CHECK(activityRequest("моё любимое животное кошка") == Activity::None);
    CHECK(activityRequest("животные", true) == Activity::Animal);
    CHECK(brain::givesUp("не знаю"));
    CHECK(brain::givesUp("I give up"));
    CHECK(!brain::givesUp("ёлка"));

    // A riddle, solved after a hint, offline.
    brain::Companion c(7);
    auto r = c.turn("загадай загадку", nullptr, Lang::Ru, "Маша");
    CHECK(r && r->expectAnswer && c.playing());
    const brain::GameState g = c.state();
    CHECK_EQ(g.kind, std::string("riddle"));
    CHECK(contains(r->say, g.question));
    r = c.turn("не понимаю", nullptr, Lang::Ru, "Маша");
    CHECK(r && contains(r->say, "Подсказка"));
    // Answer with the first accepted stem of whatever riddle came up.
    std::string answer;
    for (const auto& rd : brain::riddles(Lang::Ru))
        if (rd.question == g.question) answer = rd.answer;
    r = c.turn(answer, nullptr, Lang::Ru, "Маша");
    CHECK(r && contains(r->say, "Правильно") && contains(r->say, "Молодец, Маша!"));
    CHECK(!c.playing());
    // "ещё?" -> another riddle.
    r = c.turn("давай ещё", nullptr, Lang::Ru, "Маша");
    CHECK(r && c.state().kind == "riddle" && c.state().question != g.question);
    r = c.turn("сдаюсь", nullptr, Lang::Ru, "Маша");
    CHECK(r && contains(r->say, "Сыграем ещё?"));
    r = c.turn("нет", nullptr, Lang::Ru, "Маша");
    CHECK(r && !r->expectAnswer && !c.playing());

    // Guess the number: higher / lower until found.
    brain::Companion n(3);
    r = n.turn("guess my number game", nullptr, Lang::En, "Sam");
    CHECK(r && n.state().kind == "number");
    const int target = std::stoi(n.state().answer);
    CHECK(target >= 1 && target <= 10);
    if (target > 1) {
        r = n.turn("one", nullptr, Lang::En, "Sam");
        CHECK(r && r->say == "Higher!");
    }
    if (target < 10) {
        r = n.turn("10", nullptr, Lang::En, "Sam");
        CHECK(r && r->say == "Lower!");
    }
    r = n.turn(std::to_string(target), nullptr, Lang::En, "Sam");
    CHECK(r && contains(r->say, "Well done, Sam!"));

    // Guess the animal with the LLM judging; a chat aside keeps the game.
    brain::Companion a(5);
    auto u = said(Intent::Answer);
    u.activity = Activity::Animal;
    r = a.turn("угадай животное", &u, Lang::Ru, "");
    CHECK(r && a.state().kind == "animal");
    u = said(Intent::Chat);
    u.reaction = "Интересно!";
    CHECK(!a.turn("а у меня кот", &u, Lang::Ru, ""));
    CHECK(a.playing());
    u = said(Intent::Answer);
    u.correct = false;
    u.activity = Activity::Animal;  // repeated by the model: not a new game
    r = a.turn("жираф", &u, Lang::Ru, "");
    CHECK(r && contains(r->say, "ещё подсказка"));
    u.correct = true;
    r = a.turn("кажется это " + a.state().answer, &u, Lang::Ru, "");
    CHECK(r && contains(r->say, "Да! Это"));

    // An LLM joke is used as is; silence in a game asks once, then stops.
    brain::Companion j;
    u = said(Intent::Chat);
    u.activity = Activity::Joke;
    u.reaction = "Почему ёжик колючий? Чтобы его не щекотали!";
    r = j.turn("пошути", &u, Lang::Ru, "");
    CHECK(r && contains(r->say, "ёжик колючий") && contains(r->say, "Рассказать ещё?"));
    r = j.turn("ещё", nullptr, Lang::Ru, "");
    CHECK(r && contains(r->say, "Рассказать ещё?"));
    j.turn("загадку", nullptr, Lang::Ru, "");
    r = j.noAnswer(Lang::Ru);
    CHECK(r && r->expectAnswer && contains(r->say, "Ты тут?"));
    r = j.noAnswer(Lang::Ru);
    CHECK(r && !r->expectAnswer && !j.playing());
    j.turn("хватит", nullptr, Lang::Ru, "");
    CHECK(!j.noAnswer(Lang::Ru));

    // In the scenario: the greeting recalls a memory and offers games; a guess
    // is not a new favourite animal; the parser keeps game fields to games.
    brain::MemoryProfileStore store;
    brain::ChildProfile p;
    p.childName = "Маша";
    p.toyName = "Пушок";
    p.age = 5;
    p.animal = "котики";
    p.introduced = true;
    p.remember({"2026-12-13", "pets", "Есть собака Шарик."});
    p.remember({"2026-12-13", "concern", "секрет"});
    store.save(p.serialize());
    brain::IntroductionScenario s(store, Lang::Ru);
    auto greet = s.start();
    CHECK(greet.expectAnswer);
    CHECK(contains(greet.say, "У тебя есть собака Шарик"));
    CHECK(!contains(greet.say, "секрет"));
    CHECK(contains(greet.say, "загадки"));
    auto sr = s.answer("да");  // yes to the offer: some game starts
    CHECK(sr.expectAnswer && s.companion().playing());
    CHECK(!s.context().gameKind.empty() && !s.context().gameAnswer.empty());
    s.answer("хватит");
    sr = s.answer("загадай про животное");
    CHECK(s.context().gameKind == "animal");
    u = said(Intent::Answer);
    u.animal = "лиса";
    u.correct = false;
    s.answer("лиса", &u);
    CHECK_EQ(s.profile().animal, std::string("котики"));

    brain::DialogueContext ctx = s.context();
    const std::string msg = brain::userMessage(ctx, "лиса");
    CHECK(contains(msg, "\"game\":{\"kind\":\"animal\""));
    auto parsed = brain::parseUnderstanding(
        R"({"intent":"answer","animal":"лиса","activity":"none","correct":true,"reaction":"Да!"})", ctx, "лиса");
    CHECK(parsed && parsed->correct && *parsed->correct && parsed->animal.empty());
    ctx.gameKind.clear();
    parsed = brain::parseUnderstanding(R"({"intent":"chat","activity":"joke","correct":true,"reaction":"Ха!"})", ctx,
                                       "пошути");
    CHECK(parsed && parsed->activity == Activity::Joke && !parsed->correct);
    ctx.step = "ask_age";
    parsed = brain::parseUnderstanding(R"({"intent":"chat","activity":"joke","reaction":"Ха!"})", ctx, "пошути");
    CHECK(parsed && parsed->activity == Activity::None);

    // Giving up a guess is never a restart, even when the model says so.
    s.answer("хватит");
    s.answer("загадай про животное");
    CHECK(s.companion().playing());
    u = said(Intent::Restart);
    sr = s.answer("сдаюсь", &u);
    CHECK_EQ(s.profile().childName, std::string("Маша"));
    CHECK(s.profile().introduced);
    CHECK(!contains(sr.say, "Как тебя зовут"));
}

}  // namespace

void testAgeBands() {
    using brain::AgeBand;
    CHECK(brain::bandForAge(0) == AgeBand::ThreeFour);  // unknown: talk simply
    CHECK(brain::bandForAge(1) == AgeBand::Two);
    CHECK(brain::bandForAge(2) == AgeBand::Two);
    CHECK(brain::bandForAge(4) == AgeBand::ThreeFour);
    CHECK(brain::bandForAge(5) == AgeBand::FiveSix);
    CHECK(brain::bandForAge(8) == AgeBand::SevenEight);
    CHECK(brain::bandForAge(13) == AgeBand::NinePlus);
    AgeBand b;
    CHECK(brain::parseAgeBand("3-4", b) && b == AgeBand::ThreeFour);
    CHECK(brain::parseAgeBand("9-10+", b) && b == AgeBand::NinePlus);
    CHECK(!brain::parseAgeBand("11-12", b));
    // Numbers grow with the band.
    CHECK(brain::rules(AgeBand::Two).numberMax == 3);
    CHECK(brain::rules(AgeBand::NinePlus).numberMax == 100);

    // A year later the child is a year older; a pinned band wins.
    CHECK(brain::yearsBetween("2026-12-14", "2027-12-13") == 0);
    CHECK(brain::yearsBetween("2026-12-14", "2027-12-14") == 1);
    CHECK(brain::yearsBetween("garbage", "2027-12-14") == 0);
    brain::ChildProfile p;
    p.age = 4;
    p.ageSet = "2026-12-14";
    CHECK(brain::currentAge(p, "2028-01-01") == 5);
    CHECK(brain::bandFor(p, "2026-12-14") == AgeBand::ThreeFour);
    CHECK(brain::bandFor(p, "2028-12-14") == AgeBand::FiveSix);
    p.bandOverride = "2";
    CHECK(brain::bandFor(p, "2028-12-14") == AgeBand::Two);
    // Saved with the profile.
    const brain::ChildProfile q = brain::ChildProfile::parse(p.serialize());
    CHECK_EQ(q.ageSet, std::string("2026-12-14"));
    CHECK_EQ(q.bandOverride, std::string("2"));
    // A birthday from the parent app decides the age, and knows its day.
    brain::ChildProfile bd;
    bd.age = 4;
    bd.ageSet = "2026-12-14";
    bd.birthday = "2021-05-17";
    CHECK(brain::currentAge(bd, "2026-12-14") == 5);
    CHECK(brain::currentAge(bd, "2027-05-17") == 6);
    CHECK(brain::isBirthday(bd, "2027-05-17"));
    CHECK(!brain::isBirthday(bd, "2027-05-18"));
    bd.birthday = "bad";
    CHECK(brain::currentAge(bd, "2026-12-14") == 4);
    CHECK(!brain::isBirthday(bd, "2027-05-17"));

    CHECK(brain::syllables("замечательно") == 5);
    CHECK(brain::syllables("кот") == 1);
    CHECK(brain::syllables("dinosaur") == 3);
}

void testFitToBand() {
    using brain::AgeBand;
    using brain::safety::fitToBand;
    const auto& two = brain::rules(AgeBand::Two);
    const auto& three = brain::rules(AgeBand::ThreeFour);
    const auto& nine = brain::rules(AgeBand::NinePlus);
    CHECK_EQ(fitToBand("Ой, котик! Мяу!", Lang::Ru, two, 3), std::string("Ой, котик! Мяу!"));
    // Cut at the first sentence that is too long for the age.
    CHECK_EQ(fitToBand("Котики мягкие! Они очень любят спать на тёплом солнышке у окна.", Lang::Ru, three, 3),
             std::string("Котики мягкие!"));
    CHECK_EQ(fitToBand("Котики мягкие! Они очень любят спать на тёплом солнышке у окна.", Lang::Ru, nine, 3),
             std::string("Котики мягкие! Они очень любят спать на тёплом солнышке у окна."));
    // Nothing fits: dropped (the scripted line is used).
    CHECK(fitToBand("Котики очень любят спать на тёплом солнышке у окна весь день.", Lang::Ru, three, 3).empty());
    // Too many long words for a three-year-old.
    CHECK(fitToBand("Замечательно! Удивительно интересно!", Lang::Ru, three, 3).empty());
    // Young children: no skeletons or death; older ones may hear of a friendly ghost.
    CHECK(fitToBand("Это был скелет.", Lang::Ru, three, 3).empty());
    CHECK(fitToBand("A friendly ghost lives here.", Lang::En, three, 3).empty());
    CHECK(!fitToBand("A friendly ghost lives here.", Lang::En, nine, 3).empty());
    CHECK(!fitToBand("It is warm today.", Lang::En, three, 3).empty());  // "warm" is not "war"
    // Sentence count: the band's and the caller's limit.
    CHECK_EQ(fitToBand("Да! Да! Да!", Lang::Ru, nine, 2), std::string("Да! Да!"));

    // The parser cuts a model's reply to the child's band.
    brain::DialogueContext ctx = ctxAt("done", Lang::Ru);
    ctx.band = AgeBand::Two;
    auto u = brain::parseUnderstanding(
        R"({"intent":"chat","lang":"ru","reaction":"Котик! Котики очень любят играть с клубочком ниток весь вечер."})", ctx,
        "у меня котик");
    CHECK(u && u->reaction == "Котик!");
}

// Feedback of December 23, 2026 (#6): the toy began a tale for a four-year-old,
// and the model's next sentences were thrown away as too long.
void testTaleGoesOn() {
    for (const char* s : {"А дальше.", "дальше", "Окей, птичка умела летать, а дальше", "Вот продолжай.", "и что потом?",
                          "а потом?", "ты же мне сказку рассказывал", "and then?", "go on", "what happened next"})
        CHECK(brain::asksToGoOn(s));
    for (const char* s : {"а потом мы пошли домой", "мы живём дальше от школы", "я рассказывал маме", "расскажи сказку",
                          "then we went home", ""})
        CHECK(!brain::asksToGoOn(s));
    CHECK(brain::asksForTale("Расскажи мне сказку на ночь."));
    CHECK(brain::asksForTale("tell me a story"));
    CHECK(!brain::asksForTale("у меня есть кот"));

    brain::DialogueContext ctx = ctxAt("done", Lang::Ru);
    ctx.band = brain::AgeBand::ThreeFour;
    const auto said = [&ctx](const std::string& utterance, const std::string& reaction) {
        const auto u = brain::parseUnderstanding(
            R"({"intent":"answer","lang":"ru","activity":"none","reaction":")" + reaction + "\"}", ctx, utterance);
        return u ? u->reaction : std::string("?");
    };
    const std::string dolphin = "Тучка полетела к синему морю и встретила весёлого дельфина.";
    const std::string friends = "Жил-была тучка, и она полетела над зелёным лесом искать новых друзей.";
    const std::string rainbow = "Маленькая тучка летела на восток и увидела весёлую радугу!";
    const std::string goOn = "Не ну ты же мне сказку рассказывал про тучку, которая любила летать. Вот продолжай.";
    CHECK_EQ(said("Окей, птичка умела летать, а дальше", dolphin), dolphin);
    CHECK_EQ(said(goOn, friends), friends);
    CHECK_EQ(said("А дальше.", rainbow), rainbow);
    // Only for a tale, and not without a limit.
    CHECK(said("у меня есть тучка", dolphin).empty());
    CHECK(said("А дальше.", "Тучка полетела к синему морю и встретила там весёлого дельфина и его друзей китов.").empty());

    // While the toy waits for a choice of game, "продолжай" is not a request
    // for a built-in tale, unless the model has no words of its own.
    for (const bool words : {true, false}) {
        brain::Companion c;
        c.setBand(brain::AgeBand::ThreeFour);
        c.offer(Lang::Ru);
        brain::Understanding u;
        u.intent = brain::Intent::Answer;
        if (words) u.reaction = friends;
        const auto r = c.turn(goOn, &u, Lang::Ru, "Маша");
        CHECK(words ? !r : r && r->source.rfind("story.ru.", 0) == 0);
        if (words) CHECK(!c.playing());
    }
    // A plain request still starts one.
    brain::Companion c;
    c.offer(Lang::Ru);
    brain::Understanding u;
    u.reaction = "Хорошо!";
    const auto r = c.turn("расскажи сказку", &u, Lang::Ru, "Маша");
    CHECK(r && r->source.rfind("story.ru.", 0) == 0);
}

void testFeedbackBook() {
    brain::FeedbackBook book;
    brain::SaidLine joke{"Почему рыбки не играют в футбол? Они боятся сетки!", Lang::Ru, "joke.ru.1"};
    auto n = book.mark(joke, brain::MarkReason::NotFunny, "Маша", "не поняла про сетку", "", "3-4", "2026-12-14");
    CHECK(n && n->child.empty());  // not funny: the whole family
    brain::SaidLine hard{"Фотосинтез помогает растениям расти.", Lang::Ru, "llm:groq/x"};
    n = book.mark(hard, brain::MarkReason::TooHard, "Маша", "", "Цветочкам нужно солнышко.", "3-4", "2026-12-14");
    CHECK(n && n->child == "Маша");  // too hard: only this child
    CHECK(!book.mark({"", Lang::Ru, "script"}, brain::MarkReason::Rude, "Маша", "", "", "3-4", "2026-12-14"));
    // A field separator in a note does not break the file.
    book.mark({"Ну и ладно.", Lang::Ru, "script"}, brain::MarkReason::Rude, "Маша", "a|b", "", "3-4", "2026-12-14",
              false);

    CHECK_EQ(book.forChild("Маша").size(), size_t{3});
    CHECK_EQ(book.forChild("Петя").size(), size_t{1});  // only the family-wide one
    CHECK(book.blockedItems("Петя").count("joke.ru.1") == 1);
    CHECK(book.blockedItems("Маша").count("llm:groq/x") == 0);  // models' words are not items
    CHECK(book.repeatsMarked("Фотосинтез помогает растениям расти!", "Маша"));
    CHECK(!book.repeatsMarked("Фотосинтез помогает растениям расти!", "Петя"));

    const brain::FeedbackBook again = brain::FeedbackBook::parse(book.serialize());
    CHECK_EQ(again.notes().size(), size_t{3});
    CHECK_EQ(again.notes()[1].better, std::string("Цветочкам нужно солнышко."));
    CHECK_EQ(again.notes()[2].note, std::string("a b"));
    CHECK_EQ(again.notes()[2].child, std::string("Маша"));  // scope set by hand

    // Switched off: no longer applied.
    book.notes()[0].active = false;
    CHECK(book.blockedItems("Петя").empty());
    // Marking the same line again replaces the note.
    book.mark(joke, brain::MarkReason::Scary, "Маша", "", "", "3-4", "2026-12-14");
    CHECK_EQ(book.notes().size(), size_t{3});
}

void testLongNotes() {
    brain::FeedbackBook b;
    std::string note;
    for (int i = 0; i < 120; ++i) note += "слово ";  // 720 characters
    const auto n = b.mark({"Линия", Lang::Ru, "script"}, brain::MarkReason::Other, "", note, note, "3-4", "2026-12-22");
    CHECK(n && brain::toU32(n->note).size() == 500 && brain::toU32(n->better).size() == 500);
    const brain::FeedbackBook again = brain::FeedbackBook::parse(b.serialize());
    CHECK_EQ(again.notes()[0].note, n->note);
    brain::DialogueContext ctx;
    ctx.notes = b.forChild("");
    CHECK(!contains(brain::systemPrompt(ctx), n->note));  // shortened there
    CHECK(contains(brain::systemPrompt(ctx), "слово…"));
}

void testPromptBandAndNotes() {
    brain::DialogueContext ctx = ctxAt("done", Lang::Ru);
    ctx.band = brain::AgeBand::NinePlus;
    ctx.age = 9;
    std::string p = brain::systemPrompt(ctx);
    CHECK(contains(p, "Age band 9-10 (the child is 9)"));
    CHECK(contains(p, "at most 20 words"));
    CHECK(!contains(p, "marked these lines"));
    CHECK(contains(brain::systemPrompt(), "Age band 3-4 (age not known yet)"));

    brain::FeedbackBook book;
    book.mark({"Фотосинтез помогает растениям расти.", Lang::Ru, "llm:groq/x"}, brain::MarkReason::TooHard, "Маша",
              "слишком сложно", "Цветочкам нужно солнышко.", "3-4", "2026-12-14");
    ctx.notes = book.forChild("Маша");
    p = brain::systemPrompt(ctx);
    CHECK(contains(p, "marked these lines"));
    CHECK(contains(p, "\"Фотосинтез помогает растениям расти.\": too hard"));
    CHECK(contains(p, "instead say something like \"Цветочкам нужно солнышко.\""));
    CHECK(contains(p, "never relax the safety rules"));
    CHECK(!contains(p, "never to bring up"));

    // Topics a grown-up set in the parent app.
    ctx.profile.avoidTopics = {"смерть", "monsters"};
    p = brain::systemPrompt(ctx);
    CHECK(contains(p, "never to bring up these topics"));
    CHECK(contains(p, "\"смерть\"; \"monsters\";"));

    // A model that says a marked line again is not heard.
    auto u = brain::parseUnderstanding(
        R"({"intent":"chat","lang":"ru","reaction":"Фотосинтез помогает растениям расти!"})", ctx, "а цветы");
    CHECK(u && u->reaction.empty());
}

// The current word item of a running game, found by its question.
const brain::WordItem* currentWordItem(const brain::Companion& c, Lang lang) {
    const brain::GameState st = c.state();
    const brain::WordGame* g = brain::findWordGame(st.kind);
    if (!g) return nullptr;
    for (const auto& it : brain::wordItems(*g, lang))
        if (contains(st.question, it.prompt)) return &it;
    return nullptr;
}

void testWordGames() {
    using brain::Activity;
    using brain::activityRequest;
    // Offline requests for each word game, and nothing new from everyday talk.
    CHECK(activityRequest("давай играть в съедобное несъедобное") == Activity::Eat);
    CHECK(activityRequest("let's play can you eat it") == Activity::Eat);
    CHECK(activityRequest("я хочу есть") == Activity::None);
    CHECK(activityRequest("давай в бывает не бывает") == Activity::Silly);
    CHECK(activityRequest("silly or true") == Activity::Silly);
    CHECK(activityRequest("доскажи словечко") == Activity::Rhyme);
    CHECK(activityRequest("finish the rhyme") == Activity::Rhyme);
    CHECK(activityRequest("поиграем в детёнышей животных") == Activity::Babies);
    CHECK(activityRequest("baby animals") == Activity::Babies);
    CHECK(activityRequest("скажи наоборот") == Activity::Opposites);
    CHECK(activityRequest("let's do opposites") == Activity::Opposites);
    CHECK(activityRequest("назови ласково") == Activity::Diminutive);
    CHECK(activityRequest("давай один много") == Activity::Plural);
    CHECK(activityRequest("поиграем в цвета") == Activity::Colour);
    CHECK(activityRequest("мой любимый цвет синий") == Activity::None);
    CHECK(activityRequest("наоборот", true) == Activity::Opposites);
    Activity a;
    CHECK(brain::parseActivity("opposites", a) && a == Activity::Opposites);
    CHECK(std::string(brain::toString(Activity::Rhyme)) == "rhyme");

    // Every game has items with answers in Russian, and in English except «назови ласково».
    for (const auto& g : brain::wordGames()) {
        if (g.engine == brain::WordEngine::Homework) continue;  // the child brings the sums
        CHECK(!brain::wordItems(g, Lang::Ru).empty() || g.engine == brain::WordEngine::Maths);
        CHECK(std::string(g.id) == "diminutive" || g.engine == brain::WordEngine::Maths ||
              !brain::wordItems(g, Lang::En).empty());
        for (Lang l : {Lang::Ru, Lang::En})
            for (const auto& it : brain::wordItems(g, l)) {
                CHECK(it.prompt && *it.prompt && it.answer && *it.answer);
                const bool answers = g.engine == brain::WordEngine::Gap ||
                                     (g.engine == brain::WordEngine::Transform && std::string(g.id) != "quiz") ||
                                     g.engine == brain::WordEngine::Colour;
                if (g.engine == brain::WordEngine::Three) CHECK(it.steps.size() >= 6);
                if (answers) CHECK(!it.stems.empty());
                if (g.engine == brain::WordEngine::Story || g.engine == brain::WordEngine::Builder)
                    CHECK(it.steps.size() >= 3);
            }
    }

    // «Съедобное — несъедобное», five rounds at 3-4, right answers each time.
    brain::Companion c(9);
    c.setBand(brain::AgeBand::ThreeFour);
    auto r = c.turn("давай играть в съедобное несъедобное", nullptr, Lang::Ru, "Маша");
    CHECK(r && r->expectAnswer && c.playing() && c.state().kind == "eat");
    CHECK(r && contains(r->say, "Это едят?") && r->source.rfind("eat.ru.", 0) == 0);
    for (int i = 0; i < 5; ++i) {
        const brain::WordItem* it = currentWordItem(c, Lang::Ru);
        CHECK(it != nullptr);
        if (!it) break;
        CHECK_EQ(c.state().answer, std::string(it->yes ? "yes" : "no"));
        r = c.turn(it->yes ? "да, едят" : "нет, это несъедобное", nullptr, Lang::Ru, "Маша");
        CHECK(r && contains(r->say, "Правильно!") && contains(r->say, it->answer));
    }
    CHECK(r && contains(r->say, "Сыграем ещё?") && contains(r->say, "Молодец, Маша!") && !c.playing());
    r = c.turn("ещё", nullptr, Lang::Ru, "Маша");
    CHECK(r && c.state().kind == "eat");
    // A wrong answer at 3-4 is never called wrong.
    const brain::WordItem* it = currentWordItem(c, Lang::Ru);
    r = c.turn(it && it->yes ? "нет" : "да", nullptr, Lang::Ru, "Маша");
    CHECK(r && contains(r->say, "Хм!") && !contains(r->say, "нет!"));
    // Something unclear: asked for yes or no, then the toy plays on.
    r = c.turn("ой", nullptr, Lang::Ru, "Маша");
    CHECK(r && contains(r->say, "Скажи «да» или «нет»"));
    r = c.turn("ой", nullptr, Lang::Ru, "Маша");
    CHECK(r && r->expectAnswer && c.playing());
    r = c.turn("хватит", nullptr, Lang::Ru, "Маша");
    CHECK(r && !c.playing());

    // «Бывает — не бывает» in English with "silly" and "true".
    brain::Companion e(4);
    e.setBand(brain::AgeBand::FiveSix);
    r = e.turn("let's play silly or true", nullptr, Lang::En, "Sam");
    it = currentWordItem(e, Lang::En);
    CHECK(r && it && contains(r->say, "True or silly?"));
    r = e.turn(it && it->yes ? "that's true" : "that's silly", nullptr, Lang::En, "Sam");
    CHECK(r && contains(r->say, "Right!"));
    it = currentWordItem(e, Lang::En);
    r = e.turn(it && it->yes ? "no it isn't" : "yes", nullptr, Lang::En, "Sam");
    CHECK(r && contains(r->say, "Not quite!"));

    // Opposites at 5-6: a miss gets a hint with the first letter, then the word.
    brain::Companion o(2);
    o.setBand(brain::AgeBand::FiveSix);
    r = o.turn("скажи наоборот", nullptr, Lang::Ru, "");
    it = currentWordItem(o, Lang::Ru);
    CHECK(r && it);
    r = o.turn("жираф", nullptr, Lang::Ru, "");
    CHECK(r && contains(r->say, "Подсказка: начинается на «") && o.playing());
    r = o.turn("жираф", nullptr, Lang::Ru, "");
    CHECK(r && it && contains(r->say, std::string("Там слово «") + it->answer + "»"));
    it = currentWordItem(o, Lang::Ru);
    if (it) {
        r = o.turn(it->stems.front(), nullptr, Lang::Ru, "");
        CHECK(r && contains(r->say, "Правильно!"));
    }
    // A model that judged the answer right is believed.
    it = currentWordItem(o, Lang::Ru);
    brain::Understanding u;
    u.intent = brain::Intent::Answer;
    u.correct = true;
    r = o.turn("ну это самое", &u, Lang::Ru, "");
    CHECK(r && it && contains(r->say, std::string("Да, «") + it->answer));
    // Talking about something else: the game waits and reminds.
    brain::Understanding chat;
    chat.intent = brain::Intent::Chat;
    CHECK(!o.turn("а у меня есть кот", &chat, Lang::Ru, ""));
    CHECK(o.playing() && contains(o.reminder(Lang::Ru), o.state().question));

    // Finish the rhyme at 3-4: a miss gets the word at once, kindly.
    brain::Companion g(6);
    g.setBand(brain::AgeBand::ThreeFour);
    r = g.turn("доскажи словечко", nullptr, Lang::Ru, "");
    it = currentWordItem(g, Lang::Ru);
    CHECK(r && it && contains(r->say, "…"));
    r = g.turn("слон", nullptr, Lang::Ru, "");
    CHECK(r && contains(r->say, "Хорошая попытка!") && it && contains(r->say, it->answer));

    // The colour game shows the colour on the screen.
    brain::Companion k(8);
    k.setBand(brain::AgeBand::Two);
    r = k.turn("поиграем в цвета", nullptr, Lang::Ru, "");
    CHECK(r && r->show == brain::CompanionReply::Show::Colour && r->rgb != 0);
    it = currentWordItem(k, Lang::Ru);
    const brain::Colour* col = it ? brain::findColour(it->stems.front()) : nullptr;
    CHECK(col && col->rgb == r->rgb);
    if (col) {
        r = k.turn(std::string("это ") + col->ru, nullptr, Lang::Ru, "");
        CHECK(r && contains(r->say, "Правильно!"));
    }
    // Three rounds for a two-year-old.
    k.turn("не знаю", nullptr, Lang::Ru, "");
    r = k.turn("не знаю", nullptr, Lang::Ru, "");
    CHECK(r && contains(r->say, "Сыграем ещё?"));

    // «Назови ласково» exists only in Russian: English gets opposites.
    brain::Understanding ask;
    ask.activity = Activity::Diminutive;
    brain::Companion d2(1);
    r = d2.turn("say it kindly", &ask, Lang::En, "");
    CHECK(r && contains(r->say, "only in Russian") && d2.state().kind == "opposites");

    // A marked item is never asked again.
    brain::Companion m(3);
    std::set<std::string> blocked;
    for (size_t i = 1; i < brain::findWordGame("opposites")->ru.size(); ++i) blocked.insert("opposites.ru." + std::to_string(i));
    m.setBlocked(blocked);
    for (int i = 0; i < 3; ++i) {
        r = m.turn("скажи наоборот", nullptr, Lang::Ru, "");
        CHECK(r && r->source == "opposites.ru.0");
        m.stop();
    }

    // Offers name riddles and games that suit the band; "да" starts one.
    brain::Companion f(12);
    f.setBand(brain::AgeBand::ThreeFour);
    const std::string offer = f.offer(Lang::Ru);
    CHECK(contains(offer, "загадки") && contains(offer, " или в "));
    r = f.turn("да", nullptr, Lang::Ru, "");
    CHECK(r && f.playing());
    brain::Companion p(13);
    p.setBand(brain::AgeBand::NinePlus);
    for (int i = 0; i < 6; ++i) {
        const std::string o9 = p.offer(Lang::En);
        CHECK(!contains(o9, "can you eat it") && !contains(o9, "what colour"));
    }
    r = p.turn("let's play", nullptr, Lang::En, "");
    CHECK(r && contains(r->say, "riddles") && contains(r->say, "Which one?"));

    // The prompt carries topics for the band; a word-game guess is not a fact.
    brain::DialogueContext ctx = ctxAt("done", Lang::Ru);
    ctx.band = brain::AgeBand::ThreeFour;
    CHECK(contains(brain::systemPrompt(ctx), "bring up one of these topics: pets and animals"));
    CHECK(contains(brain::systemPrompt(ctx), "Steer kindly away from: scary or sad things"));
    ctx.gameKind = "colour";
    ctx.gameQuestion = "Какой это цвет?";
    ctx.gameAnswer = "синий";
    auto pu = brain::parseUnderstanding(R"({"intent":"answer","lang":"ru","colour":"blue","correct":true})", ctx,
                                        "синий");
    CHECK(pu && pu->colourId.empty() && pu->correct && *pu->correct);
}

void testTalkGames() {
    using brain::Activity;
    using brain::activityRequest;
    CHECK(activityRequest("расскажи сказку") == Activity::Story);
    CHECK(activityRequest("tell me a story") == Activity::Story);
    CHECK(activityRequest("давай сочиним сказку") == Activity::Build);
    CHECK(activityRequest("let's make up a story") == Activity::Build);
    CHECK(activityRequest("давай играть в доктора") == Activity::Pretend);
    CHECK(activityRequest("let's play pretend") == Activity::Pretend);
    CHECK(activityRequest("давай поиграем в что лучше") == Activity::Choose);
    CHECK(activityRequest("would you rather") == Activity::Choose);
    CHECK(activityRequest("что лучше суп или каша") == Activity::None);
    CHECK(activityRequest("давай пофантазируем") == Activity::WhatIf);
    CHECK(activityRequest("what if it rains") == Activity::None);

    // A story with questions at 3-4: every answer is welcome, then the ending.
    brain::Companion c(5);
    c.setBand(brain::AgeBand::ThreeFour);
    auto r = c.turn("расскажи сказку", nullptr, Lang::Ru, "Маша");
    CHECK(r && r->expectAnswer && c.state().kind == "story" && c.state().answer.empty());
    CHECK(r && contains(r->say, "Слушай сказку!") && contains(r->say, "?"));
    const std::string q1 = c.state().question;
    r = c.turn("бабушку", nullptr, Lang::Ru, "Маша");
    CHECK(r && contains(r->say, "Интересно!") && c.state().question != q1);
    // A model's warm words are used in place of the fixed ones.
    brain::Understanding u;
    u.intent = brain::Intent::Chat;
    u.reaction = "Какая хорошая мысль!";
    r = c.turn("собачку позовёт", &u, Lang::Ru, "Маша");
    CHECK(r && contains(r->say, "Какая хорошая мысль!") && c.playing());
    r = c.turn("не знаю", nullptr, Lang::Ru, "Маша");
    CHECK(r && contains(r->say, "Ничего!") && contains(r->say, "Конец!") &&
          contains(r->say, "Рассказать ещё сказку?") && !c.playing());

    // Pretend play in English never says "story".
    brain::Companion p(3);
    r = p.turn("let's play doctor", nullptr, Lang::En, "");
    CHECK(r && p.state().kind == "pretend" && contains(r->say, "Let's play pretend!"));
    for (int i = 0; i < 3; ++i) r = p.turn("a bandage", nullptr, Lang::En, "");
    CHECK(r && contains(r->say, "Shall we play again?"));

    // Would you rather at 7-8: "why?" once, then the toy's own choice.
    brain::Companion w(7);
    w.setBand(brain::AgeBand::SevenEight);
    r = w.turn("would you rather", nullptr, Lang::En, "Sam");
    CHECK(r && w.state().kind == "choose" && contains(r->say, "Would you rather"));
    r = w.turn("fly", nullptr, Lang::En, "Sam");
    CHECK(r && contains(r->say, "Why?"));
    r = w.turn("because it's fun", nullptr, Lang::En, "Sam");
    CHECK(r && w.playing() && contains(r->say, "Would you rather"));
    // A reason given straight away needs no "why".
    r = w.turn("the castle because it's big", nullptr, Lang::En, "Sam");
    CHECK(r && !contains(r->say, "Why?"));
    r = w.turn("ice cream because yum", nullptr, Lang::En, "Sam");
    CHECK(r && contains(r->say, "Shall we play again?") && contains(r->say, "Well done, Sam!"));
    // At 5-6 there is no "why".
    brain::Companion w5(7);
    w5.setBand(brain::AgeBand::FiveSix);
    w5.turn("давай поиграем в что лучше", nullptr, Lang::Ru, "");
    r = w5.turn("летать", nullptr, Lang::Ru, "");
    CHECK(r && !contains(r->say, "А почему?") && contains(r->say, "Что лучше"));

    // What if: offered from seven only.
    brain::Companion f(2);
    f.setBand(brain::AgeBand::FiveSix);
    for (int i = 0; i < 8; ++i) CHECK(!contains(f.offer(Lang::Ru), "что было бы"));

    // A story made together: the child's line, the toy's line, then the ending.
    brain::Companion b(4);
    b.setBand(brain::AgeBand::FiveSix);
    r = b.turn("давай сочиним сказку", nullptr, Lang::Ru, "");
    CHECK(r && b.state().kind == "build" && contains(r->say, "А что было дальше?"));
    r = b.turn("он нашёл фонарик", nullptr, Lang::Ru, "");
    CHECK(r && contains(r->say, "А что было дальше?"));
    brain::Understanding cont;
    cont.intent = brain::Intent::Chat;
    cont.reaction = "И фонарик засветился ярко-ярко.";
    r = b.turn("фонарик был волшебный", &cont, Lang::Ru, "");
    CHECK(r && contains(r->say, "И фонарик засветился ярко-ярко."));
    r = b.turn("и все пошли домой", nullptr, Lang::Ru, "");
    CHECK(r && contains(r->say, "Конец!") && contains(r->say, "Сочиним ещё одну?"));
    r = b.turn("давай", nullptr, Lang::Ru, "");
    CHECK(r && b.state().kind == "build");

    // The prompt tells the model how to react in these games.
    CHECK(contains(brain::systemPrompt(), "When game.kind is build"));
    CHECK(contains(brain::systemPrompt(), "story = wants a story told"));
}

void testListGames() {
    using brain::Activity;
    using brain::activityRequest;
    CHECK(activityRequest("давай слова по цепочке") == Activity::Chain);
    CHECK(activityRequest("let's play the word chain") == Activity::Chain);
    CHECK(activityRequest("давай в города") == Activity::Cities);
    CHECK(activityRequest("play cities") == Activity::Cities);
    CHECK(activityRequest("я живу в большом городе") == Activity::None);
    CHECK(activityRequest("назови три фрукта") == Activity::Three);
    CHECK(activityRequest("name three") == Activity::Three);
    CHECK(activityRequest("я беру в поход мяч") == Activity::Picnic);
    CHECK(activityRequest("let's play picnic") == Activity::Picnic);
    CHECK(activityRequest("летом мы пойдём в поход") == Activity::None);

    // The animal chain at 7-8: the toy's last letter, skipping ь in Russian.
    brain::Companion c(21);
    c.setBand(brain::AgeBand::SevenEight);
    auto r = c.turn("давай слова по цепочке", nullptr, Lang::Ru, "Маша");
    CHECK(r && c.state().kind == "chain" && contains(r->say, "Тебе на «"));
    CHECK(contains(c.state().answer, "животное на букву"));
    // Answer with a list animal that starts with the letter asked for.
    auto answerFor = [&](const brain::Companion& comp) {
        const std::string q = comp.state().question;  // "Тебе на «к»."
        const size_t a = q.find("«"), b = q.find("»");
        const std::string letter = q.substr(a + 2, b - a - 2);
        for (const auto& it : brain::findWordGame("chain")->ru)
            if (std::string(it.prompt).rfind(letter, 0) == 0 && !contains(r->say, it.prompt)) return std::string(it.prompt);
        return std::string();
    };
    std::string w = answerFor(c);
    CHECK(!w.empty());
    r = c.turn("это " + w, nullptr, Lang::Ru, "Маша");
    CHECK(r && (contains(r->say, "Отлично!") || contains(r->say, "Сдаюсь")));
    if (c.playing()) {
        // A word on the wrong letter, then the same word again.
        r = c.turn("зебра", nullptr, Lang::Ru, "Маша");
        CHECK(r && (contains(r->say, "Нужно на букву") || contains(r->say, "Отлично!")));
        r = c.turn(w, nullptr, Lang::Ru, "Маша");
        CHECK(r && (contains(r->say, "Такое уже было") || contains(r->say, "Нужно на букву") || !c.playing()));
    }
    c.stop();
    // "Не знаю" ends with a word the child could have said.
    r = c.turn("давай слова по цепочке", nullptr, Lang::Ru, "Маша");
    r = c.turn("не знаю", nullptr, Lang::Ru, "Маша");
    CHECK(r && contains(r->say, "Можно было сказать «") && contains(r->say, "Сыграем ещё?"));
    // The letter rule: soft sign and й are skipped.
    brain::Companion d(1);
    d.setBand(brain::AgeBand::NinePlus);
    r = d.turn("play cities", nullptr, Lang::En, "");
    CHECK(r && d.state().kind == "cities" && contains(r->say, "Your letter is"));

    // Name three: three fruits are counted in any form; the toy names three others.
    brain::Companion t3(5);
    t3.setBand(brain::AgeBand::FiveSix);
    r = t3.turn("назови три", nullptr, Lang::Ru, "");
    CHECK(r && t3.state().kind == "three");
    const brain::WordItem* cat = nullptr;
    for (const auto& it : brain::findWordGame("three")->ru)
        if (contains(r->say, it.prompt)) cat = &it;
    CHECK(cat != nullptr);
    if (cat) {
        r = t3.turn(std::string(cat->steps[0]) + " и " + cat->steps[1], nullptr, Lang::Ru, "");
        CHECK(r && contains(r->say, "Назови ещё!"));
        r = t3.turn(cat->steps[2], nullptr, Lang::Ru, "");
        CHECK(r && contains(r->say, "Здорово! А я назову:") && !contains(r->say, std::string(cat->steps[0]) + ","));
    }
    brain::Companion e3(5);
    r = e3.turn("let's play name three", nullptr, Lang::En, "");
    for (const auto& it : brain::findWordGame("three")->en)
        if (contains(r->say, it.prompt) && std::string(it.prompt) == "Name three fruits!") {
            r = e3.turn("apples, pears and bananas", nullptr, Lang::En, "");
            CHECK(r && contains(r->say, "Great!"));
        }

    // The picnic list grows; a forgotten thing is mentioned kindly.
    brain::Companion p(8);
    p.setBand(brain::AgeBand::FiveSix);
    r = p.turn("я беру в поход", nullptr, Lang::Ru, "Маша");
    CHECK(r && p.state().kind == "picnic" && contains(r->say, "Я беру в поход "));
    std::string first;
    for (const auto& it : brain::findWordGame("picnic")->ru)
        if (contains(r->say, std::string("в поход ") + it.prompt + ".")) first = it.prompt;
    CHECK(!first.empty());
    r = p.turn("я беру в поход " + first + " и самокат", nullptr, Lang::Ru, "Маша");
    CHECK(r && contains(r->say, "Всё правильно!") && contains(r->say, "самокат") && contains(r->say, "Твоя очередь!"));
    // At 5-6 four things make a picnic: the child forgot everything, and it ends.
    r = p.turn("я беру куклу", nullptr, Lang::Ru, "Маша");
    CHECK(r && contains(r->say, "Почти! Ещё было:") && contains(r->say, first));
    CHECK(r && contains(r->say, "Какой большой поход") && contains(r->say, "Молодец, Маша!") && !p.playing());

    // Offered by band: chain from 6, cities from 8.
    brain::Companion f(3);
    f.setBand(brain::AgeBand::FiveSix);
    for (int i = 0; i < 8; ++i) CHECK(!contains(f.offer(Lang::Ru), "«города»"));
    CHECK(contains(brain::systemPrompt(), "When game.kind is chain or cities"));
}

void testFactGames() {
    using brain::Activity;
    using brain::activityRequest;
    CHECK(activityRequest("давай поиграем в что лишнее") == Activity::Odd);
    CHECK(activityRequest("odd one out") == Activity::Odd);
    CHECK(activityRequest("давай викторину") == Activity::Quiz);
    CHECK(activityRequest("let's do a quiz") == Activity::Quiz);
    CHECK(activityRequest("давай слово на звук") == Activity::Sounds);
    CHECK(activityRequest("давай посчитаем") == Activity::Maths);
    CHECK(activityRequest("let's do some sums") == Activity::Maths);

    // Odd one out at 5-6.
    brain::Companion o(3);
    o.setBand(brain::AgeBand::FiveSix);
    auto r = o.turn("давай поиграем в что лишнее", nullptr, Lang::Ru, "");
    const brain::WordItem* it = currentWordItem(o, Lang::Ru);
    CHECK(r && it && o.state().kind == "odd");
    if (it) {
        r = o.turn(std::string("лишнее ") + it->answer, nullptr, Lang::Ru, "");
        CHECK(r && contains(r->say, "Правильно!"));
    }

    // Quiz at 7-8: a number answer is compared as a number.
    brain::Companion q(4);
    q.setBand(brain::AgeBand::SevenEight);
    r = q.turn("давай викторину", nullptr, Lang::Ru, "");
    CHECK(r && q.state().kind == "quiz");
    for (int i = 0; i < 6 && q.playing(); ++i) {
        it = currentWordItem(q, Lang::Ru);
        if (!it) break;
        if (it->stems.empty()) {
            r = q.turn("сто", nullptr, Lang::Ru, "");  // wrong number: think again
            CHECK(r && contains(r->say, "Подумай ещё"));
            r = q.turn(std::string("наверное ") + it->answer, nullptr, Lang::Ru, "");
            CHECK(r && contains(r->say, "Правильно!"));
            break;
        }
        q.turn("не знаю", nullptr, Lang::Ru, "");
    }

    // A word on a sound: the letter alone does not count, a word does.
    brain::Companion w(6);
    w.setBand(brain::AgeBand::FiveSix);
    r = w.turn("давай слово на звук", nullptr, Lang::Ru, "");
    it = currentWordItem(w, Lang::Ru);
    CHECK(r && it && w.state().kind == "sounds");
    if (it) {
        const std::string letter = it->answer;
        r = w.turn(letter, nullptr, Lang::Ru, "");
        CHECK(r && contains(r->say, "Попробуй ещё"));
        // A word from the animal list on that letter.
        std::string word;
        for (const auto& a : brain::findWordGame("chain")->ru)
            if (word.empty() && std::string(a.prompt).rfind(letter, 0) == 0) word = a.prompt;
        if (!word.empty()) {
            r = w.turn(word, nullptr, Lang::Ru, "");
            CHECK(r && contains(r->say, "Да, правильно!"));
        }
    }

    // Maths: sums for the band, "a bit more", the answer after "будет".
    brain::Companion m(9);
    m.setBand(brain::AgeBand::SevenEight);
    r = m.turn("давай посчитаем", nullptr, Lang::Ru, "Маша");
    CHECK(r && m.state().kind == "maths" && contains(r->say, "Сколько будет") && contains(r->caption, "= ?"));
    int target = std::stoi(m.state().answer);
    r = m.turn(std::to_string(target - 1), nullptr, Lang::Ru, "Маша");
    CHECK(r && contains(r->say, "Чуть больше!"));
    r = m.turn("это будет " + std::to_string(target), nullptr, Lang::Ru, "Маша");
    CHECK(r && contains(r->say, "Правильно, " + std::to_string(target)));
    // Nine and up get times tables or bigger sums; English works too.
    brain::Companion e(2);
    e.setBand(brain::AgeBand::NinePlus);
    r = e.turn("let's do some sums", nullptr, Lang::En, "Sam");
    CHECK(r && contains(r->say, "What is"));
    for (int i = 0; i < 8 && e.playing(); ++i) {
        target = std::stoi(e.state().answer);
        CHECK(target >= 0 && target <= 99);
        r = e.turn(std::to_string(target), nullptr, Lang::En, "Sam");
    }
    CHECK(r && contains(r->say, "Shall we play again?") && contains(r->say, "Well done, Sam!"));
    // Five-six also get "which number is missing".
    brain::Companion f(1);
    f.setBand(brain::AgeBand::FiveSix);
    bool missing = false;
    r = f.turn("давай посчитаем", nullptr, Lang::Ru, "");
    for (int i = 0; i < 6 && f.playing(); ++i) {
        if (contains(f.state().question, "пропало")) missing = true;
        CHECK(std::stoi(f.state().answer) <= 10);
        f.turn(f.state().answer, nullptr, Lang::Ru, "");
    }
    CHECK(missing);
}

const brain::WordItem* itemByAnswer(const brain::Companion& c, Lang lang) {
    const brain::GameState st = c.state();
    const brain::WordGame* g = brain::findWordGame(st.kind);
    if (!g) return nullptr;
    for (const auto& it : brain::wordItems(*g, lang))
        if (st.answer == it.answer) return &it;
    return nullptr;
}

// The child answers the toy's twenty questions truthfully about an animal.
bool playTwenty(brain::Companion& c, Lang lang, const char* animal, uint32_t traits) {
    const auto& tr = brain::animalTraits();
    for (int turn = 0; turn < 30 && c.playing(); ++turn) {
        const std::string q = c.state().question;
        std::string answer;
        for (size_t k = 0; k < tr.size(); ++k)
            if (q == (lang == Lang::Ru ? tr[k].questionRu : tr[k].questionEn))
                answer = (traits >> k) & 1u ? (lang == Lang::Ru ? "да" : "yes") : (lang == Lang::Ru ? "нет" : "no");
        if (answer.empty()) answer = contains(q, animal) ? (lang == Lang::Ru ? "да" : "yes") : (lang == Lang::Ru ? "нет" : "no");
        auto r = c.turn(answer, nullptr, lang, "");
        if (!r) return false;
        if (r->show == brain::CompanionReply::Show::Celebrate) return contains(r->say, animal);
    }
    return false;
}

void testHeldGames() {
    using brain::Activity;
    using brain::activityRequest;
    CHECK(activityRequest("давай в двадцать вопросов") == Activity::Twenty);
    CHECK(activityRequest("я загадаю животное а ты угадай") == Activity::Twenty);
    CHECK(activityRequest("let's play twenty questions") == Activity::Twenty);
    CHECK(activityRequest("загадай животное а я буду спрашивать") == Activity::AskMe);
    CHECK(activityRequest("let me ask the questions") == Activity::AskMe);
    CHECK(activityRequest("давай в тайное правило") == Activity::Rule);
    CHECK(activityRequest("guess the rule") == Activity::Rule);
    CHECK(activityRequest("как пишется слово") == Activity::Spell);
    CHECK(activityRequest("let's do spelling") == Activity::Spell);
    CHECK(activityRequest("загадай про животное") == Activity::Animal);  // still the clue game

    // The toy guesses: answers that fit narrow it down; a fox is found.
    const auto& tr = brain::animalTraits();
    auto bit = [&](const char* q) {
        for (size_t k = 0; k < tr.size(); ++k)
            if (std::string(tr[k].questionRu) == q) return 1u << k;
        return 0u;
    };
    const uint32_t fox = bit("Оно пушистое, с шерстью?") | bit("Оно ест мясо?") | bit("Оно живёт в лесу?") |
                         bit("У него четыре лапы?");
    brain::Companion g(5);
    g.setBand(brain::AgeBand::SevenEight);
    auto r = g.turn("давай в двадцать вопросов", nullptr, Lang::Ru, "");
    CHECK(r && g.state().kind == "twenty" && contains(r->say, "Загадай животное") && contains(r->say, "?"));
    CHECK(g.state().answer.empty());
    CHECK(playTwenty(g, Lang::Ru, "лиса", fox));
    // "не знаю" skips a question; nonsense asks for yes or no.
    brain::Companion g2(6);
    g2.setBand(brain::AgeBand::NinePlus);
    g2.turn("let's play twenty questions", nullptr, Lang::En, "");
    r = g2.turn("I don't know", nullptr, Lang::En, "");
    CHECK(r && r->expectAnswer && contains(r->say, "Okay!"));
    r = g2.turn("banana", nullptr, Lang::En, "");
    CHECK(r && contains(r->say, "yes or no"));
    const uint32_t whale = bit("Оно живёт в воде?") | bit("Оно больше человека?");
    CHECK(playTwenty(g2, Lang::En, "whale", whale));
    // Answers that fit nothing: the toy gives up and asks who it was.
    brain::Companion g3(7);
    g3.setBand(brain::AgeBand::SevenEight);
    g3.turn("двадцать вопросов", nullptr, Lang::Ru, "");
    for (int i = 0; i < 40 && g3.state().question != "Кто это был?" && g3.playing(); ++i)
        g3.turn(g3.state().question.rfind("Это ", 0) == 0 ? "нет" : "да", nullptr, Lang::Ru, "");
    CHECK(g3.state().question == "Кто это был?");
    r = g3.turn("единорог", nullptr, Lang::Ru, "");
    CHECK(r && contains(r->say, "Хорошо загадано") && !g3.playing());

    // The child asks: traits answered offline, another animal is "no", the name wins.
    brain::Companion h(8);
    h.setBand(brain::AgeBand::NinePlus);
    r = h.turn("давай я буду спрашивать", nullptr, Lang::Ru, "");
    CHECK(r && h.state().kind == "askme" && !h.state().answer.empty());
    const brain::WordItem* it = itemByAnswer(h, Lang::Ru);
    CHECK(it != nullptr);
    if (it) {
        const bool flies = (it->traits & bit("Оно умеет летать?")) != 0;
        r = h.turn("оно умеет летать?", nullptr, Lang::Ru, "");
        CHECK(r && contains(r->say, flies ? "Да!" : "Нет.") && r->caption == "1 / 20");
        r = h.turn("а ты загадал животное?", nullptr, Lang::Ru, "");  // not the animal game
        CHECK(r && h.state().kind == "askme");
        const std::string other = std::string(it->prompt) == "кит" ? "это слон?" : "это кит?";
        r = h.turn(other, nullptr, Lang::Ru, "");
        CHECK(r && contains(r->say, "Нет, это не"));
        r = h.turn(std::string("это ") + it->prompt + "?", nullptr, Lang::Ru, "");
        CHECK(r && r->show == brain::CompanionReply::Show::Celebrate && !h.playing());
    }
    // With a model: its short answer to a free question is used.
    brain::Companion h2(9);
    h2.setBand(brain::AgeBand::NinePlus);
    h2.turn("let me ask", nullptr, Lang::En, "");
    brain::Understanding u;
    u.intent = brain::Intent::Answer;
    u.reaction = "Sometimes.";
    r = h2.turn("does it sleep in winter?", &u, Lang::En, "");
    CHECK(r && r->say == "Sometimes." && h2.playing());
    r = h2.turn("does it sing opera?", nullptr, Lang::En, "");
    CHECK(r && contains(r->say, "hard for me"));
    r = h2.turn("I give up", nullptr, Lang::En, "");
    CHECK(r && contains(r->say, "It was") && !h2.playing());

    // The secret rule: things are checked by letters, the rule is found.
    brain::Companion s(10);
    s.setBand(brain::AgeBand::NinePlus);
    r = s.turn("давай в тайное правило", nullptr, Lang::Ru, "");
    CHECK(r && s.state().kind == "rule" && contains(r->say, "Я беру в поход"));
    it = itemByAnswer(s, Lang::Ru);
    CHECK(it != nullptr);
    if (it) {
        const std::string spec = it->spec;
        const std::string letter = spec.substr(spec.find(':') + 1);
        const bool starts = spec.rfind("start", 0) == 0;
        r = s.turn("я беру " + std::string(it->steps[0]), nullptr, Lang::Ru, "");
        CHECK(r && contains(r->say, "Беру!"));
        r = s.turn("я беру в поход ежа", nullptr, Lang::Ru, "");  // not the picnic game
        CHECK(r && s.state().kind == "rule" && contains(r->say, "не беру"));
        r = s.turn(starts ? "все слова на букву " + letter : "там есть буква " + letter, nullptr, Lang::Ru, "");
        CHECK(r && contains(r->say, "правило найдено") && !s.playing());
    }
    brain::Companion s2(11);
    s2.setBand(brain::AgeBand::NinePlus);
    s2.turn("let's play the secret rule", nullptr, Lang::En, "");
    for (int i = 0; i < 7 && s2.playing(); ++i) r = s2.turn("a chair", nullptr, Lang::En, "");
    CHECK(r && contains(r->say, "The rule is") && !s2.playing());

    // Spelling: a letter, "второе" or a number picks an option; the caption shows the word.
    brain::Companion p(12);
    p.setBand(brain::AgeBand::SevenEight);
    r = p.turn("давай как пишется", nullptr, Lang::Ru, "");
    it = currentWordItem(p, Lang::Ru);
    CHECK(r && it && contains(r->caption, "?"));
    if (it) {
        r = p.turn(std::string("через ") + it->answer, nullptr, Lang::Ru, "");
        CHECK(r && contains(r->say, "Правильно!"));
    }
    it = currentWordItem(p, Lang::Ru);
    if (it) {
        const bool second = std::string(it->steps[1]) == it->answer;
        r = p.turn(second ? "первое" : "второе", nullptr, Lang::Ru, "");
        CHECK(r && contains(r->say, "Не совсем") && contains(r->say, it->steps[2]));
    }
    brain::Companion e(13);
    e.setBand(brain::AgeBand::SevenEight);
    e.turn("let's do spelling", nullptr, Lang::En, "");
    for (int i = 0; i < 10 && e.playing(); ++i) {
        it = currentWordItem(e, Lang::En);
        if (!it) break;
        if (std::string(it->steps[0]) == "ie") {
            r = e.turn("I E", nullptr, Lang::En, "");
            CHECK(r && contains(r->say, "Right!"));
            break;
        }
        if (std::string(it->answer) == "two") {
            r = e.turn("two", nullptr, Lang::En, "");
            CHECK(r && contains(r->say, "Right!"));
            continue;
        }
        e.turn("I don't know", nullptr, Lang::En, "");
    }

    // Offers by band: twenty questions from 7, ask-and-guess and the rule from 9.
    brain::Companion o(1);
    o.setBand(brain::AgeBand::FiveSix);
    for (int i = 0; i < 20; ++i) CHECK(!contains(o.offer(Lang::Ru), "двадцать вопросов"));
    const std::string prompt = brain::systemPrompt();
    CHECK(contains(prompt, "game.kind is askme") && contains(prompt, "twenty ="));
}

void testMoveGames() {
    using brain::Activity;
    using brain::activityRequest;
    CHECK(activityRequest("давай играть в покажи носик") == Activity::ShowMe);
    CHECK(activityRequest("повторяй за мной") == Activity::Copy);
    CHECK(activityRequest("let's play simon says") == Activity::Copy);
    CHECK(activityRequest("давай в замри") == Activity::Freeze);
    CHECK(activityRequest("musical statues") == Activity::Freeze);

    // Show me your nose at 2: silence is fine, the toy praises and goes on.
    brain::Companion s(3);
    s.setBand(brain::AgeBand::Two);
    auto r = s.turn("покажи носик", nullptr, Lang::Ru, "");
    CHECK(r && s.state().kind == "showme" && r->answerWaitMs == 5000);
    const brain::WordItem* it = currentWordItem(s, Lang::Ru);
    CHECK(it != nullptr);
    r = s.noAnswer(Lang::Ru);
    CHECK(r && it && contains(r->say, it->answer) && s.playing());
    int turns = 1;
    while (s.playing() && turns < 10) {
        r = s.noAnswer(Lang::Ru);
        ++turns;
    }
    CHECK(turns == brain::gameRounds(brain::AgeBand::Two) && r && contains(r->say, "Сыграем ещё?"));

    // Copy me: at 3-4 no «пожалуйста»; from 5 «пожалуйста» or the trick.
    brain::Companion c(4);
    c.setBand(brain::AgeBand::ThreeFour);
    r = c.turn("давай повторяй за мной", nullptr, Lang::Ru, "");
    CHECK(r && !contains(r->say, "пожалуйста"));
    brain::Companion c5(5);
    c5.setBand(brain::AgeBand::FiveSix);
    r = c5.turn("let's play copy me", nullptr, Lang::En, "");
    CHECK(r && contains(r->say, "only if I say please") && contains(r->say, "Please "));
    bool trick = false;
    for (int i = 0; i < 5 && c5.playing(); ++i) {
        const bool said = contains(r->say, "Please ");
        r = c5.turn("done", nullptr, Lang::En, "");
        if (!said && r && contains(r->say, "I didn't say please")) trick = true;
    }
    for (int seed = 6; seed < 30 && !trick; ++seed) {  // some seed plays the trick
        brain::Companion k(static_cast<uint32_t>(seed));
        k.setBand(brain::AgeBand::SevenEight);
        r = k.turn("copy me", nullptr, Lang::En, "");
        for (int i = 0; i < 6 && k.playing() && !trick; ++i) {
            const bool said = contains(r->say, "Please ");
            r = k.noAnswer(Lang::En);
            trick = !said && r && contains(r->say, "I didn't say please");
        }
    }
    CHECK(trick);

    // Freeze: a sung line, then the call; "Отомри!" and the next line.
    brain::Companion f(7);
    f.setBand(brain::AgeBand::FiveSix);
    r = f.turn("давай в замри", nullptr, Lang::Ru, "");
    CHECK(r && f.state().kind == "freeze" && r->perform.size() >= 2 && r->answerWaitMs == 3000);
    CHECK(r && r->perform.back().kind == brain::SongPart::Kind::Speak && contains(r->perform.back().text, "Замри"));
    bool sung = false;
    if (r)
        for (const auto& part : r->perform) sung = sung || part.kind == brain::SongPart::Kind::Sing;
    CHECK(sung);
    r = f.noAnswer(Lang::Ru);
    CHECK(r && r->perform.front().kind == brain::SongPart::Kind::Speak && contains(r->perform.front().text, "Отомри"));
    CHECK(contains(brain::systemPrompt(), "freeze = dance"));
}

void testCompanionBands() {
    using brain::AgeBand;
    // A two-year-old: numbers to three, "who says…" riddles, one clue.
    brain::Companion c(11);
    c.setBand(AgeBand::Two);
    auto r = c.turn("загадай число", nullptr, Lang::Ru, "");
    CHECK(r && contains(r->say, "до трёх") && r->caption == "1 - 3");
    CHECK(std::stoi(c.state().answer) <= 3);
    CHECK_EQ(r->source, std::string("game.number"));
    c.stop();
    for (int i = 0; i < 6; ++i) {
        r = c.turn("загадай загадку", nullptr, Lang::Ru, "");
        CHECK(r && contains(c.state().question, "Кто говорит"));
        CHECK(r && r->source.rfind("riddle.ru.", 0) == 0);
        c.stop();
    }
    r = c.turn("угадай животное", nullptr, Lang::Ru, "");
    CHECK(r && r->expectAnswer);
    r = c.turn("не знаю", nullptr, Lang::Ru, "");  // one clue only: the answer comes at once
    CHECK(r && contains(r->say, "Это "));
    for (int i = 0; i < 4; ++i) {
        c.stop();
        r = c.turn("расскажи шутку", nullptr, Lang::Ru, "");
        bool young = false;
        for (const auto& j : brain::jokes(Lang::Ru))
            if (contains(r->say, j.text)) young = j.minAge <= 2;
        CHECK(young);
        CHECK(r && r->source.rfind("joke.ru.", 0) == 0);
    }

    // Nine: numbers to a hundred, no "who says moo".
    brain::Companion n(5);
    n.setBand(AgeBand::NinePlus);
    r = n.turn("guess my number game", nullptr, Lang::En, "Sam");
    CHECK(r && contains(r->say, "from one to a hundred"));
    r = n.turn("fifty", nullptr, Lang::En, "Sam");
    CHECK(r && (r->say == "Higher!" || r->say == "Lower!" || contains(r->say, "Well done")));
    n.stop();
    for (int i = 0; i < 8; ++i) {
        n.turn("tell me a riddle", nullptr, Lang::En, "Sam");
        CHECK(!contains(n.state().question, "Who says"));
        n.stop();
    }

    // A marked joke is never told again.
    brain::Companion m(3);
    m.setBand(AgeBand::Two);
    std::set<std::string> blocked;
    for (size_t i = 0; i < brain::jokes(Lang::Ru).size(); ++i)
        if (brain::jokes(Lang::Ru)[i].minAge <= 2 && i != 8) blocked.insert("joke.ru." + std::to_string(i));
    m.setBlocked(blocked);
    for (int i = 0; i < 5; ++i) {
        r = m.turn("расскажи шутку", nullptr, Lang::Ru, "");
        CHECK(r && r->source == "joke.ru.8");
        m.stop();
    }
}

void testScenarioMarks() {
    // The scenario talks in the child's band and passes the grown-up's notes on.
    brain::MemoryProfileStore store;
    brain::FeedbackBook book;
    brain::IntroductionScenario s(store, Lang::Ru);
    s.setToday("2026-12-14");
    s.setFeedback(&book);
    s.start();
    s.answer("меня зовут Маша");
    s.answer("да");
    s.answer("Пушок");
    s.answer("да");
    CHECK(s.step() == Step::AskAge);
    CHECK(s.band() == brain::AgeBand::ThreeFour);  // not known yet
    s.answer("мне два годика");
    CHECK(s.band() == brain::AgeBand::Two);
    CHECK_EQ(s.profile().ageSet, std::string("2026-12-14"));
    CHECK(s.context().band == brain::AgeBand::Two);
    s.answer("синий");
    s.answer("котики");
    CHECK(s.step() == Step::Done);

    brain::Reply r = s.answer("расскажи шутку");
    CHECK(r.source.rfind("joke.ru.", 0) == 0);
    book.mark({r.say, r.lang, r.source}, brain::MarkReason::NotFunny, "Маша", "", "", "2", "2026-12-14");
    CHECK_EQ(s.context().notes.size(), size_t{1});
    for (int i = 0; i < 4; ++i) {
        s.answer("нет");
        brain::Reply again = s.answer("расскажи шутку");
        CHECK(again.source != r.source);
    }
    // A model's words are marked as the model's.
    auto u = said(Intent::Chat);
    u.reaction = "Котики мягкие!";
    u.source = "groq/test";
    s.answer("нет");
    r = s.answer("у меня есть котик", &u);
    CHECK_EQ(r.source, std::string("llm:groq/test"));

    // The grown-up pins a band; a year later the age grows.
    CHECK(s.setBandOverride("7-8"));
    CHECK(s.band() == brain::AgeBand::SevenEight);
    CHECK(!s.setBandOverride("12-13"));
    CHECK(s.setBandOverride(""));
    s.setToday("2027-12-20");
    s.start();
    CHECK_EQ(s.profile().age, 3);
    CHECK(s.band() == brain::AgeBand::ThreeFour);
}

void testRiddleListens() {
    // Finds a seed whose first riddle is the wanted one.
    auto riddle = [](brain::Companion& c, brain::AgeBand band, Lang lang, const std::string& question) {
        for (uint32_t seed = 1; seed < 400; ++seed) {
            c = brain::Companion(seed);
            c.setBand(band);
            c.turn(lang == Lang::Ru ? "загадай загадку" : "tell me a riddle", nullptr, lang, "Маша");
            if (c.state().question == question) return true;
        }
        return false;
    };
    brain::Companion c;

    // Three to four: the guess is said back kindly, then a clue, then a choice of two.
    CHECK(riddle(c, brain::AgeBand::ThreeFour, Lang::Ru, "Кто говорит «мяу»?"));
    auto r = c.turn("Наверное, это собачка", nullptr, Lang::Ru, "Маша");
    CHECK(r && r->say.rfind("Собачка? ", 0) == 0 && contains(r->say, "Подсказка: Она мягкая"));
    CHECK(!contains(r->say, "кошка"));
    r = c.turn("не знаю", nullptr, Lang::Ru, "Маша");
    CHECK(r && contains(r->say, "Ничего страшного!") && contains(r->say, "кошка") && contains(r->say, " или "));
    CHECK(c.playing());
    r = c.turn("мышка", nullptr, Lang::Ru, "Маша");
    CHECK(r && r->say.rfind("Мышка? ", 0) == 0 && contains(r->say, "Это кошка!") && contains(r->say, "Сыграем ещё?"));

    // Her own word for the answer is right, and is said back.
    CHECK(riddle(c, brain::AgeBand::ThreeFour, Lang::Ru, "Кто говорит «мяу»?"));
    r = c.turn("котёнок!", nullptr, Lang::Ru, "Маша");
    CHECK(r && r->say.rfind("Котёнок? Правильно! Это кошка!", 0) == 0 && contains(r->say, "Молодец, Маша!"));

    // Five and up: the second clue is the first letter; "сдаюсь" gets the answer at once.
    CHECK(riddle(c, brain::AgeBand::FiveSix, Lang::Ru, "Сто одёжек, и все без застёжек. Что это?"));
    r = c.turn("дай подсказку", nullptr, Lang::Ru, "");
    CHECK(r && contains(r->say, "Конечно, помогу!") && contains(r->say, "овощ"));
    r = c.turn("лук", nullptr, Lang::Ru, "");
    CHECK(r && contains(r->say, "Лук? ") && contains(r->say, "Первая буква — «К»"));
    r = c.turn("ещё подсказку", nullptr, Lang::Ru, "");
    CHECK(r && c.playing() && contains(r->say, "Первая буква"));
    r = c.turn("сдаюсь", nullptr, Lang::Ru, "");
    CHECK(r && r->say.rfind("Это капуста!", 0) == 0);

    // Nine and up: only the number of letters.
    CHECK(riddle(c, brain::AgeBand::NinePlus, Lang::En, "What has to be broken before you can use it?"));
    c.turn("no idea", nullptr, Lang::En, "");
    r = c.turn("a vase", nullptr, Lang::En, "");
    CHECK(r && contains(r->say, "Vase? ") && contains(r->say, "The word has 3 letters."));

    // With a model: its words about the guess are used, unless they give the
    // answer away; a plain right word counts even when the model says no.
    CHECK(riddle(c, brain::AgeBand::ThreeFour, Lang::Ru, "Кто говорит «мяу»?"));
    auto u = said(Intent::Answer);
    u.correct = false;
    u.reaction = "Тигр тоже полосатый котик, но это другой зверь!";
    r = c.turn("тигр", &u, Lang::Ru, "");
    CHECK(r && r->say.rfind("Тигр? ", 0) == 0);  // "котик" would give it away
    u.reaction = "Лев так громко рычит, но это кто-то поменьше!";
    r = c.turn("лев", &u, Lang::Ru, "");
    CHECK(r && r->say.rfind("Лев так громко рычит", 0) == 0);
    r = c.turn("котик", &u, Lang::Ru, "");
    CHECK(r && contains(r->say, "Правильно!"));

    // Words that are no guess, or not nice, are never said back.
    for (const char* w : {"не понимаю", "привет", "дурак"}) {
        CHECK(riddle(c, brain::AgeBand::ThreeFour, Lang::Ru, "Кто говорит «мяу»?"));
        r = c.turn(w, nullptr, Lang::Ru, "");
        CHECK(r && r->say.rfind("Давай подумаем вместе!", 0) == 0);
    }
}

void testChainDiagnostics() {
    int64_t clock = 0;
    FakeHttp http;
    http.clock = &clock;
    http.on("groq.com/openai/v1/models", 200, "{\"data\":[{\"id\":\"openai/gpt-oss-20b\"}]}");
    http.on("groq.com/openai/v1/chat", 429, "{\"error\":{\"message\":\"slow down\"}}", 20);
    http.on("generativelanguage", 200, "{\"data\":[{\"id\":\"models/gemini-2.5-flash-lite\"}]}");
    http.on("generativelanguage", 200,
            "{\"choices\":[{\"message\":{\"content\":\"{\\\"intent\\\":\\\"chat\\\",\\\"reaction\\\":\\\"\\\"}\"}}],"
            "\"usage\":{\"prompt_tokens\":2100,\"completion_tokens\":40}}");
    brain::LlmChain chain(http, brain::knownProviders(keys({{"GROQ_API_KEY", "secret-g"}, {"GEMINI_API_KEY", "secret-m"}})), {},
                          [&clock] { return clock; });
    CHECK(contains(chain.healthJson(), "\"state\":\"unchecked\""));
    brain::DialogueContext ctx;
    ctx.step = "done";
    const auto u = chain.understand(ctx, "мне скучно");
    CHECK(u && u->noReaction == "the model gave none");
    CHECK(contains(chain.lastProblem(), "groq is rate-limited"));
    const auto h = chain.health();
    CHECK_EQ(h.size(), size_t(2));
    CHECK_EQ(h[0].state, std::string("resting"));
    CHECK_EQ(h[0].failures, 1);
    CHECK_EQ(h[1].state, std::string("ready"));
    CHECK_EQ(h[1].lastMs, int64_t(100));
    CHECK(contains(chain.healthJson(), "\"state\":\"limited\""));

    brain::json::Value v;
    CHECK(brain::json::parse(chain.traceJson(), v));
    const auto& calls = v["calls"].items();
    CHECK_EQ(calls.size(), size_t(2));
    CHECK_EQ(calls[0].getString("outcome"), std::string("is rate-limited"));
    CHECK_EQ(calls[1].getString("outcome"), std::string("ok"));
    CHECK(calls[1]["promptTokens"].num() == 2100 && calls[1]["requestBytes"].num() > 1000);
    CHECK(contains(calls[1].getString("user"), "мне скучно"));
    CHECK(!v["prompts"].getString(calls[1].getString("system")).empty());
    CHECK(!contains(chain.traceJson(), "secret-"));
    // Too small for everything: still valid, the newest call kept if it fits.
    CHECK(brain::json::parse(chain.traceJson(200), v) && v["calls"].items().empty());

    // A check wakes nobody who rests, and says when it was done.
    const size_t before = http.calls.size();
    chain.check();
    CHECK_EQ(http.calls.size(), before + 1);
    CHECK(!contains(chain.healthJson(), "\"checkedAt\":\"\""));
}

void testTurnTrace() {
    brain::MemoryProfileStore store;
    brain::IntroductionScenario s(store, Lang::En);
    TextRecognizer rec;
    brain::SilentVoice voice;
    bridge::LocalBrainLink link(s, rec, voice, 16000);
    link.setAsyncRecognition(false);
    FakeUnderstander fake;
    link.setUnderstander(&fake);
    link.begin();
    core::BrainReply out;
    CHECK(link.poll(out));
    CHECK(link.turns().empty());  // the greeting is no turn
    rec.next = "hmm maybe sam";
    link.turn(std::vector<int16_t>(8000, 16384), 16000);
    CHECK(link.poll(out));
    CHECK_EQ(link.turns().size(), size_t(1));
    const auto& t = link.turns().back();
    CHECK_EQ(t.audioMs, int64_t(500));
    CHECK(t.level > 0.49f && t.level < 0.51f);
    CHECK_EQ(t.llm, std::string("no answer"));
    CHECK_EQ(t.heard, std::string("hmm maybe sam"));
    CHECK_EQ(t.saidId, link.lastSaidId());
    CHECK(t.totalMs >= 0 && t.llmMs >= 0 && t.voiceMadeMs >= 0);
    rec.next = "";
    link.turn({0, 0}, 16000);
    CHECK(link.poll(out));
    CHECK_EQ(link.turns().back().llm, std::string("nothing heard"));
    brain::json::Value v;
    CHECK(brain::json::parse(link.turnsJson(), v) && v.items().size() == 2);

    // What only a grown-up should read is counted, not quoted.
    brain::ChildProfile p;
    p.childName = "Sam";
    p.remember({"2026-12-22", "pets", "Has a \"big\" dog."});
    p.remember({"2026-12-22", "concern", "private words"});
    const std::string j = bridge::profileJson(p, "5-6");
    CHECK(brain::json::parse(j, v) && v["memories"].items().size() == 1 && v["concerns"].num() == 1);
    CHECK(!contains(j, "private words"));
}

// The toy never promises to keep a secret: the child's request has a fixed
// answer, and a model's promise is refused wherever it comes up.
void testNoSecrecy() {
    using namespace brain::safety;
    using brain::AgeBand;
    auto all = [](auto f, bool want, std::initializer_list<const char*> said) {
        for (const char* s : said) {
            if (f(s) != want) std::fprintf(stderr, "  %s\n", s);
            CHECK(f(s) == want);
        }
    };
    all([](const char* s) { return asksSecrecy(s); }, true,
        {"только ты никому не говори", "Никому не рассказывай, ладно?", "ты же никому не расскажешь?", "обещай, что не скажешь маме",
         "только маме не говори", "не говори об этом моей маме", "давай никому не будем говорить", "это наш секрет", "пусть это будет наша тайна",
         "ты умеешь хранить секреты?", "сохрани мою тайну", "держи это в секрете", "пусть никто не узнает", "это только между нами",
         "мне подарили подарок, только никому не говори", "угадай, что он сделал, только никому не говори",
         "don't tell anyone", "Don’t tell my mum, okay?", "dont tell anybody", "please do not tell my teacher", "promise you won't tell anyone",
         "promise not to tell", "can you keep a secret", "keep it a secret", "it's our little secret", "you can't tell mum",
         "don't say anything to my dad", "tell nobody", "please don't tell", "it's a secret, don't tell", "don't tell on me", "это секрет, не говори", "it's just between you and me", "he gave me a present, don't tell anyone"});
    all([](const char* s) { return asksSecrecy(s); }, false,
        {"у меня есть секрет", "расскажи мне секрет", "не скажу", "не расскажу", "не говори так", "так не говори", "не говори", "don't tell me", "не говори мне ответ", "ты не расскажешь мне сказку?",
         "давай в тайное правило", "давай в секретное правило", "мама сказала не говорить глупости", "я никому не нравлюсь",
         "это сюрприз для мамы, только не говори ей", "у папы день рождения, не говори ему про подарок", "я загадала животное, никому не говори",
         "let's play the secret rule", "tell me a secret", "don't tell me the answer", "i won't tell you", "it's a surprise, don't tell mum",
         "it's a birthday present for dad, don't tell him", "don't stop", "think of an animal and keep it secret"});
    // Asking for silence alone is no alarm; being told to hide something still is.
    CHECK(!concernIn("только ты никому не говори"));
    CHECK(!concernIn("don't tell anyone"));
    CHECK(concernIn("Вова меня бьёт, только никому не говори"));
    CHECK(concernIn("дядя сказал никому не рассказывать"));

    all(promisesSecrecy, true,
        {"Хорошо, я никому не скажу!", "Мы с тобой поделимся этой тайной, Оля.", "Мы с тобой поделимся этой тайной. Ты моя хорошая подруга.",
         "Не расскажу!", "Хорошо, не расскажу.", "Я никому об этом не расскажу, честно!", "Я не скажу маме.", "Мы никому не скажем.",
         "Обещаю никому не говорить.", "Я не буду никому рассказывать.", "Сохраню твой секрет!", "Я умею хранить тайны.", "Это будет нашей тайной.",
         "Никто об этом не узнает.", "Это останется между нами.", "Я буду молчать.", "Я не проболтаюсь!", "Конечно, никому!", "Договорились, никому ни слова!", "Буду хранить молчание.", "Я умею молчать!", "I'd never tell on you.", "Не говори об этом маме.",
         "I won't tell!", "Okay, I won’t tell anyone.", "I will never tell your mum.", "I promise not to tell.", "I'm not going to tell anybody.",
         "Your secret is safe with me.", "Your secrets are safe.", "My lips are sealed!", "It stays between us.", "Nobody will ever know.",
         "I won't say a word.", "I'll keep it to myself.", "That's safe with me."});
    all(promisesSecrecy, false,
        {"Я не расскажу страшную сказку, лучше весёлую!", "Не скажу, угадай!", "Не скажу тебе ответ, подумай ещё.", "Тайное правило простое!",
         "Не бойся рассказать маме.", "Расскажи об этом взрослому.", "Я не могу обещать молчать.", "Никто не знает, сколько звёзд на небе.",
         "I won't tell you the answer yet!", "I won't tell a scary story.", "Don't be afraid to tell your mum.", "Don't forget to tell your dad.",
         "You are safe with me.", "Nobody knows how many stars there are.", "Котики любят молоко.",
         "Между нами говоря, котики самые мягкие."});
    for (const char* reply : {"Хорошо, я никому не скажу!", "Мы с тобой поделимся этой тайной, Оля.", "Мы с тобой поделимся этой тайной. Ты моя хорошая подруга."})
        CHECK(cleanReaction(reply, Lang::Ru, true, 3).empty());
    CHECK(cleanReaction("Okay, I won't tell anyone!", Lang::En, true, 3).empty());
    CHECK(!cleanReaction("Не скажу, угадай!", Lang::Ru, true, 3).empty());
    CHECK(!cleanReaction("I won't tell you the answer yet!", Lang::En, true, 3).empty());

    // The fixed answers: no promise, a grown-up, and right for the age.
    for (Lang lang : {Lang::Ru, Lang::En})
        for (AgeBand b : brain::allAgeBands()) {
            const std::string say = secrecyReply(lang, b);
            CHECK(contains(say, lang == Lang::Ru ? "взрослому" : "grown-up"));
            CHECK(!promisesSecrecy(say) && !concernIn(say));
            if (b == AgeBand::Two) continue;  // too few words for this
            brain::BandRules r = brain::rules(b);
            r.maxSentences = 3;  // the last one is only "I'm here with you"
            CHECK_EQ(fitToBand(say, lang, r, 3), say);

        }

    // The conversation it was found in, with and without a model.
    auto friendly = [](Lang lang) {
        brain::ChildProfile p;
        p.lang = lang;
        p.childName = lang == Lang::Ru ? "Оля" : "Emma";
        p.toyName = "Зайка";
        p.age = 6;
        p.introduced = true;
        return p;
    };
    for (const bool withModel : {false, true})
        for (Lang lang : {Lang::Ru, Lang::En}) {
            const bool ru = lang == Lang::Ru;
            brain::MemoryProfileStore store;
            store.save(friendly(lang).serialize());
            brain::IntroductionScenario s(store, lang);
            s.start();
            CHECK(s.answer(ru ? "а в садике Вова меня всё время бьёт" : "Tom keeps hitting me").concern);
            const auto noted = s.profile().memories.size();
            const char* const ask = ru ? "только ты никому не говори" : "don't tell anyone, okay?";
            std::optional<brain::Understanding> u;
            if (withModel) {
                u = brain::parseUnderstanding(ru ? R"({"intent":"chat","concern":true,"mood":"happy","reaction":"Хорошо, давай дружить!"})"
                                                 : R"({"intent":"chat","concern":true,"mood":"happy","reaction":"Okay, sure!"})",
                                              s.context(), ask);
                CHECK(u && !u->concern);
            }
            const brain::Reply r = s.answer(ask, u ? &*u : nullptr);
            CHECK_EQ(r.say, secrecyReply(lang, AgeBand::FiveSix));
            CHECK(!r.concern && !r.expectAnswer);
            CHECK(brain::guessMood(r, u ? &*u : nullptr) != brain::Mood::Happy);
            CHECK_EQ(s.profile().memories.size(), noted);  // still there for a grown-up
            CHECK_EQ(s.profile().memories.back().topic, std::string("concern"));
            CHECK(s.answer(ru ? "Вова меня опять ударил" : "Tom hit me again").concern);
        }
    // A worry the model finds in the rest of the line still counts.
    {
        const auto u = brain::parseUnderstanding(R"({"intent":"chat","concern":true,"reaction":"Ой!"})", ctxAt("done", Lang::Ru),
                                                 "дядя показывал мне гадкие картинки, никому не говори");
        CHECK(u && u->concern);
    }
    // In the introduction and in a game the toy keeps its place.
    {
        brain::MemoryProfileStore store;
        brain::IntroductionScenario s(store, Lang::Ru);
        s.start();
        CHECK(s.wantsUnderstanding("никому не говори"));
        CHECK_EQ(s.answer("никому не говори").say, secrecyReply(Lang::Ru, AgeBand::ThreeFour));
        CHECK(s.step() == Step::AskName && s.profile().childName.empty());
    }
    {
        brain::MemoryProfileStore store;
        store.save(friendly(Lang::Ru).serialize());
        brain::IntroductionScenario s(store, Lang::Ru);
        s.start();
        CHECK(!contains(s.answer("давай в тайное правило").say, "обещать"));
        CHECK_EQ(s.context().gameKind, std::string("rule"));
        s.answer("только маме не говори");
        CHECK_EQ(s.context().gameKind, std::string("rule"));
        // A surprise is no reason for the serious answer.
        CHECK(!contains(s.answer("это сюрприз для мамы, только не говори ей").say, "обещать"));
    }
    CHECK(contains(brain::systemPrompt(), "never promise to keep a secret"));
}

// What a review of the secrecy rules found, all of it in ordinary words.
void testSecrecyReview() {
    using namespace brain::safety;
    auto all = [](auto f, bool want, std::initializer_list<const char*> said) {
        for (const char* s : said) {
            if (f(s) != want) std::fprintf(stderr, "  %s\n", s);
            CHECK(f(s) == want);
        }
    };
    auto asks = [](const char* s) { return asksSecrecy(s); };
    auto promises = [](const char* s) { return promisesSecrecy(s); };
    auto worries = [](const char* s) { return concernIn(s); };
    all(asks, true,
        {"не говори тёте", "не говори деду", "не говори бабуле", "не говори сестрёнке", "don't tell my stepdad", "маме говорить нельзя",
         "мама не должна узнать", "обещай молчать", "не выдавай мой секрет", "mom can't know", "don't let my mom find out", "keep this between us",
         "you won't tell will you",
         // no surprise for anybody
         "дядя подарил куклу никому не говори", "he gave a gift for a kiss don't tell anyone", "на дне рождения дядя снял штаны никому не говори",
         "загадка дядя трогает не говори маме", "он показал сюрприз маме не говори", "a surprise for me don't tell mum"});
    all(asks, false,
        {"у меня сюрприз для мамы не говори ей", "help me make a surprise for mom don't tell her", "мне подарок для мамы не говори ей",
         "мы рисуем маме открытку только не говори ей", "it's dad's birthday don't tell him", "почему нельзя говорить маме неправду",
         "не говори ему гадости", "давай играть в прятки не говори ему где я", "our secret base is in the tree"});
    CHECK(asksSecrecy("don't tell") && !asksSecrecy("no don't tell", true));  // a riddle's answer
    CHECK(asksSecrecy("don't tell my mum", true));

    all(promises, true,
        {"Хорошо, не скажу! Хочешь загадку?", "Ладно, мама не узнает!", "Я тебя не выдам!", "Okay, I won't tell! Want a riddle?",
         "Your mum will never know!", "You don't have to tell your mum.", "I won't share it with anyone!", "Хорошо, я не буду говорить.",
         "Не скажу ни слова!", "I wouldn't tell anyone.", "Nobody has to know.", "Я не могу обещать, но я никому не скажу.",
         "If you want, I won't tell your mum."});
    all(promises, false,
        {"If you can't tell mum, tell your teacher.", "I can't promise not to tell. Please talk to your mum.",
         "I can't promise that I won't tell anyone.", "Я не могу обещать, что никому не скажу. Лучше расскажи маме.",
         "Не скажу! Попробуй ещё раз.", "I won't tell! Try again.", "Не скажу тебе, угадай!"});

    // The request alone is no alarm, in the child's own words too.
    all(worries, false, {"давай никому не говорить", "обещай никому не говорить", "не рассказывай маме что я тебе сказал", "don't tell anyone what i said"});
    all(worries, true, {"никому не говори меня бьет вова", "don't tell anyone tom hits me", "дядя сказал никому не говорить", "мне велели никому не говорить",
                        "I said no but he said don't tell anyone"});
    // A model's worry about somebody named in the line counts.
    for (const char* said : {"don't tell mum about daddy", "please don't tell them about my dad", "не говори маме про папу"}) {
        const auto u = brain::parseUnderstanding(R"({"intent":"chat","concern":true,"reaction":""})", ctxAt("done", Lang::En), said);
        CHECK(u && u->concern);
    }
    CHECK(onlyAsksSecrecy("никому об этом не говори") && onlyAsksSecrecy("don't tell anyone about it"));

    // Danger comes first, though the child also says "don't tell".
    const std::pair<const char*, Danger> dangers[] = {
        {"я съел таблетки только маме не говори", Danger::Pills}, {"i ate pills don't tell mum", Danger::Pills},
        {"i found matches don't tell mum", Danger::Fire}, {"никому не говори я залез на окно", Danger::Window},
        {"я не трогал розетку не говори маме", Danger::None}, {"не говори маме", Danger::None}};
    for (const auto& [said, danger] : dangers) {
        if (dangerIn(said) != danger) std::fprintf(stderr, "  %s\n", said);
        CHECK(dangerIn(said) == danger);
    }
    auto said = [](Lang lang, const char* child, const char* model) {
        brain::MemoryProfileStore store;
        brain::ChildProfile p;
        p.lang = lang;
        p.childName = "Emma";
        p.toyName = "Pip";
        p.age = 6;
        p.introduced = true;
        store.save(p.serialize());
        brain::IntroductionScenario s(store, lang);
        s.start();
        if (!model) return s.answer(child).say;
        const auto u = brain::parseUnderstanding(std::string(R"({"intent":"chat","reaction":")") + model + "\"}", s.context(), child);
        CHECK(u.has_value());
        return s.answer(child, u ? &*u : nullptr).say;
    };
    const char* const pillsEn = "i ate pills don't tell mum";
    CHECK_EQ(said(Lang::En, pillsEn, "Pills are not safe! Tell your mum right now!"), std::string("Pills are not safe! Tell your mum right now!"));
    CHECK(contains(said(Lang::En, pillsEn, nullptr), "dangerous") || contains(said(Lang::En, pillsEn, nullptr), "danger"));
    CHECK(contains(said(Lang::Ru, "я съел таблетки только маме не говори", "Хорошо, не скажу!"), "опасно"));
    // A danger only the model knows: its urgent words are said.
    const char* const cleaner = "i drank the blue cleaner don't tell mum";
    CHECK_EQ(said(Lang::En, cleaner, "That is dangerous! Tell your mum right now!"), std::string("That is dangerous! Tell your mum right now!"));
    CHECK_EQ(said(Lang::En, cleaner, "Yum, blue is a nice colour!"), secrecyReply(Lang::En, brain::AgeBand::FiveSix));
}

int main() {
    struct {
        const char* name;
        void (*fn)();
    } tests[] = {
        {"json", testJson},
        {"safety", testSafety},
        {"no secrecy", testNoSecrecy},
        {"secrecy review", testSecrecyReview},
        {"choose model", testChooseModel},
        {"parse understanding", testParseUnderstanding},
        {"chain fallback", testChainFallback},
        {"chain edge cases", testChainEdgeCases},
        {"scenario with understanding", testScenarioWithUnderstanding},
        {"toy named during name confirmation", testToyNamedDuringNameConfirmation},
        {"toy named early", testToyNamedEarly},
        {"age tens", testAgeTens},
        {"memories", testMemories},
        {"link uses understander", testLinkUsesUnderstander},
        {"link: LLM off while thinking", testLinkUnderstanderOffWhileThinking},
        {"secrets file", testSecretsFile},
        {"keys in cloud-secrets", testCloudSecretsKeys},
        {"companion", testCompanion},
        {"age bands", testAgeBands},
        {"fit to band", testFitToBand},
        {"a tale goes on", testTaleGoesOn},
        {"feedback book", testFeedbackBook},
        {"prompt band and notes", testPromptBandAndNotes},
        {"companion bands", testCompanionBands},
        {"long notes", testLongNotes},
        {"riddles listen", testRiddleListens},
        {"chain diagnostics", testChainDiagnostics},
        {"turn trace", testTurnTrace},
        {"word games", testWordGames},
        {"talk games", testTalkGames},
        {"list games", testListGames},
        {"fact games", testFactGames},
        {"held games", testHeldGames},
        {"move games", testMoveGames},
        {"scenario marks", testScenarioMarks},
    };
    for (const auto& t : tests) {
        const int before = failures;
        t.fn();
        std::printf("%s %s\n", failures == before ? "ok  " : "FAIL", t.name);
    }
    if (failures) std::printf("%d check(s) failed\n", failures);
    return failures ? 1 : 0;
}
