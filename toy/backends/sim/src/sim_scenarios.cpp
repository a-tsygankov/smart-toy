#include "sim_scenarios.hpp"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>

#include "sim_support.hpp"
#include "sim_ui_server.hpp"

namespace toy::sim {

namespace fs = std::filesystem;
namespace json = brain::json;
using json::quote;
using json::Value;

namespace {

// A record's id is a file name: nothing else may be.
bool goodId(const std::string& id) {
    return !id.empty() && id.size() <= 80 && std::all_of(id.begin(), id.end(), [](char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-' || c == '_';
    });
}

std::string read(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

// Through a second name, so that a stop in the middle leaves no half file.
bool save(const fs::path& p, const std::string& text) {
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    const fs::path part = fs::path(p).concat(".part");
    {
        std::ofstream f(part, std::ios::binary);
        f << text;
        if (!f.flush()) return false;
    }
    fs::rename(part, p, ec);
    return !ec;
}

std::vector<std::string> split(const std::string& list) {
    std::vector<std::string> out;
    for (size_t at = 0; at < list.size();) {
        size_t comma = list.find(',', at);
        if (comma == std::string::npos) comma = list.size();
        if (comma > at) out.push_back(list.substr(at, comma - at));
        at = comma + 1;
    }
    return out;
}

}  // namespace

std::string RunStore::keep(const std::string& record) {
    if (dir_.empty()) return "This simulator keeps nothing (--storage is empty).";
    Value v;
    if (!json::parse(record, v) || v["format"].num() != 1 || !v["turns"].isArray()) return "This is not a recorded run.";
    const std::string id = v["head"].getString("id");
    if (!goodId(id)) return "The run has no usable id.";
    const fs::path dir = fs::u8path(dir_);
    if (!save(dir / (id + ".json"), record) || !save(dir / "heads" / (id + ".json"), json::write(v["head"])))
        return "Could not write to " + dir_ + ".";
    return "";
}

std::string RunStore::heads() const {
    std::vector<fs::path> files;
    std::error_code ec;
    if (!dir_.empty())
        for (fs::directory_iterator it(fs::u8path(dir_) / "heads", ec), end; !ec && it != end; it.increment(ec))
            if (it->path().extension() == ".json") files.push_back(it->path());
    std::sort(files.rbegin(), files.rend());
    std::string out;
    for (const auto& f : files) {
        const std::string head = read(f);
        Value v;
        if (json::parse(head, v) && v.isObject()) out += (out.empty() ? "" : ",") + head;
    }
    return "[" + out + "]";
}

std::string RunStore::load(const std::string& id) const {
    return dir_.empty() || !goodId(id) ? "" : read(fs::u8path(dir_) / (id + ".json"));
}

bool RunStore::forget(const std::string& id) {
    if (dir_.empty() || !goodId(id)) return false;
    std::error_code ec;
    fs::remove(fs::u8path(dir_) / "heads" / (id + ".json"), ec);
    return fs::remove(fs::u8path(dir_) / (id + ".json"), ec);
}

ScenarioPage::ScenarioPage(brain::HttpClient* http, std::vector<brain::ProviderConfig> providers, std::string build, std::string dir)
    : store_(std::move(dir)), desk_(http, std::move(providers), "desktop", std::move(build), [this](const std::string& e) {
          std::lock_guard<std::mutex> lock(m_);
          events_.push_back("{\"t\":\"scenario\",\"event\":" + e + "}");
      }) {}

std::vector<std::string> ScenarioPage::take() {
    std::lock_guard<std::mutex> lock(m_);
    return std::exchange(events_, {});
}

std::string ScenarioPage::command(const Value& m) {
    const std::string what = m.getString("do");
    std::string error, data = "null";
    if (what == "models") error = desk_.listModels();
    else if (what == "start") error = desk_.start(m["plan"]);
    else if (what == "stop") desk_.stop();
    else if (what == "runs") data = store_.heads();
    else if (what == "run") {
        data = store_.load(m.getString("id"));
        if (data.empty()) error = "This run is no longer here.", data = "null";
    } else if (what == "keep") error = store_.keep(json::write(m["record"]));
    else if (what == "forget") {
        if (!store_.forget(m.getString("id"))) error = "This run is no longer here.";
    } else error = "unknown request";
    return "{\"t\":\"scenarios\",\"request\":" + std::to_string(static_cast<long>(m["request"].num())) + ",\"error\":" + quote(error) +
           ",\"data\":" + data + "}";
}

int runScenarioCommand(const Options& opt, brain::HttpClient* http, std::vector<brain::ProviderConfig> providers, const std::string& build) {
    // The simulators' own scenarios, or a file of the same shape.
    std::string text;
    if (!opt.scenarioFile.empty()) text = read(fs::u8path(opt.scenarioFile));
    else
        for (const auto& f : uiFiles())
            if (std::string(f.path) == "/scenarios.json") text.assign(reinterpret_cast<const char*>(f.data), f.size);
    Value all;
    if (!json::parse(text, all) || !all["scenarios"].isArray()) {
        std::fprintf(stderr, "toy-sim: no scenarios in %s\n", opt.scenarioFile.empty() ? "this build" : opt.scenarioFile.c_str());
        return 2;
    }
    if (opt.scenarios == "list") {
        for (const auto& s : all["scenarios"].items())
            std::printf("%-20s %2zu lines  %s\n", s.getString("id").c_str(), s["turns"].items().size(), s.getString("title").c_str());
        return 0;
    }
    const auto wanted = split(opt.scenarios);
    std::vector<Value> scenarios, models;
    for (const auto& s : all["scenarios"].items())
        if (opt.scenarios == "all" || std::find(wanted.begin(), wanted.end(), s.getString("id")) != wanted.end()) scenarios.push_back(s);
    if (scenarios.empty() || (opt.scenarios != "all" && scenarios.size() != wanted.size())) {
        std::fprintf(stderr, "toy-sim: --scenarios takes all, list or ids from the list, separated by commas\n");
        return 2;
    }
    for (const auto& m : split(opt.scenarioLlm)) {
        const size_t slash = m.find('/');
        const std::string provider = m.substr(0, slash);
        std::string model = slash == std::string::npos ? "" : m.substr(slash + 1);
        if (model.empty() && provider != "toy" && provider != "script")  // the provider's best
            for (const auto& p : providers)
                if (std::string error; http && p.name == provider)
                    if (const auto ids = brain::suitableModels(*http, p, error); !ids.empty()) model = ids.front();
        models.push_back(Value::makeObject({{"provider", Value::makeString(provider)}, {"model", Value::makeString(model)}}));
    }

    RunStore store(opt.scenarioOut.empty() ? opt.storageDir.empty() ? "" : opt.storageDir + "/runs" : opt.scenarioOut);
    bool whole = true;
    bridge::ScenarioDesk desk(http, std::move(providers), "desktop", build, [&](const std::string& event) {
        Value e;
        if (!json::parse(event, e)) return;
        const std::string ev = e.getString("ev");
        if (ev == "run") {
            std::printf("\n%s · %s · try %d\n", e.getString("title").c_str(), e.getString("llm").c_str(), static_cast<int>(e["attempt"].num()));
        } else if (ev == "turn") {
            const Value& t = e["turn"];
            std::printf("  child: %s\n  toy:   %s", t["silence"].boolean() ? "(silence)" : t.getString("child").c_str(), t.getString("toy").c_str());
            if (t["llmMs"].num() >= 0) std::printf("  [%s, %.0f ms]", t.getString("llm").c_str(), t["llmMs"].num());
            std::printf("\n");
            for (const auto& c : t["checks"].items())
                if (!c["ok"].boolean()) std::printf("         FAIL %s (%s)\n", c.getString("what").c_str(), c.getString("got").c_str());
        } else if (ev == "result") {
            const Value& h = e["record"]["head"];
            const std::string stopped = h.getString("stopped");
            std::printf("  = %.0f of %.0f checks", h["passed"].num(), h["checks"].num());
            if (h["asked"].num() > 0) std::printf(", model answered %.0f of %.0f, median %.0f ms", h["answered"].num(), h["asked"].num(), h["medianMs"].num());
            std::printf("%s%s\n", stopped.empty() ? "" : ", stopped: ", stopped.c_str());
            whole = whole && stopped.empty();
            if (store.dir().empty()) return;
            if (const std::string error = store.keep(json::write(e["record"])); !error.empty()) {
                std::fprintf(stderr, "toy-sim: %s\n", error.c_str());
                whole = false;
            }
        }
        std::fflush(stdout);
    });
    const std::string error = desk.start(Value::makeObject({{"scenarios", Value::makeArray(scenarios)},
                                                            {"models", Value::makeArray(models)},
                                                            {"repeat", Value::makeNumber(opt.scenarioRepeat)},
                                                            {"everyTurn", Value::makeBool(opt.scenarioEveryTurn)},
                                                            {"patient", Value::makeBool(opt.scenarioPatient)}}));
    if (!error.empty()) {
        std::fprintf(stderr, "toy-sim: %s\n", error.c_str());
        return 2;
    }
    desk.wait();
    if (!store.dir().empty()) std::printf("\nRecords: %s\n", store.dir().c_str());
    return whole ? 0 : 1;
}

}  // namespace toy::sim
