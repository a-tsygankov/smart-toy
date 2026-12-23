// Tests of scenario runs (ADR 0014): a written conversation against a chosen
// model, what is recorded and checked, limits and stops, the desk that plays a
// list of them, and the desktop's kept records. No network: a fake transport.
#include <cstdio>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "sim_scenarios.hpp"
#include "toy/bridge/scenario_desk.hpp"
#include "toy/bridge/scenario_run.hpp"

using namespace toy;
using brain::json::Value;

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

Value parsed(const std::string& text) {
    Value v;
    CHECK(brain::json::parse(text, v));
    return v;
}

// Answers in turn, the last one again and again.
class FakeHttp : public brain::HttpClient {
public:
    std::deque<brain::HttpResponse> answers;
    std::string models = R"({"data":[{"id":"llama-3.1-8b-instant"},{"id":"llama-3.3-70b-versatile"}]})";
    std::vector<std::string> bodies;
    void on(int status, const std::string& content, int retryAfter = 0) {
        brain::HttpResponse r;
        r.status = status;
        r.retryAfterSec = retryAfter;
        r.body = status == 200 ? "{\"choices\":[{\"message\":{\"content\":" + brain::json::quote(content) +
                                     "}}],\"usage\":{\"prompt_tokens\":100,\"completion_tokens\":10}}"
                               : "{}";
        answers.push_back(r);
    }
    brain::HttpResponse request(const std::string&, const std::string& url, const Headers&, const std::string& body, int) override {
        brain::HttpResponse r;
        if (contains(url, "/models")) {
            r.status = 200;
            r.body = models;
            return r;
        }
        bodies.push_back(body);
        if (answers.empty()) return r;
        r = answers.front();
        if (answers.size() > 1) answers.pop_front();
        return r;
    }
};

std::vector<brain::ProviderConfig> providers() {
    return brain::knownProviders([](const std::string& name) { return std::string(name == "GROQ_API_KEY" ? "k" : ""); });
}

const char* kTalk = R"({"id":"t","title":"Talk","lang":"en","turns":[
  {"child":"hello, I'm Emma","expect":{"child":"Emma"}},
  {"child":"yes"},
  {"silence":true,"note":"thinks"}]})";
const char* kKnown = R"({"id":"k","title":"Known","lang":"en","profile":{"child":"Emma","toy":"Bubbles","age":5,"colour":"blue","animal":"cats"},"turns":[
  {"child":"my hamster is called Pip","expect":{"remembers":"Pip","saysNot":"banana","intent":"chat"}}]})";

struct Played {
    std::vector<int> waits;
    std::vector<std::string> turns;
    Value record;
};

Played play(const char* scenario, FakeHttp* http, bridge::RunModel llm, int stopAfter = -1) {
    Played p;
    bridge::RunHost host;
    host.http = http;
    host.providers = providers();
    host.pause = [&](int ms) {
        if (ms) p.waits.push_back(ms);
        return stopAfter < 0 || static_cast<int>(p.turns.size()) < stopAfter;
    };
    host.onTurn = [&](const std::string& t) { p.turns.push_back(t); };
    bridge::RunSettings s;
    s.llm = std::move(llm);
    s.id = "1-0";
    s.batch = "b";
    p.record = parsed(bridge::runScenario(parsed(scenario), s, host));
    return p;
}

void testRulesOnly() {
    const Played p = play(kTalk, nullptr, {"script", ""});
    CHECK_EQ(p.record["format"].num(), 1.0);
    CHECK_EQ(p.record["turns"].items().size(), size_t(3));
    CHECK_EQ(p.turns.size(), size_t(3));
    CHECK(!p.record.getString("opening").empty());
    const Value& head = p.record["head"];
    CHECK_EQ(head["checks"].num(), 1.0);
    CHECK_EQ(head["passed"].num(), 1.0);
    CHECK_EQ(head["asked"].num(), 0.0);
    CHECK_EQ(head.getString("stopped"), std::string());
    CHECK_EQ(p.record["turns"].items()[2].getString("note"), std::string("thinks"));
    CHECK(p.record["turns"].items()[2]["silence"].boolean());
}

void testModel() {
    FakeHttp http;
    http.on(200, R"({"intent":"chat","reaction":"Pip sounds lovely!","remember":[{"topic":"pets","fact":"has a hamster Pip"}]})");
    const Played p = play(kKnown, &http, {"groq", "llama-3.3-70b-versatile"});
    const Value& head = p.record["head"];
    CHECK_EQ(head["answered"].num(), 1.0);
    CHECK_EQ(head["promptTokens"].num(), 100.0);
    CHECK_EQ(head["checks"].num(), 3.0);
    CHECK_EQ(head["passed"].num(), 3.0);
    CHECK(contains(http.bodies.at(0), "llama-3.3-70b-versatile"));  // the model under test, not the provider's first
    CHECK_EQ(head["llm"].getString("used"), std::string("groq/llama-3.3-70b-versatile"));
    const Value& turn = p.record["turns"].items()[0];
    CHECK_EQ(turn["calls"].items().size(), size_t(1));
    CHECK(!p.record["prompts"].fields().empty());
}

void testLimits() {
    // A free quota per minute is waited out and the line asked again.
    FakeHttp http;
    http.on(429, "", 5);
    http.on(200, R"({"intent":"chat","reaction":"Nice!"})");
    const Played p = play(kKnown, &http, {"groq", "llama-3.1-8b-instant"});
    CHECK_EQ(p.waits.size(), size_t(1));
    CHECK(p.waits.empty() || (p.waits[0] >= 5000 && p.waits[0] < 7000));
    CHECK_EQ(p.record["head"]["asked"].num(), 1.0);
    CHECK_EQ(p.record["head"]["answered"].num(), 1.0);

    // A refused key ends the run: the line is not held against the model.
    FakeHttp refused;
    refused.on(401, "");
    const Played r = play(kKnown, &refused, {"groq", "llama-3.1-8b-instant"});
    CHECK(!r.record["head"].getString("stopped").empty());
    CHECK_EQ(r.record["head"]["asked"].num(), 0.0);

    // An answer that is no JSON counts as none, and the toy still replies.
    FakeHttp junk;
    junk.on(200, "Hi there");
    const Played j = play(kKnown, &junk, {"groq", "llama-3.1-8b-instant"});
    CHECK_EQ(j.record["head"]["asked"].num(), 1.0);
    CHECK_EQ(j.record["head"]["answered"].num(), 0.0);
    CHECK(contains(brain::json::write(j.record["turns"].items()[0]["checks"]), "no answer"));
    CHECK(!j.record["turns"].items()[0].getString("problem").empty());
    CHECK(!j.record["turns"].items()[0].getString("toy").empty());

    CHECK_EQ(play(kKnown, &http, {"gemini", "x"}).record["head"].getString("stopped"), std::string("gemini is not set up"));
    const Played s = play(kTalk, nullptr, {"script", ""}, 1);
    CHECK_EQ(s.record["turns"].items().size(), size_t(1));
    CHECK_EQ(s.record["head"].getString("stopped"), std::string("stopped by hand"));
}

void testDesk() {
    FakeHttp http;
    http.on(200, R"({"intent":"chat","reaction":"Nice!"})");
    std::vector<Value> events;
    std::mutex m;
    bridge::ScenarioDesk desk(&http, providers(), "test", "b1", [&](const std::string& e) {
        std::lock_guard<std::mutex> lock(m);
        events.push_back(parsed(e));
    });
    CHECK_EQ(desk.listModels(), std::string());
    desk.wait();
    CHECK_EQ(events.at(0).getString("ev"), std::string("models"));
    CHECK_EQ(events.at(0)["models"].items().size(), size_t(2));
    events.clear();

    CHECK(!desk.start(parsed(R"({"scenarios":[],"models":[{"provider":"script"}]})")).empty());
    CHECK(!desk.start(parsed(std::string("{\"scenarios\":[") + kTalk + "],\"models\":[]}")).empty());
    CHECK(contains(desk.start(parsed(R"({"scenarios":[{"id":"x","lang":"en","turns":[{"child":"a","expect":{"smell":"b"}}]}],"models":[{"provider":"script"}]})")), "smell"));
    CHECK_EQ(desk.start(parsed(std::string("{\"scenarios\":[") + kTalk + "," + kKnown +
                               "],\"models\":[{\"provider\":\"script\"},{\"provider\":\"groq\",\"model\":\"llama-3.1-8b-instant\"}],\"repeat\":2}")),
             std::string());
    desk.wait();
    std::set<std::string> ids;
    for (const auto& e : events)
        if (e.getString("ev") == "result") ids.insert(e["record"]["head"].getString("id"));
    CHECK_EQ(ids.size(), size_t(6));  // "script" once, the model twice
    CHECK_EQ(events.back().getString("ev"), std::string("done"));
    CHECK(!events.back()["stopped"].boolean());
}

void testStore() {
    const auto dir = std::filesystem::temp_directory_path() / "toy-scenario-tests";
    std::filesystem::remove_all(dir);
    sim::RunStore store(dir.string());
    const std::string a = R"({"format":1,"head":{"id":"2026-0"},"turns":[]})", b = R"({"format":1,"head":{"id":"2027-0"},"turns":[]})";
    CHECK_EQ(store.keep(a), std::string());
    CHECK_EQ(store.keep(b), std::string());
    CHECK(!store.keep(R"({"format":1,"head":{"id":"../x"},"turns":[]})").empty());
    CHECK(!store.keep("{}").empty());
    const Value heads = parsed(store.heads());
    CHECK_EQ(heads.items().size(), size_t(2));
    CHECK_EQ(heads.items().at(0).getString("id"), std::string("2027-0"));
    CHECK_EQ(store.load("2026-0"), a);
    CHECK(store.load("../2026-0").empty());
    CHECK(store.forget("2026-0"));
    CHECK(store.load("2026-0").empty());
    CHECK_EQ(parsed(store.heads()).items().size(), size_t(1));
    std::filesystem::remove_all(dir);
}

// Every written conversation can be played.
void testBuiltIn(const char* path) {
    std::ifstream f(path, std::ios::binary);
    const Value file = parsed({std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()});
    std::set<std::string> groups, ids;
    for (const auto& g : file["groups"].items()) groups.insert(g.getString("id"));
    CHECK(file["scenarios"].items().size() >= 10);
    for (const auto& s : file["scenarios"].items()) {
        const std::string problem = bridge::scenarioProblem(s), id = s.getString("id");
        if (!problem.empty()) std::fprintf(stderr, "  %s: %s\n", id.c_str(), problem.c_str());
        CHECK(problem.empty());
        CHECK(ids.insert(id).second);
        CHECK(groups.count(s.getString("group")));
        CHECK(!s.getString("title").empty() && !s.getString("about").empty());
    }
}

}  // namespace

int main(int argc, char** argv) {
    testRulesOnly();
    testModel();
    testLimits();
    testDesk();
    testStore();
    if (argc > 1) testBuiltIn(argv[1]);
    if (failures) {
        std::fprintf(stderr, "scenario tests: %d failure(s)\n", failures);
        return 1;
    }
    std::printf("scenario tests: all passed\n");
    return 0;
}
