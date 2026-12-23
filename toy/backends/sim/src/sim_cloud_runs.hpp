#pragma once

// Keeps the recorded runs of this computer (RunStore) in the hosted
// simulator's D1 database too (the `runs` table: web/migrations/0004_runs.sql),
// and shows the runs that are only there, so both simulators compare the same
// runs. A record holds the conversation it played.
//
// A run is always saved here first. A background thread sends what the server
// does not have yet; what cannot be sent waits and is tried again when the page
// asks for the runs, after the next run, after a while and at the next start.
// Credentials: the file of the marks (sim_cloud_marks.hpp). Tests:
// tests/cloud_runs_tests.cpp.

#include <chrono>
#include <condition_variable>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "sim_cloud_marks.hpp"
#include "sim_scenarios.hpp"
#include "toy/brain/json.hpp"
#include "toy/brain/llm.hpp"

namespace toy::sim {

class CloudRuns {
public:
    struct Config {
        std::string secretsPath = kCloudSecretsFile;
        std::string databaseId = kCloudMarksDatabaseId;
        std::string apiBase = "https://api.cloudflare.com/client/v4";
        std::string user = "toy-sim-local";  // whose runs these are on the server
        int timeoutMs = 20000;
        int retrySec = 120;
    };
    using Changed = std::function<void(const std::string& note)>;
    // changed: called on the background thread when the list or the note is another.
    CloudRuns(Config cfg, std::unique_ptr<brain::HttpClient> http, RunStore& store, Changed changed = {});
    ~CloudRuns();
    CloudRuns(const CloudRuns&) = delete;
    CloudRuns& operator=(const CloudRuns&) = delete;

    // Starts the background thread, which syncs at once.
    void start();
    // Syncs soon.
    void wake();
    // Does this on the background thread, after what it is doing now.
    void later(std::function<void()> job);

    // Reads the server's list and sends what it lacks, on the caller's thread.
    // "" or what went wrong.
    std::string syncOnce();
    // The heads of this computer and the server, newest first: a JSON array.
    std::string heads() const;
    // A run of the server; "" and problem if it cannot be had.
    std::string load(const std::string& id, std::string& problem);
    // Deletes a run on the server and here. "" or why not.
    std::string forget(const std::string& id);
    // Where the runs are, for the page.
    std::string note() const;

private:
    // One statement. False: problem says why.
    bool query(const std::string& sql, const std::vector<std::string>& params, brain::json::Value& rows, std::string& problem,
               SendResult* result = nullptr);
    void run();

    Config cfg_;
    std::unique_ptr<brain::HttpClient> http_;
    RunStore& store_;
    Changed changed_;

    mutable std::mutex m_;
    std::condition_variable cv_;
    std::map<std::string, std::string> remote_;  // id -> head
    std::string note_;
    std::vector<std::function<void()>> jobs_;
    bool kick_ = false, retry_ = false, stop_ = false;
    std::thread worker_;
};

}  // namespace toy::sim
