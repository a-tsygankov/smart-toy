#include "toy/bridge/scenario_desk.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <utility>

namespace toy::bridge {

namespace json = brain::json;
using json::quote;

ScenarioDesk::ScenarioDesk(brain::HttpClient* http, std::vector<brain::ProviderConfig> providers, std::string origin,
                           std::string build, Emit emit)
    : http_(http), providers_(std::move(providers)), origin_(std::move(origin)), build_(std::move(build)), emit_(std::move(emit)) {}

ScenarioDesk::~ScenarioDesk() {
    stop();
    wait();
}

void ScenarioDesk::wait() {
    if (thread_.joinable()) thread_.join();
}

void ScenarioDesk::stop() {
    {
        std::lock_guard<std::mutex> lock(m_);
        stop_ = true;
    }
    wake_.notify_all();
}

std::string ScenarioDesk::decide(const json::Value& choice) {
    OffChoice c;
    if (!parseOffChoice(choice, c)) return "Say what the toy should have said.";
    {
        std::lock_guard<std::mutex> lock(m_);
        if (!held_) return "Nothing is waiting.";
        choice_ = std::move(c);
    }
    wake_.notify_all();
    return "";
}

void ScenarioDesk::look() {
    std::lock_guard<std::mutex> lock(m_);
    look_ = true;
}

std::string ScenarioDesk::launch(std::function<void()> work) {
    if (busy_) return "Something is still running.";
    wait();  // over already: only tidies up
    {
        std::lock_guard<std::mutex> lock(m_);
        stop_ = look_ = held_ = false;
    }
    busy_ = true;
    thread_ = std::thread([this, work = std::move(work)] {
        work();
        busy_ = false;
    });
    return "";
}

std::string ScenarioDesk::listModels() {
    return launch([this] {
        std::string models, problems;
        for (const auto& p : providers_) {
            std::string error;
            const auto ids = http_ ? brain::suitableModels(*http_, p, error) : std::vector<std::string>{};
            for (size_t i = 0; i < ids.size(); ++i)
                models += (models.empty() ? "" : ",") + ("{\"id\":" + quote(p.name + "/" + ids[i])) + ",\"provider\":" + quote(p.name) +
                          ",\"model\":" + quote(ids[i]) + ",\"first\":" + (i ? "false" : "true") + "}";
            if (ids.empty()) problems += (problems.empty() ? "" : ",") + quote(p.name + ": " + (error.empty() ? "no model" : error));
        }
        busy_ = false;  // before the page hears of it and starts a run
        emit_("{\"ev\":\"models\",\"models\":[" + models + "],\"problems\":[" + problems + "]}");
    });
}

std::string ScenarioDesk::start(const json::Value& request) {
    const auto scenarios = request["scenarios"].items();
    for (const auto& s : scenarios)
        if (const std::string p = scenarioProblem(s); !p.empty()) return "“" + s.getString("title", s.getString("id")) + "”: " + p + ".";
    std::vector<RunModel> models;
    for (const auto& m : request["models"].items())
        if (!m.getString("provider").empty()) models.push_back({m.getString("provider"), m.getString("model")});
    if (scenarios.empty()) return "Choose a scenario.";
    if (models.empty()) return "Choose a model.";
    const int repeat = std::clamp(static_cast<int>(request["repeat"].num()), 1, 10);
    RunSettings base;
    base.everyTurn = request["everyTurn"].boolean();
    base.patient = request["patient"].boolean();
    if (const std::string o = request.getString("offStory"); !o.empty() && !parseOffStory(o, base.offStory)) return "Unknown: " + o + ".";
    base.origin = origin_;
    base.build = build_;
    base.batch = brain::isoUtcNow();

    return launch([this, scenarios, models, repeat, base] {
        // Without a model every try is the same: once is enough.
        const auto thinking = static_cast<size_t>(std::count_if(models.begin(), models.end(), [](const auto& m) { return m.provider != "script"; }));
        const size_t total = scenarios.size() * (thinking * static_cast<size_t>(repeat) + models.size() - thinking);
        emit_("{\"ev\":\"start\",\"batch\":" + quote(base.batch) + ",\"total\":" + std::to_string(total) + "}");
        RunHost host;
        host.http = http_;
        host.providers = providers_;
        host.pause = [this](int ms) {
            std::unique_lock<std::mutex> lock(m_);
            return !wake_.wait_for(lock, std::chrono::milliseconds(ms), [this] { return stop_; });
        };
        size_t index = 0;
        bool stopped = false;
        // Scenario by scenario, so the same talk with every model is together
        // and a stop leaves whole comparisons.
        for (const auto& s : scenarios)
            for (int attempt = 1; attempt <= repeat; ++attempt)
                for (const auto& m : models) {
                    stopped = stopped || !host.pause(0);
                    if (stopped || (attempt > 1 && m.provider == "script")) continue;
                    const std::string at = std::to_string(index++);
                    emit_("{\"ev\":\"run\",\"index\":" + at + ",\"scenario\":" + quote(s.getString("id")) + ",\"title\":" +
                          quote(s.getString("title")) + ",\"llm\":" + quote(m.id()) + ",\"attempt\":" + std::to_string(attempt) + "}");
                    host.onTurn = [this, &at](const std::string& turn) { emit_("{\"ev\":\"turn\",\"index\":" + at + ",\"turn\":" + turn + "}"); };
                    host.look = [this] {
                        std::lock_guard<std::mutex> lock(m_);
                        return std::exchange(look_, false);
                    };
                    host.onOff = [this, &at](const std::string& members) {
                        {
                            std::lock_guard<std::mutex> lock(m_);
                            choice_.reset();
                            held_ = true;
                        }
                        emit_("{\"ev\":\"off\",\"index\":" + at + "," + members + "}");
                        std::unique_lock<std::mutex> lock(m_);
                        wake_.wait(lock, [this] { return stop_ || choice_; });
                        held_ = false;
                        return choice_ ? *choice_ : OffChoice{OffChoice::Do::Stop, ""};
                    };
                    RunSettings run = base;
                    run.llm = m;
                    run.attempt = attempt;
                    for (char c : base.batch)
                        if (std::isdigit(static_cast<unsigned char>(c))) run.id += c;
                    run.id += "-" + at;
                    emit_("{\"ev\":\"result\",\"index\":" + at + ",\"record\":" + runScenario(s, run, host) + "}");
                }
        stopped = stopped || !host.pause(0);
        busy_ = false;
        emit_(std::string("{\"ev\":\"done\",\"stopped\":") + (stopped ? "true" : "false") + "}");
    });
}

}  // namespace toy::bridge
