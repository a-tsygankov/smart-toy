// Tests of keeping recorded runs on the server (sim_cloud_runs.hpp). A small
// stand-in for the D1 table answers; nothing here touches the network.
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <string>

#include "sim_cloud_runs.hpp"
#include "toy/brain/json.hpp"

using namespace toy;
using namespace toy::sim;
using brain::json::Value;
namespace fs = std::filesystem;

namespace {

int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::fprintf(stderr, "  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                          \
        }                                                                        \
    } while (0)

bool contains(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }

Value parsed(const std::string& text) {
    Value v;
    CHECK(brain::json::parse(text, v));
    return v;
}

struct Row {
    std::string user, head, record;
};

// The runs table.
struct Table {
    std::mutex m;
    std::map<std::string, Row> rows;
    int status = 200;
    std::string refuse;  // an id it does not take
    int inserts = 0;
};

class FakeD1 : public brain::HttpClient {
public:
    explicit FakeD1(Table& t) : t_(t) {}
    brain::HttpResponse request(const std::string&, const std::string&, const Headers&, const std::string& body, int) override {
        std::lock_guard<std::mutex> lk(t_.m);
        brain::HttpResponse r;
        r.status = t_.status;
        if (!r.status) r.error = "Could not resolve host";
        if (r.status != 200) return r;
        const Value q = parsed(body);
        const std::string sql = q.getString("sql");
        std::vector<std::string> p;
        for (const auto& v : q["params"].items()) p.push_back(v.str());
        std::string out;
        const auto row = [&out](const char* key, const std::string& v) {
            out += (out.empty() ? "" : ",") + std::string("{\"") + key + "\":" + brain::json::quote(v) + "}";
        };
        if (contains(sql, "SELECT head")) {
            for (auto it = t_.rows.rbegin(); it != t_.rows.rend(); ++it) row("head", it->second.head);
        } else if (contains(sql, "INSERT")) {
            if (p.at(0) == t_.refuse) {
                r.status = 500;
                return r;
            }
            ++t_.inserts;
            t_.rows.emplace(p.at(0), Row{p.at(1), p.at(3), p.at(4)});
        } else if (const auto it = t_.rows.find(p.at(0)); it != t_.rows.end()) {
            if (contains(sql, "SELECT record")) row("record", it->second.record);
            else if (contains(sql, "SELECT id")) row("id", it->first);
            else if (it->second.user == p.at(1)) {
                row("id", it->first);
                t_.rows.erase(it);
            }
        }
        r.body = "{\"success\":true,\"errors\":[],\"result\":[{\"success\":true,\"results\":[" + out + "]}]}";
        return r;
    }

private:
    Table& t_;
};

std::string record(const std::string& id) {
    return "{\"format\":1,\"head\":{\"id\":\"" + id + "\"},\"scenario\":{\"turns\":[{\"child\":\"привет\"}]},\"turns\":[]}";
}

struct Rig {
    fs::path dir = fs::temp_directory_path() / ("toy-cloud-runs-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Table table;
    RunStore store{(dir / "runs").string()};
    CloudRuns::Config cfg;
    Rig() {
        fs::create_directories(dir);
        cfg.secretsPath = (dir / "c.env").string();
        std::ofstream(cfg.secretsPath) << "CLOUDFLARE_ACCOUNT_ID=0123456789abcdef0123456789abcdef\nCLOUDFLARE_API_TOKEN=tok\n";
    }
    ~Rig() {
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
    void online(const std::string& id) { table.rows[id] = {"ann", "{\"id\":\"" + id + "\"}", record(id)}; }
    std::unique_ptr<brain::HttpClient> http() { return std::make_unique<FakeD1>(table); }
};

void testSends() {
    Rig rig;
    rig.online("2027-0");
    CHECK(rig.store.keep(record("2026-0")).empty());
    CHECK(rig.store.keep(record("2028-0")).empty());
    CHECK(rig.store.keep(record("2027-0")).empty());  // copied here by hand: the server has it
    std::string told;
    CloudRuns cloud(rig.cfg, rig.http(), rig.store, [&told](const std::string& note) { told = note; });
    CHECK(cloud.syncOnce().empty());
    CHECK(rig.table.inserts == 2);
    CHECK(rig.table.rows.at("2026-0").user == "toy-sim-local");
    CHECK(rig.table.rows.at("2026-0").record == record("2026-0"));  // with the conversation
    CHECK(rig.table.rows.at("2027-0").user == "ann");
    CHECK(rig.store.unsent().empty());
    CHECK(contains(told, "on the server"));
    told.clear();
    CHECK(cloud.syncOnce().empty());
    CHECK(rig.table.inserts == 2);
    CHECK(told.empty());  // nothing new, so the page does not read the list again
}

void testBothSides() {
    Rig rig;
    rig.online("2027-0");
    CHECK(rig.store.keep(record("2026-0")).empty());
    CloudRuns cloud(rig.cfg, rig.http(), rig.store);
    CHECK(parsed(cloud.heads()).items().size() == 1);
    CHECK(cloud.syncOnce().empty());
    const Value heads = parsed(cloud.heads());
    CHECK(heads.items().size() == 2);
    CHECK(heads.items().at(0).getString("id") == "2027-0");
    std::string problem;
    CHECK(cloud.load("2027-0", problem) == record("2027-0"));
    CHECK(cloud.load("2029-0", problem).empty() && !problem.empty());
}

void testWaits() {
    Rig rig;
    CHECK(rig.store.keep(record("2026-0")).empty());
    CHECK(rig.store.keep(record("2027-0")).empty());
    CloudRuns cloud(rig.cfg, rig.http(), rig.store);
    rig.table.status = 0;
    CHECK(contains(cloud.syncOnce(), "no network"));
    CHECK(contains(cloud.note(), "2 runs will be sent later"));
    CHECK(rig.store.unsent().size() == 2);
    // One that the server refuses does not hold up the others.
    rig.table.status = 200;
    rig.table.refuse = "2026-0";
    CHECK(!cloud.syncOnce().empty());
    CHECK(rig.table.rows.count("2027-0") == 1);
    CHECK(rig.store.unsent() == std::vector<std::string>{"2026-0"});
    CHECK(contains(cloud.note(), "1 run will be sent later"));
    rig.table.refuse.clear();
    CHECK(cloud.syncOnce().empty());
    CHECK(rig.store.unsent().empty());

    Rig bare;
    fs::remove(bare.cfg.secretsPath);
    CloudRuns none(bare.cfg, bare.http(), bare.store);
    CHECK(contains(none.syncOnce(), "not found"));
}

void testForget() {
    Rig rig;
    rig.online("2027-0");
    CHECK(rig.store.keep(record("2026-0")).empty());
    CloudRuns cloud(rig.cfg, rig.http(), rig.store);
    CHECK(cloud.syncOnce().empty());
    CHECK(contains(cloud.forget("2027-0"), "online simulator"));  // another reviewer's
    rig.table.status = 0;
    CHECK(!cloud.forget("2026-0").empty());  // it would come back
    CHECK(!rig.store.load("2026-0").empty());
    rig.table.status = 200;
    CHECK(cloud.forget("2026-0").empty());
    CHECK(rig.table.rows.count("2026-0") == 0 && rig.store.load("2026-0").empty());
    CHECK(parsed(cloud.heads()).items().size() == 1);
    CHECK(rig.store.keep(record("2030-0")).empty());
    rig.table.status = 0;
    CHECK(cloud.forget("2030-0").empty());  // never sent: only here
}

void testThread() {
    Rig rig;
    CHECK(rig.store.keep(record("2026-0")).empty());
    std::promise<void> synced, asked;
    bool first = true;
    CloudRuns cloud(rig.cfg, rig.http(), rig.store, [&](const std::string&) {
        if (std::exchange(first, false)) synced.set_value();
    });
    cloud.start();
    CHECK(synced.get_future().wait_for(std::chrono::seconds(10)) == std::future_status::ready);
    cloud.later([&] { asked.set_value(); });
    CHECK(asked.get_future().wait_for(std::chrono::seconds(10)) == std::future_status::ready);
    std::lock_guard<std::mutex> lk(rig.table.m);
    CHECK(rig.table.rows.count("2026-0") == 1);
}

}  // namespace

int main() {
    testSends();
    testBothSides();
    testWaits();
    testForget();
    testThread();
    if (failures) std::fprintf(stderr, "%d checks failed\n", failures);
    else std::printf("cloud runs: all checks passed\n");
    return failures ? 1 : 0;
}
