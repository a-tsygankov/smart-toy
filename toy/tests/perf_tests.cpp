// The performance log (docs/protocols/perf-log-v1.md): what its rows hold,
// what they must not hold, and the desktop's files.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

#include "sim_perf.hpp"
#include "toy/brain/json.hpp"

using namespace toy;
namespace fs = std::filesystem;

static int failures = 0;
#define CHECK(x) \
    do { \
        if (!(x)) { \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); \
            ++failures; \
        } \
    } while (0)

static brain::json::Value parsed(const std::string& s) {
    brain::json::Value v;
    CHECK(brain::json::parse(s, v));
    return v;
}

static std::string failed(int status, const std::string& outcome, int64_t ms = 100) {
    brain::LlmCall c;
    c.status = status;
    c.outcome = outcome;
    c.ms = ms;
    c.limitMs = 4500;
    return parsed(bridge::perfCall("r", c)).getString("failed");
}

static void rows() {
    brain::LlmCall c;
    c.at = "2026-12-23T10:00:00.000Z";
    c.provider = "groq";
    c.model = "gpt \"x\"";
    c.outcome = "ok";
    c.status = 200;
    c.ms = 640;
    c.requestBytes = 9000;
    c.responseBytes = 700;
    c.promptTokens = 2100;
    c.user = "SECRET child words";
    c.response = "SECRET answer";
    c.error = "SECRET org_123";
    const std::string text = bridge::perfCall("desktop-1", c);
    CHECK(text.find("SECRET") == std::string::npos);
    const auto v = parsed(text);
    CHECK(v.getString("t") == "call" && v.getString("run") == "desktop-1" && v.getString("model") == "gpt \"x\"");
    CHECK(v["ms"].num() == 640 && v["out"].num() == 9000 && v["promptTokens"].num() == 2100);
    CHECK(v.getString("for") == "turn" && v.getString("failed").empty());
    CHECK(!v["answerTokens"].isNumber());  // the provider did not say

    CHECK(failed(429, "used up its free daily allowance") == "daily limit");
    CHECK(failed(429, "is rate-limited") == "rate limit");
    CHECK(failed(401, "key refused (HTTP 401: org_1)") == "key refused");
    CHECK(failed(200, "unusable answer") == "unusable answer");
    CHECK(failed(0, "timeout", 4490) == "too slow");
    CHECK(failed(0, "refused") == "no connection");
    CHECK(failed(503, "failed (HTTP 503: x)") == "HTTP 503");

    bridge::TurnTrace t;
    t.at = c.at;
    t.recognizer = "typed";
    t.heard = t.understood = t.llmProblem = "SECRET";
    t.voice = "babble";
    t.recogniseMs = 0;
    t.totalMs = 12;
    const std::string turn = bridge::perfTurn("r", t);
    CHECK(turn.find("SECRET") == std::string::npos);
    const auto w = parsed(turn);
    CHECK(w["hear"].num() == 0 && w["total"].num() == 12 && w.getString("voice") == "babble");
    CHECK(!w["think"].isNumber());  // no model was asked
}

static void log(const fs::path& dir) {
    fs::remove_all(dir);
    fs::create_directories(dir);
    std::ofstream(dir / "2020-01-01.jsonl") << "{\"t\":\"run\",\"old\":1}\n";
    std::ofstream(dir / "2020-notes.txt") << "mine";
    sim::PerfLog p(dir.u8string(), "abc1234");
    CHECK(!fs::exists(dir / "2020-01-01.jsonl"));  // past its 90 days
    CHECK(fs::exists(dir / "2020-notes.txt"));
    p.ready(1234);
    // Something to measure: some work, then a pause.
    const auto start = std::chrono::steady_clock::now();
    volatile double x = 1;
    while (std::chrono::steady_clock::now() - start < std::chrono::milliseconds(400)) x = x * 1.0000001;
    p.tick();
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    p.tick();
    for (int i = 0; i < 24; ++i) {  // about 20 a second
        p.picture();
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    p.sample();
    std::ofstream(fs::path(dir) / (brain::isoUtcNow().substr(0, 10) + ".jsonl"), std::ios::app) << "{\"t\":\"use\",\"cp";  // a crash
    const auto all = parsed("[" + p.rows(1) + "]");
    CHECK(all.items().size() == 2);
    if (all.items().size() != 2) return;
    const auto &run = all.at(0), &use = all.at(1);
    CHECK(run.getString("t") == "run" && run.getString("build") == "abc1234" && run["readyMs"].num() == 1234 && run["cores"].num() >= 1);
    CHECK(run.getString("run").rfind("desktop-2", 0) == 0 && use.getString("run") == run.getString("run"));
    CHECK(use.getString("t") == "use" && use["seconds"].num() >= 1.8);
    CHECK(use["cpu"].num() > 5 && use["cpu"].num() < 110);
    CHECK(use["memory"].num() > 0.5 && use["peak"].num() >= use["memory"].num() * 0.9);
    CHECK(use["computer"].num() >= 0 && use["computer"].num() <= 100);
    CHECK(use["gap"].num() >= 290 && use["pictures"].num() > 5 && use["pictures"].num() < 21);
}

int main(int argc, char** argv) {
    rows();
    log(fs::u8path(argc > 1 ? argv[1] : ".") / "perf-test");
    if (failures == 0) std::printf("perf: all checks passed\n");
    return failures ? 1 : 0;
}
