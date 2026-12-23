#include "sim_cloud_runs.hpp"

#include <algorithm>
#include <ctime>
#include <utility>

namespace toy::sim {

namespace json = brain::json;
using json::Value;

namespace {

constexpr size_t kMaxRun = 1800 * 1024;  // as in web/src/worker.ts: D1 keeps at most 2 MB in a row

std::string isoNow() {
    const std::time_t t = std::time(nullptr);
    std::tm tm{};
#if defined(_WIN32)
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    char buf[32];
    std::strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%SZ", &tm);
    return buf;
}

std::string runsText(size_t n) { return std::to_string(n) + (n == 1 ? " run" : " runs"); }

}  // namespace

CloudRuns::CloudRuns(Config cfg, std::unique_ptr<brain::HttpClient> http, RunStore& store, Changed changed)
    : cfg_(std::move(cfg)), http_(std::move(http)), store_(store), changed_(std::move(changed)) {}

CloudRuns::~CloudRuns() {
    {
        std::lock_guard<std::mutex> lk(m_);
        stop_ = true;
    }
    cv_.notify_all();
    if (worker_.joinable()) worker_.join();
}

void CloudRuns::start() {
    wake();
    if (!worker_.joinable()) worker_ = std::thread([this] { run(); });
}

void CloudRuns::wake() {
    {
        std::lock_guard<std::mutex> lk(m_);
        kick_ = true;
    }
    cv_.notify_all();
}

void CloudRuns::later(std::function<void()> job) {
    {
        std::lock_guard<std::mutex> lk(m_);
        jobs_.push_back(std::move(job));
    }
    cv_.notify_all();
}

void CloudRuns::run() {
    std::unique_lock<std::mutex> lk(m_);
    while (!stop_) {
        const auto due = [this] { return stop_ || kick_ || !jobs_.empty(); };
        if (!retry_) cv_.wait(lk, due);
        else if (!cv_.wait_for(lk, std::chrono::seconds(cfg_.retrySec), due)) kick_ = true;
        if (stop_) break;
        // What a person waits for goes before the sending.
        if (!jobs_.empty()) {
            const auto job = std::move(jobs_.front());
            jobs_.erase(jobs_.begin());
            lk.unlock();
            job();
            lk.lock();
            continue;
        }
        kick_ = false;
        lk.unlock();
        syncOnce();
        lk.lock();
    }
}

bool CloudRuns::query(const std::string& sql, const std::vector<std::string>& params, Value& rows, std::string& problem, SendResult* result) {
    if (!http_) {
        problem = "this build has no HTTPS";
        return false;
    }
    const CredentialsResult cr = loadCloudCredentials(cfg_.secretsPath, cfg_.databaseId);
    if (cr.state != CredentialsState::Ok) {
        problem = cr.problem;
        return false;
    }
    std::string body = "{\"sql\":" + json::quote(sql) + ",\"params\":[";
    for (size_t i = 0; i < params.size(); ++i) body += (i ? "," : "") + json::quote(params[i]);
    const auto r = http_->request("POST", cfg_.apiBase + "/accounts/" + cr.creds.accountId + "/d1/database/" + cr.creds.databaseId + "/query",
                                  {{"Authorization", "Bearer " + cr.creds.apiToken}, {"Content-Type", "application/json"}}, body + "]}",
                                  cfg_.timeoutMs);
    std::string said;
    const SendResult sent = classifyD1Response(r, said);
    if (result) *result = sent;
    switch (sent) {
        case SendResult::Sent: break;
        case SendResult::Offline: problem = "no network (" + said + ")"; return false;
        case SendResult::BadCredentials: problem = "the key in " + cfg_.secretsPath + " was refused (" + said + ")"; return false;
        case SendResult::NotFound: problem = "the database was not found (" + said + ")"; return false;
        case SendResult::Rejected: problem = "the server refused it (" + said + ")"; return false;
    }
    Value v;
    json::parse(r.body, v);
    rows = v["result"].items().empty() ? Value() : v["result"].items().front()["results"];
    return true;
}

std::string CloudRuns::syncOnce() {
    std::string problem;
    Value rows;
    std::map<std::string, std::string> remote;
    size_t waiting = 0;
    const bool read = query("SELECT head FROM runs ORDER BY id DESC LIMIT 1000", {}, rows, problem);
    if (read)
        for (const auto& row : rows.items()) {
            const std::string head = row.getString("head");
            Value h;
            if (json::parse(head, h) && !h.getString("id").empty()) remote[h.getString("id")] = head;
        }
    for (const auto& id : store_.unsent()) {
        if (remote.count(id)) {
            store_.markSent(id);
            continue;
        }
        bool more = false;
        {
            std::lock_guard<std::mutex> lk(m_);
            more = stop_ || !jobs_.empty();
            if (more) kick_ = true;  // the rest after what somebody waits for
        }
        ++waiting;
        if (!read || more) continue;
        const std::string record = store_.load(id);
        Value v, none;
        if (!json::parse(record, v)) continue;
        if (record.size() > kMaxRun) {
            problem = "a run is too big for the server";
            continue;
        }
        const std::string head = json::write(v["head"]);
        SendResult result = SendResult::Rejected;
        if (query("INSERT INTO runs (id, user, created_at, head, record) VALUES (?, ?, ?, ?, ?) ON CONFLICT (id) DO NOTHING",
                  {id, cfg_.user, isoNow(), head, record}, none, problem, &result)) {
            store_.markSent(id);
            remote.emplace(id, head);
            --waiting;
        } else if (result != SendResult::Rejected) {
            break;  // the others would fare no better
        }
    }
    if (!read || !problem.empty()) waiting = store_.unsent().size();
    std::string note = problem.empty() ? "Runs are kept on this computer and on the server, where every reviewer can compare them."
                                       : "The server cannot be reached: " + problem + ". Runs are kept on this computer" +
                                             (waiting ? ", " + runsText(waiting) + " will be sent later." : ".");
    bool differs = false;
    {
        std::lock_guard<std::mutex> lk(m_);
        if (read && remote != remote_) {
            remote_ = std::move(remote);
            differs = true;
        }
        differs = differs || note != note_;
        note_ = note;
        retry_ = waiting > 0;
    }
    if (differs && changed_) changed_(note);
    return problem;
}

std::string CloudRuns::heads() const {
    std::map<std::string, std::string> all;
    {
        std::lock_guard<std::mutex> lk(m_);
        all = remote_;
    }
    Value here;
    json::parse(store_.heads(), here);
    for (const auto& h : here.items()) all[h.getString("id")] = json::write(h);
    std::string out;
    for (auto it = all.rbegin(); it != all.rend(); ++it) out += (out.empty() ? "" : ",") + it->second;
    return "[" + out + "]";
}

std::string CloudRuns::load(const std::string& id, std::string& problem) {
    Value rows;
    if (!query("SELECT record FROM runs WHERE id = ?", {id}, rows, problem)) return "";
    const std::string record = rows.items().empty() ? "" : rows.items().front().getString("record");
    Value v;
    if (json::parse(record, v) && v.isObject()) return record;
    problem = "This run is no longer on the server.";
    return "";
}

std::string CloudRuns::forget(const std::string& id) {
    const auto unsent = store_.unsent();
    if (std::find(unsent.begin(), unsent.end(), id) == unsent.end()) {
        std::string problem;
        Value rows;
        if (!query("DELETE FROM runs WHERE id = ? AND user = ? RETURNING id", {id, cfg_.user}, rows, problem)) return problem;
        if (rows.items().empty()) {
            if (!query("SELECT id FROM runs WHERE id = ?", {id}, rows, problem)) return problem;
            if (!rows.items().empty()) return "It was made in the online simulator. Only the reviewer who made it can delete it, there.";
        }
    }
    store_.forget(id);
    std::lock_guard<std::mutex> lk(m_);
    remote_.erase(id);
    return "";
}

std::string CloudRuns::note() const {
    std::lock_guard<std::mutex> lk(m_);
    return note_;
}

}  // namespace toy::sim
