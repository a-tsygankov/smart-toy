// The model switch (sim_models.hpp): the choice and its file, and changing
// models while the toy runs. No network: a fake transport.
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "sim_models.hpp"
#include "toy/brain/json.hpp"

using namespace toy;
using sim::ModelChoice;
using sim::ModelSwitch;
namespace fs = std::filesystem;

namespace {
int failures = 0;
#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                          \
        }                                                                        \
    } while (0)

bool contains(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }

template <class F>
bool soon(F f) {
    for (int i = 0; i < 300; ++i) {
        if (f()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return false;
}

// Every server has one model and says six; "down" ones do not answer.
class Net : public brain::HttpClient {
public:
    struct Call {
        std::string url, auth;
    };
    brain::HttpResponse request(const std::string&, const std::string& url, const Headers& headers, const std::string&,
                                int) override {
        std::lock_guard<std::mutex> lk(m_);
        Call c{url, ""};
        for (const auto& [k, v] : headers)
            if (k == "Authorization") c.auth = v;
        calls_.push_back(c);
        brain::HttpResponse r;
        if (contains(url, "down")) {
            r.error = "Could not connect to server";
            return r;
        }
        if (contains(url, "echo")) {
            // Servers that repeat what they were given, and a redirect page.
            r.status = contains(url, "moved") ? 301 : contains(url, "ok") ? 200 : 401;
            r.body = "{\"error\":\"bad key " + c.auth + " at " + url + ", see https://nas.home/\"}";
            return r;
        }
        r.status = 200;
        r.body = contains(url, "/models")
                     ? R"({"data":[{"id":"gemma3:4b"}]})"
                     : "{\"choices\":[{\"message\":{\"content\":" +
                           brain::json::quote(R"({"intent":"answer","age":6,"lang":"en","reaction":"Six!"})") + "}}]}";
        return r;
    }
    int count(const std::string& part) {
        std::lock_guard<std::mutex> lk(m_);
        int n = 0;
        for (const auto& c : calls_) n += contains(c.url, part);
        return n;
    }
    std::string auth(const std::string& part) {
        std::lock_guard<std::mutex> lk(m_);
        for (const auto& c : calls_)
            if (contains(c.url, part)) return c.auth;
        return "not called";
    }

private:
    std::mutex m_;
    std::vector<Call> calls_;
};

std::vector<brain::ProviderConfig> defaults() {
    return brain::knownProviders([](const std::string& k) { return std::string(k == "TOY_LLAMACPP_URL" ? "http://default:8080" : ""); });
}

brain::DialogueContext askAge() {
    brain::DialogueContext c;
    c.lang = brain::Lang::En;
    c.step = "ask_age";
    c.question = "How old are you?";
    return c;
}

bool isReady(ModelSwitch& s) {
    return soon([&] { return s.chain() && contains(s.chain()->healthJson(), "\"state\":\"online\""); });
}

ModelChoice own(const std::string& base, const std::string& key = "", const std::string& model = "") {
    ModelChoice c;
    c.own = true;
    c.base = base;
    c.key = key;
    c.model = model;
    return c;
}

void testAddresses() {
    for (const char* s : {"http://box:1234", "http://box:1234/", "http://box:1234/v1", "http://box:1234/v1/"}) {
        ModelChoice c = own(s);
        CHECK(sim::cleanChoice(c) && c.base == "http://box:1234");
    }
    ModelChoice path = own("https://ai.example/llm/v1");
    CHECK(sim::cleanChoice(path) && path.base == "https://ai.example/llm");
    for (const char* s : {"", "box:1234", "http://", "http:///x", "ftp://box", "file:///etc/passwd", "http://me:pw@box", "http://box/?a=1", "http://a b"}) {
        ModelChoice c = own(s);
        CHECK(!sim::cleanChoice(c));
    }
    ModelChoice header = own("http://box", "k\r\nX-Evil: 1");
    CHECK(!sim::cleanChoice(header));
}

void testFile(const fs::path& dir) {
    const std::string path = (dir / "sub" / "llm.json").u8string();
    CHECK(!sim::loadChoice(path).own);  // no file yet
    CHECK(sim::saveChoice(path, own("http://box:1", "se\"cret", "qwen3")));
    const ModelChoice c = sim::loadChoice(path);
    CHECK(c.own && c.base == "http://box:1" && c.key == "se\"cret" && c.model == "qwen3");
#ifndef _WIN32
    CHECK((fs::status(path).permissions() & fs::perms::all) == (fs::perms::owner_read | fs::perms::owner_write));
#endif
    for (const char* bad : {"{", "5", "null", "{\"use\":\"own\"}", "{\"use\":\"own\",\"base\":7}"}) {
        std::ofstream(path, std::ios::trunc) << bad;
        CHECK(!sim::loadChoice(path).own);
    }
}

void testSwitching(const fs::path& dir) {
    Net net;
    std::string log, message;
    std::mutex logMutex;
    const std::string path = (dir / "switch.json").u8string();
    const auto logger = [&](const std::string& l) {
        std::lock_guard<std::mutex> lk(logMutex);
        log += l + "\n";
    };
    {
        ModelSwitch s(net, defaults(), logger, path);
        brain::LlmChain* before = s.chain();
        CHECK(before != nullptr);
        CHECK(before->understand(askAge(), "six").has_value());
        CHECK(net.count("default:8080") > 0);

        CHECK(s.use(own("http://mine:9/v1", "k3y-9f2"), message));
        CHECK(s.chain() != before);
        CHECK(isReady(s));
        const int defaultsAsked = net.count("default:8080");
        const auto u = s.chain()->understand(askAge(), "six");
        CHECK(u && contains(u->source, "my server/gemma3:4b"));
        CHECK(net.count("mine:9/v1/chat/completions") > 0);
        CHECK(net.count("default:8080") == defaultsAsked);
        CHECK(net.auth("mine:9") == "Bearer k3y-9f2");
        CHECK(net.auth("default:8080").empty());
        // A turn that began before the change may still use the old chain.
        CHECK(before->understand(askAge(), "six").has_value());
        // Neither the address nor the key shows in what a mark carries or the page gets.
        const std::string seen = s.chain()->traceJson() + s.chain()->healthJson() + log;
        CHECK(!contains(seen, "k3y-9f2") && !contains(seen, "mine:9"));
        CHECK(!contains(s.choiceJson(), "k3y-9f2") && contains(s.choiceJson(), "\"hasKey\":true"));

        // A saved key goes only to the address it was saved with.
        CHECK(s.keyFor("http://mine:9/", "", true) == "k3y-9f2");
        CHECK(s.keyFor("http://other:9", "", true).empty());
        CHECK(s.keyFor("http://mine:9", "", false).empty());
        CHECK(s.keyFor("http://mine:9", "new", true) == "new");

        // A bad address changes nothing.
        brain::LlmChain* mine = s.chain();
        CHECK(!s.use(own("nonsense"), message) && s.chain() == mine);
    }
    {
        // Models named on the command line win for one run; the saved choice stays.
        ModelSwitch s(net, defaults(), logger, path);
        s.restore(true);
        CHECK(!s.choice().own && s.choice().base == "http://mine:9");
        CHECK(sim::loadChoice(path).own);
    }
    {
        // The next run starts with it, and can go back.
        ModelSwitch s(net, defaults(), logger, path);
        s.restore();
        CHECK(s.choice().own && s.choice().base == "http://mine:9");
        ModelChoice back = s.choice();
        back.own = false;
        CHECK(s.use(back, message));
        CHECK(s.chain()->health().at(0).name == "llamacpp");
    }
    ModelSwitch s(net, defaults(), logger, path);
    s.restore();
    CHECK(!s.choice().own && s.choice().base == "http://mine:9");  // kept for the next time
}

void testNoFallback() {
    Net net;
    std::string message;
    ModelSwitch s(net, defaults(), {}, "");
    CHECK(s.use(own("http://down:1"), message));
    CHECK(soon([&] { return contains(s.chain()->healthJson(), "\"state\":\"offline\""); }));
    CHECK(!s.chain()->understand(askAge(), "six"));
    CHECK(net.count("default:8080") == 0);
    // Without any default model the switch still works.
    ModelSwitch none(net, {}, {}, "");
    CHECK(none.chain() == nullptr);
    none.prepare();
    none.check();
    CHECK(none.use(own("http://mine:9"), message) && none.chain() != nullptr);
    CHECK(none.use({}, message) && none.chain() == nullptr);
}

// The panel lists the default models even while another server answers.
void testDefaultsList() {
    Net net;
    std::string message;
    ModelSwitch s(net, defaults(), {}, "");
    CHECK(s.use(own("http://mine:9"), message));
    CHECK(isReady(s));
    CHECK(contains(s.defaultsJson(), "\"name\":\"llamacpp\"") && !contains(s.defaultsJson(), "my server"));
    CHECK(net.count("default:8080") == 0);  // only when asked to look
    s.checkDefaults();
    CHECK(soon([&] { return contains(s.defaultsJson(), "\"state\":\"online\""); }));
    CHECK(net.count("default:8080/v1/models") > 0 && net.count("default:8080/v1/chat") == 0);
    ModelSwitch none(net, {}, {}, "");
    none.checkDefaults();
    CHECK(contains(none.defaultsJson(), "\"state\":\"none\""));
}

// One default model can be asked first; the others stay behind it.
void testPicking(const fs::path& dir) {
    Net net;
    std::string message;
    const std::string path = (dir / "pick.json").u8string();
    const auto two = [] {
        return brain::knownProviders([](const std::string& k) {
            return std::string(k == "TOY_LLAMACPP_URL" ? "http://default:8080" : k == "TOY_OLLAMA_URL" ? "http://second:11434" : "");
        });
    };
    const auto firstOf = [](ModelSwitch& s) { return s.chain()->health().at(0).name; };
    ModelChoice pick;
    pick.first = "ollama";
    {
        ModelSwitch s(net, two(), {}, path);
        CHECK(firstOf(s) == "llamacpp" && s.chain()->health().size() == 2);
        brain::LlmChain* usual = s.chain();
        CHECK(s.use(pick, message) && contains(message, "ollama first"));
        CHECK(firstOf(s) == "ollama" && s.chain()->health().size() == 2);
        CHECK(isReady(s));
        const auto u = s.chain()->understand(askAge(), "six");
        CHECK(u && contains(u->source, "ollama/"));
        CHECK(contains(s.choiceJson(), "\"first\":\"ollama\""));
        CHECK(s.use({}, message) && s.chain() == usual);
        CHECK(s.use(pick, message));
    }
    {
        // Kept for the next run, also with no address of an own server.
        ModelSwitch s(net, two(), {}, path);
        s.restore();
        CHECK(firstOf(s) == "ollama");
        // It survives a visit to an own server.
        ModelChoice mine = own("http://mine:9");
        mine.first = "ollama";
        CHECK(s.use(mine, message));
        CHECK(s.defaultsJson().find("ollama") < s.defaultsJson().find("llamacpp"));
    }
    {
        ModelSwitch s(net, two(), {}, path);
        s.restore(true);  // the command line's order wins
        CHECK(firstOf(s) == "llamacpp");
    }
    {
        // One of a provider's models by name, kept too; the page's own form
        // names none and goes back to the best of the list.
        ModelChoice named = pick;
        named.firstModel = "gemma3:12b";
        ModelSwitch s(net, two(), {}, path);
        CHECK(s.use(named, message) && contains(message, "ollama/gemma3:12b first"));
        CHECK(isReady(s));
        const auto u = s.chain()->understand(askAge(), "six");
        CHECK(u && contains(u->source, "ollama/gemma3:12b "));
        ModelSwitch again(net, two(), {}, path);
        again.restore();
        CHECK(again.choice().firstModel == "gemma3:12b" && contains(again.choiceJson(), "\"firstModel\":\"gemma3:12b\""));
        CHECK(again.use(pick, message) && again.choice().firstModel.empty());
    }
    ModelSwitch s(net, two(), {}, "");
    pick.first = "gone";
    CHECK(s.use(pick, message) && firstOf(s) == "llamacpp" && s.choice().first.empty());
}

// A server's reply may name the key or the address: neither gets further.
void testRepliesAreClean() {
    for (const char* base : {"http://echo-refused:1", "http://echo-moved:1", "http://echo-ok:1"})
        for (const char* model : {"", "named"}) {
            Net net;
            std::string log, message;
            std::mutex m;
            ModelSwitch s(net, {}, [&](const std::string& l) {
                std::lock_guard<std::mutex> lk(m);
                log += l + "\n";
            }, "");
            CHECK(s.use(own(base, "k3y-9f2", model), message));
            s.chain()->check();
            s.chain()->understand(askAge(), "six");
            s.test(1, own(base, "k3y-9f2", model));
            std::string tested;
            CHECK(soon([&] {
                for (auto& t : s.takeTested()) tested = t.answer.body + t.answer.error + " ";
                return !tested.empty();
            }));
            std::lock_guard<std::mutex> lk(m);
            const std::string seen = log + s.chain()->healthJson() + s.chain()->traceJson() + tested;
            CHECK(!contains(seen, "k3y-9f2") && !contains(seen, "http://echo"));
            if (!contains(base, "ok")) CHECK(!contains(seen, "nas.home"));
        }
}

// The performance log hears of every model's requests, also after a change.
void testCallsAreTold() {
    Net net;
    std::string message, told;
    std::mutex m;
    ModelSwitch s(net, defaults(), {}, "", [&](const brain::LlmCall& c, const std::string&) {
        std::lock_guard<std::mutex> lk(m);
        told += c.provider + " ";
    });
    s.chain()->understand(askAge(), "six");
    CHECK(s.use(own("http://mine:9"), message) && isReady(s));
    s.chain()->understand(askAge(), "six");
    std::lock_guard<std::mutex> lk(m);
    CHECK(contains(told, "llamacpp ") && contains(told, "my server "));
}

void testTheTest() {
    Net net;
    ModelSwitch s(net, defaults(), {}, "");
    s.test(1, own("http://mine:9", "k"));
    s.test(2, own("http://down:1"));
    s.test(3, own("nonsense"));
    std::vector<ModelSwitch::Tested> got;
    CHECK(soon([&] {
        for (auto& t : s.takeTested()) got.push_back(t);
        return got.size() == 3;
    }));
    for (const auto& t : got) {
        if (t.request == 1) CHECK(t.answer.status == 200 && contains(t.answer.body, "gemma3:4b"));
        else CHECK(t.answer.status == 0 && !t.answer.error.empty());
    }
    CHECK(net.auth("mine:9/v1/models") == "Bearer k");
    CHECK(!s.choice().own);  // testing changes nothing
}
}  // namespace

int main() {
    const fs::path dir = fs::temp_directory_path() / ("toy-models-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(dir);
    testAddresses();
    testFile(dir);
    testSwitching(dir);
    testNoFallback();
    testDefaultsList();
    testPicking(dir);
    testRepliesAreClean();
    testCallsAreTold();
    testTheTest();
    fs::remove_all(dir);
    std::printf("models tests: %d failure(s)\n", failures);
    return failures ? 1 : 0;
}
