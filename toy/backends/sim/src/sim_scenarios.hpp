#pragma once

// Scenario runs in toy-sim (ADR 0014, docs/protocols/scenario-run-v1.md): the
// recorded runs as files on this computer, the page's requests about them, and
// the command line (--scenarios). The playing itself is bridge/scenario_run.hpp.

#include <mutex>
#include <string>
#include <vector>

#include "toy/brain/json.hpp"
#include "toy/brain/llm.hpp"
#include "toy/bridge/scenario_desk.hpp"

namespace toy::sim {

struct Options;

// Recorded runs in a folder: <id>.json, and heads/<id>.json for the list.
class RunStore {
public:
    explicit RunStore(std::string dir) : dir_(std::move(dir)) {}  // "": keeps nothing
    const std::string& dir() const { return dir_; }
    // "" or why it was not kept. record: the whole record as text.
    std::string keep(const std::string& record);
    std::string heads() const;  // JSON array, newest first
    std::string load(const std::string& id) const;  // "" if there is none
    bool forget(const std::string& id);

private:
    std::string dir_;
};

// The page's side: {"t":"scenarios","do":…,"request":n,…} in, {"t":"scenarios",…} out.
class ScenarioPage {
public:
    ScenarioPage(brain::HttpClient* http, std::vector<brain::ProviderConfig> providers, std::string build, std::string dir);
    // Answers one request, at once.
    std::string command(const brain::json::Value& m);
    // What the running scenarios told since the last call, ready to send.
    std::vector<std::string> take();

private:
    RunStore store_;
    std::mutex m_;
    std::vector<std::string> events_;
    bridge::ScenarioDesk desk_;  // last: its thread uses the ones above
};

// toy-sim --scenarios: plays them, prints a table and keeps the records.
// Returns the exit code: 0 when every run came to its end.
int runScenarioCommand(const Options& opt, brain::HttpClient* http, std::vector<brain::ProviderConfig> providers, const std::string& build);

}  // namespace toy::sim
