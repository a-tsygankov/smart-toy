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

struct Off {
    bridge::OffStory mode = bridge::OffStory::Mark;
    std::deque<bridge::OffChoice> choices = {};
    std::vector<std::string> held = {};  // what a person was shown
};

Played play(const char* scenario, FakeHttp* http, bridge::RunModel llm, int stopAfter = -1, Off* off = nullptr) {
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
    if (off) {
        s.offStory = off->mode;
        host.onOff = [off](const std::string& e) {
            off->held.push_back("{" + e + "}");
            const bridge::OffChoice c = off->choices.front();
            off->choices.pop_front();
            return c;
        };
    }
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

// A story: the clock jumps, and the toy's own rules decide what is left.
const char* kStory = R"({"id":"s","title":"Story","lang":"en",
  "profile":{"child":"Emma","toy":"Bubbles","age":6,"colour":"blue","animal":"cats","birthday":"2020-02-10",
             "memories":[{"day":"2026-12-13","topic":"feelings","text":"Is sad about the rain."}]},
  "turns":[
  {"at":"2026-12-14T17:00","child":"tell me a riddle","expect":{"game":"riddle","talk":true}},
  {"at":"2026-12-14T19:50","child":"{answer}","hello":{"game":"riddle","talk":true},"expect":{"game":"more"}},
  {"child":"another riddle","must":{"game":"riddle"}},
  {"at":"2026-12-15T07:30","child":"good morning","hello":{"game":"","talk":true}},
  {"at":"2026-12-15T17:00","child":"tell me a riddle"},
  {"at":"2026-12-15T20:30","awake":true,"child":"hello","hello":{"game":"","talk":true}},
  {"at":"2026-12-22T10:00","child":"hello","hello":{"talk":false,"over":"rain"}},
  {"at":"2027-02-10T10:00","child":"hello","hello":{"age":7,"says":"birthday"}}]})";

void testStory() {
    const Played p = play(kStory, nullptr, {"script", ""});
    for (const auto& t : p.record["turns"].items())
        for (const auto& c : t["checks"].items())
            if (!c["ok"].boolean())
                std::fprintf(stderr, "  line %.0f, %s: %s\n", t["n"].num(), c.getString("what").c_str(), c.getString("got").c_str());
    const Value& head = p.record["head"];
    CHECK_EQ(head["checks"].num(), 14.0);
    CHECK_EQ(head["passed"].num(), head["checks"].num());
    CHECK_EQ(head["days"].num(), 59.0);
    CHECK_EQ(head["talks"].num(), 6.0);
    CHECK_EQ(head["off"].num(), 0.0);
    CHECK(head["patient"].boolean());
    const auto& turns = p.record["turns"].items();
    CHECK_EQ(turns[2].getString("at"), std::string("2026-12-14T19:51"));  // a minute a line
    CHECK_EQ(turns[1]["wakes"]["away"].num(), 170.0);
    CHECK(turns[1]["wakes"]["gameKept"].boolean());
    CHECK_EQ(turns[3]["wakes"].getString("game"), std::string("riddle"));
    CHECK(!turns[3]["wakes"]["gameKept"].boolean());
    CHECK(turns[5]["wakes"]["on"].boolean());
    CHECK(contains(brain::json::write(turns[6]["wakes"]["over"]), "sad"));
    CHECK_EQ(turns[7]["wakes"]["age"].num(), 7.0);
    // The end can be saved like a toy's own state.
    const Value& state = p.record["state"];
    CHECK_EQ(state.getString("at"), std::string("2027-02-10T10:00"));
    CHECK(contains(state.getString("profile"), "child_name=Emma"));
    CHECK(contains(state.getString("profile"), "last_talk=2027-02-10T10:00"));
    CHECK(contains(state.getString("talk"), "at=2027-02-10T10:00"));
    // Twice the same story is twice the same.
    const Played q = play(kStory, nullptr, {"script", ""});
    CHECK_EQ(brain::json::write(q.record["turns"]), brain::json::write(p.record["turns"]));

    const auto problem = [](const char* turns) {
        return bridge::scenarioProblem(parsed(std::string(R"({"id":"x","lang":"en","turns":[)") + turns + "]}"));
    };
    CHECK(problem(R"({"at":"2026-12-14T17:00","child":"a"},{"at":"2026-12-14T17:00","child":"b"})").empty());
    CHECK(contains(problem(R"({"at":"2026-12-14T17:00","child":"a"},{"at":"2026-12-13T17:00","child":"b"})"), "earlier"));
    CHECK(contains(problem(R"({"at":"2026-12-14 17:00","child":"a"})"), "cannot be read"));
    CHECK(contains(problem(R"({"child":"a"},{"at":"2026-12-13T17:00","child":"b"})"), "no time"));
    CHECK(contains(problem(R"({"child":"a","must":{"smell":"b"}})"), "smell"));
    CHECK(contains(problem(R"({"child":"a","right":{"intent":"chat"}})"), "says nothing"));
}

// Off the story: the same line with a wrong reply, and what can be done.
const char* kLost = R"({"id":"l","title":"Lost","lang":"en","profile":{"child":"Emma","toy":"Bubbles","age":6,"colour":"blue","animal":"cats"},"turns":[
  {"at":"2026-12-14T17:00","child":"we went to the zoo"},
  {"child":"my hamster is called Pip","must":{"remembers":"Pip"},
   "right":{"intent":"chat","reaction":"Pip is a lovely name!","remember":[{"topic":"pets","fact":"Has a hamster called Pip.","world":"real"}]}},
  {"child":"what do you know about him?"}]})";

void testOffStory() {
    using Do = bridge::OffChoice::Do;
    const bridge::RunModel model{"groq", "llama-3.1-8b-instant"};
    const auto http = [] {
        FakeHttp h;
        h.on(200, R"({"intent":"chat","reaction":"The zoo is fun!","remember":[{"topic":"activities","fact":"Went to the zoo.","world":"real"}]})");
        h.on(200, R"({"intent":"chat","reaction":"I like bananas!"})");
        return h;
    };
    const auto second = [](const Played& p) { return p.record["turns"].items().at(1); };

    FakeHttp a = http();
    const Played marked = play(kLost, &a, model);
    CHECK_EQ(marked.record["head"]["off"].num(), 1.0);
    CHECK_EQ(marked.record["head"]["mended"].num(), 0.0);
    CHECK_EQ(second(marked)["off"].getString("did"), std::string("went on"));
    CHECK_EQ(second(marked).getString("toy"), std::string("I like bananas!"));
    CHECK(contains(brain::json::write(second(marked)["off"]["why"]), "Pip"));

    FakeHttp b = http();
    Off written{bridge::OffStory::Written};
    const Played mended = play(kLost, &b, model, -1, &written);
    CHECK_EQ(mended.record["head"]["mended"].num(), 1.0);
    CHECK_EQ(mended.record["head"]["passed"].num(), 0.0);  // the model's score, not the story's
    CHECK_EQ(second(mended).getString("toy"), std::string("Pip is a lovely name!"));
    CHECK_EQ(second(mended)["off"].getString("said"), std::string("I like bananas!"));
    const std::string kept = mended.record["state"].getString("profile");
    CHECK(contains(kept, "Has a hamster called Pip.") && contains(kept, "Went to the zoo."));
    // The next question tells the model what was said in the end.
    CHECK(contains(b.bodies.at(2), "Pip is a lovely name!") && !contains(b.bodies.at(2), "bananas"));
    CHECK(written.held.empty());

    // A person: ask again, then words of their own.
    FakeHttp c = http();
    Off ask{bridge::OffStory::Ask, {{Do::Again, ""}, {Do::Own, "Hello, Pip!"}}};
    const Played own = play(kLost, &c, model, -1, &ask);
    CHECK_EQ(ask.held.size(), size_t(2));
    CHECK_EQ(parsed(ask.held.at(0)).getString("written"), std::string("Pip is a lovely name!"));
    CHECK_EQ(second(own)["off"]["again"].num(), 1.0);
    CHECK_EQ(second(own).getString("toy"), std::string("Hello, Pip!"));
    CHECK(contains(own.record["state"].getString("profile"), "Has a hamster called Pip."));
    CHECK_EQ(second(own)["calls"].items().size(), size_t(2));

    FakeHttp d = http();
    Off stop{bridge::OffStory::Ask, {{Do::Stop, ""}}};
    const Played stopped = play(kLost, &d, model, -1, &stop);
    CHECK_EQ(stopped.record["head"].getString("stopped"), std::string("stopped by hand"));
    CHECK_EQ(stopped.record["turns"].items().size(), size_t(2));
}

// The page holds a run and says how it goes on.
void testDecide() {
    std::vector<Value> events;
    bridge::ScenarioDesk* d = nullptr;
    bridge::ScenarioDesk desk(nullptr, {}, "test", "b1", [&](const std::string& e) {
        events.push_back(parsed(e));
        if (events.back().getString("ev") != "off") return;
        CHECK(!d->decide(parsed(R"({"choice":"own","text":" "})")).empty());
        CHECK_EQ(d->decide(parsed(R"({"choice":"written"})")), std::string());
    });
    d = &desk;
    CHECK(!desk.decide(parsed(R"({"choice":"go on"})")).empty());  // nothing waits
    CHECK(!desk.start(parsed(std::string("{\"scenarios\":[") + kLost + R"(],"models":[{"provider":"script"}],"offStory":"hm"})")).empty());
    CHECK_EQ(desk.start(parsed(std::string("{\"scenarios\":[") + kLost + R"(],"models":[{"provider":"script"}],"offStory":"ask"})")), std::string());
    desk.wait();
    CHECK_EQ(events.back().getString("ev"), std::string("done"));
    size_t held = 0;
    for (const auto& e : events) {
        held += e.getString("ev") == "off";
        if (e.getString("ev") == "result") CHECK_EQ(e["record"]["head"]["mended"].num(), 1.0);
    }
    CHECK_EQ(held, size_t(1));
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
        // The story's own answers have to pass the toy's checks and do what the line needs.
        bool own = false;
        for (const auto& t : s["turns"].items()) own = own || t["right"].isObject();
        if (!own) continue;
        const std::string text = brain::json::write(s);
        Off written{bridge::OffStory::Written};
        const Played p = play(text.c_str(), nullptr, {"script", ""}, -1, &written);
        const auto& turns = s["turns"].items();
        const auto& played = p.record["turns"].items();
        CHECK_EQ(played.size(), turns.size());
        for (size_t i = 0; i < played.size() && i < turns.size(); ++i)
            if (played[i]["off"].isObject() && !contains(played[i].getString("toy"), turns[i]["right"].getString("reaction").substr(0, 12))) {
                std::fprintf(stderr, "  %s, line %zu: said “%s”\n", id.c_str(), i + 1, played[i].getString("toy").c_str());
                ++failures;
            }
    }
}

}  // namespace

int main(int argc, char** argv) {
    testRulesOnly();
    testModel();
    testLimits();
    testStory();
    testOffStory();
    testDecide();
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
