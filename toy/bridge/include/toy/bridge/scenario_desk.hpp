// The simulators' side of scenario runs (scenario_run.hpp): one thread that
// plays a list of scenarios with a list of models, and tells the page what
// happens as JSON events (docs/protocols/scenario-run-v1.md):
//   {"ev":"models","models":[{"id","provider","model","first"}],"problems":["groq: …"]}
//   {"ev":"start","batch":"…","total":6}
//   {"ev":"run","index":0,"scenario":"…","title":"…","llm":"…","attempt":1}
//   {"ev":"turn","index":0,"turn":{…}}
//   {"ev":"result","index":0,"record":{…}}
//   {"ev":"off","index":0,"turn":{…},"why":["…"],"written":"…"}  waits for decide()
//   {"ev":"done","stopped":false}
#pragma once

#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "toy/bridge/scenario_run.hpp"

namespace toy::bridge {

class ScenarioDesk {
public:
    // Called on the desk's thread.
    using Emit = std::function<void(const std::string& event)>;

    // http null or no providers: only "script" runs.
    ScenarioDesk(brain::HttpClient* http, std::vector<brain::ProviderConfig> providers, std::string origin, std::string build,
                 Emit emit);
    ~ScenarioDesk();
    ScenarioDesk(const ScenarioDesk&) = delete;
    ScenarioDesk& operator=(const ScenarioDesk&) = delete;

    // {"scenarios":[{…}],"models":[{"provider":"groq","model":"…"},{"provider":"script"}],
    //  "repeat":1,"everyTurn":false,"patient":false,"offStory":"mark"}. "" or why it did not start.
    std::string start(const brain::json::Value& request);
    // Asks every provider which models it has. "" or why not.
    std::string listModels();
    // What to do about the line the run is held at (scenario_run.hpp OffChoice).
    // "" or why not.
    std::string decide(const brain::json::Value& choice);
    // Holds the run after the line that is under way, as if it had left the story.
    void look();
    // Ends after the request that is under way.
    void stop();
    bool busy() const { return busy_; }
    // Waits until nothing runs (the command line).
    void wait();

private:
    std::string launch(std::function<void()> work);

    brain::HttpClient* http_;
    std::vector<brain::ProviderConfig> providers_;
    std::string origin_, build_;
    Emit emit_;
    std::thread thread_;
    std::atomic<bool> busy_{false};
    std::mutex m_;
    std::condition_variable wake_;
    bool stop_ = false, look_ = false, held_ = false;
    std::optional<OffChoice> choice_;
};

}  // namespace toy::bridge
