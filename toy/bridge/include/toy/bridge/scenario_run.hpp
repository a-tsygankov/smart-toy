// Plays a written conversation (what a child says, line by line) to the toy's
// brain with a chosen language model and records everything: each line, the
// toy's reply, what the model understood, its requests and answers, times,
// sizes, and whether what the scenario expects came true (ADR 0014). Runs of
// the same scenario with different models are then compared in the simulators.
//
// The brain is a fresh one with a memory of its own: the family's toy, its
// profile and its conversation are not touched. No audio, no real time.
//
// A scenario is a JSON object (web/public/scenarios.json, docs in
// docs/protocols/scenario-run-v1.md):
//   {"id":"first-meeting","title":"…","lang":"ru","now":"2026-12-23T10:00",
//    "profile":{"child":"Маша","toy":"Пушок","age":5,…},
//    "turns":[{"child":"привет","expect":{"child":"Маша"}},{"silence":true}]}
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "toy/brain/json.hpp"
#include "toy/brain/llm.hpp"

namespace toy::bridge {

// Who thinks for the toy in a run.
struct RunModel {
    // A provider's name with a model; "toy": the toy's own providers in their
    // order; "script": no model.
    std::string provider;
    std::string model;
    std::string id() const { return model.empty() ? provider : provider + "/" + model; }
};

struct RunSettings {
    RunModel llm;
    bool everyTurn = false;  // ask the model even when the rules are sure (ADR 0006)
    bool patient = false;    // wait up to a minute for an answer, for slow models
    std::string id;          // of the record: letters, digits, "-"
    int attempt = 1;         // 1, 2, 3… when a scenario is repeated
    std::string batch;       // runs started together share it
    std::string build, origin;  // where it ran: "web", "desktop"
};

struct RunHost {
    brain::HttpClient* http = nullptr;
    std::vector<brain::ProviderConfig> providers;
    // Sleeps; false: the run is to stop. Also asked with 0 between turns.
    std::function<bool(int ms)> pause;
    // Each turn as JSON, as soon as it is over.
    std::function<void(const std::string& turn)> onTurn = {};
};

// What is wrong with a scenario, or "".
std::string scenarioProblem(const brain::json::Value& scenario);

// Plays it and returns the record (format 1): "head" (what a list of runs shows
// and compares), the scenario, every turn, the prompts and the profile. Also for a run that had to stop
// early ("stopped" then says why).
std::string runScenario(const brain::json::Value& scenario, const RunSettings& settings, RunHost& host);

}  // namespace toy::bridge
