#include "sim_cloud_marks.hpp"

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>

#include "toy/brain/json.hpp"

namespace toy::sim {

namespace json = brain::json;

namespace {

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

bool isPlaceholder(const std::string& v) {
    return v.empty() || (v.front() == '<' && v.back() == '>') || v == "GENERATE" || v == "changeme";
}

// Ids go into the URL: hex and dashes only.
bool looksLikeId(const std::string& v) {
    if (v.size() < 8 || v.size() > 64) return false;
    return std::all_of(v.begin(), v.end(), [](char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F') || c == '-';
    });
}

std::string isoNowUtc() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t t = std::chrono::system_clock::to_time_t(now);
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() % 1000;
    std::tm tm{};
#if defined(_WIN32)
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    char buf[32];
    std::strftime(buf, sizeof buf, "%Y-%m-%dT%H:%M:%S", &tm);
    char out[40];
    std::snprintf(out, sizeof out, "%s.%03dZ", buf, static_cast<int>(ms));
    return out;
}

std::string newUid() {
    std::random_device rd;
    std::mt19937_64 gen((static_cast<uint64_t>(rd()) << 32) ^ rd() ^
                        static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count()));
    char buf[40];
    std::snprintf(buf, sizeof buf, "sim-%016llx", static_cast<unsigned long long>(gen()));
    return buf;
}

std::string plural(size_t n, const char* one, const char* many) {
    return std::to_string(n) + " " + (n == 1 ? one : many);
}

}  // namespace

std::map<std::string, std::string> parseEnvFile(const std::string& text) {
    std::map<std::string, std::string> out;
    std::istringstream in(text);
    std::string raw;
    while (std::getline(in, raw)) {
        std::string line = trim(raw);
        if (line.empty() || line[0] == '#') continue;
        if (line.rfind("export ", 0) == 0) line = trim(line.substr(7));
        const size_t eq = line.find('=');
        if (eq == std::string::npos || eq == 0) continue;
        const std::string name = trim(line.substr(0, eq));
        if (!std::all_of(name.begin(), name.end(), [](char c) {
                return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
            }))
            continue;
        std::string value = trim(line.substr(eq + 1));
        if (value.size() >= 2 && (value.front() == '"' || value.front() == '\'') && value.back() == value.front()) {
            value = value.substr(1, value.size() - 2);
        } else if (const size_t hash = value.find(" #"); hash != std::string::npos) {
            value = trim(value.substr(0, hash));  // NAME=value  # comment
        }
        if (isPlaceholder(value)) continue;
        out[name] = value;
    }
    return out;
}

CredentialsResult loadCloudCredentials(const std::string& path, const std::string& defaultDatabaseId) {
    CredentialsResult r;
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        r.state = CredentialsState::NoFile;
        r.problem = path + " not found";
        return r;
    }
    std::stringstream buf;
    buf << f.rdbuf();
    const auto v = parseEnvFile(buf.str());
    auto get = [&v](const char* k) {
        const auto it = v.find(k);
        return it == v.end() ? std::string() : it->second;
    };
    r.creds.accountId = get("CLOUDFLARE_ACCOUNT_ID");
    r.creds.apiToken = get("CLOUDFLARE_API_TOKEN");
    r.creds.databaseId = get("D1_DATABASE_ID");
    if (r.creds.databaseId.empty()) r.creds.databaseId = defaultDatabaseId;
    std::vector<std::string> missing;
    if (r.creds.accountId.empty()) missing.push_back("CLOUDFLARE_ACCOUNT_ID");
    if (r.creds.apiToken.empty()) missing.push_back("CLOUDFLARE_API_TOKEN");
    if (!missing.empty()) {
        r.state = CredentialsState::Missing;
        r.problem = path + " has no ";
        for (size_t i = 0; i < missing.size(); ++i) r.problem += (i ? " or " : "") + missing[i];
        return r;
    }
    if (!looksLikeId(r.creds.accountId)) {
        r.state = CredentialsState::Missing;
        r.problem = "CLOUDFLARE_ACCOUNT_ID in " + path + " is not an account id";
        return r;
    }
    if (!looksLikeId(r.creds.databaseId)) {
        r.state = CredentialsState::Missing;
        r.problem = "D1_DATABASE_ID in " + path + " is not a database id";
        return r;
    }
    r.state = CredentialsState::Ok;
    return r;
}

std::string encodeOutboxLine(const CloudMark& m) {
    std::string s = "{";
    auto add = [&s](const char* k, const std::string& v) {
        if (s.size() > 1) s += ',';
        s += json::quote(k) + ":" + json::quote(v);
    };
    add("uid", m.uid);
    add("created_at", m.createdAt);
    add("user", m.user);
    add("kind", m.kind);
    add("category", m.category);
    add("text", m.text);
    add("better", m.better);
    add("line", m.line);
    add("source", m.source);
    add("build", m.build);
    add("state", m.state);
    add("log", m.log);
    add("llm", m.llm);
    add("shot_then", m.shotThen);
    add("shot_now", m.shotNow);
    add("shot_window", m.shotWindow);
    return s + "}";
}

bool decodeOutboxLine(const std::string& line, CloudMark& out) {
    json::Value v;
    if (!json::parse(line, v) || !v.isObject()) return false;
    out.uid = v.getString("uid");
    if (out.uid.empty()) return false;
    out.createdAt = v.getString("created_at");
    out.user = v.getString("user", "toy-sim-local");
    out.kind = v.getString("kind", "mark");
    out.category = v.getString("category");
    out.text = v.getString("text");
    out.better = v.getString("better");
    out.line = v.getString("line");
    out.source = v.getString("source");
    out.build = v.getString("build");
    out.state = v.getString("state", "{}");
    out.log = v.getString("log", "[]");
    out.llm = v.getString("llm", "[]");
    out.shotThen = v.getString("shot_then");
    out.shotNow = v.getString("shot_now");
    out.shotWindow = v.getString("shot_window");
    return true;
}

std::string withUid(const std::string& stateJson, const std::string& uid) {
    const std::string s = trim(stateJson);
    const std::string field = json::quote("uid") + ":" + json::quote(uid);
    if (s.size() < 2 || s.front() != '{') return "{" + field + "}";
    json::Value v;
    if (json::parse(s, v) && v.isObject() && v.getString("uid") == uid) return s;  // already there
    const std::string rest = trim(s.substr(1));
    return "{" + field + (rest == "}" ? "" : ",") + rest;
}

std::string noteUid(const brain::FeedbackNote& n, const std::string& user) {
    // FNV-1a 64 over the fields that make a note (not "active", which a
    // grown-up can switch later).
    uint64_t h = 1469598103934665603ULL;
    auto mix = [&h](const std::string& s) {
        for (unsigned char c : s) {
            h ^= c;
            h *= 1099511628211ULL;
        }
        h ^= 0x1f;  // field separator
        h *= 1099511628211ULL;
    };
    mix(user);
    mix(n.day);
    mix(n.child);
    mix(brain::toString(n.reason));
    mix(brain::toString(n.lang));
    mix(n.band);
    mix(n.source);
    mix(n.line);
    mix(n.note);
    mix(n.better);
    char buf[32];
    std::snprintf(buf, sizeof buf, "note-%016llx", static_cast<unsigned long long>(h));
    return buf;
}

CloudMark exportedMark(const brain::FeedbackNote& n, const std::string& build) {
    CloudMark m;
    m.category = brain::toString(n.reason);
    m.text = n.note;
    m.better = n.better;
    m.line = n.line;
    m.source = n.source;
    m.build = build;
    m.uid = noteUid(n, m.user);
    // No conversation, face or exact time survive in the saved notes: the
    // daily analysis treats these like marks without context.
    m.state = "{\"origin\":\"toy-sim (native, export)\",\"exported\":true,\"markedOn\":" + json::quote(n.day) +
              ",\"child\":" + json::quote(n.child) + ",\"scope\":" + json::quote(n.child.empty() ? "family" : "child") +
              ",\"lang\":" + json::quote(brain::toString(n.lang)) + ",\"band\":" + json::quote(n.band) +
              ",\"active\":" + (n.active ? "true" : "false") + ",\"about\":{\"band\":" + json::quote(n.band) +
              ",\"source\":" + json::quote(n.source) + "}}";
    return m;
}

std::string d1InsertBody(const CloudMark& m) {
    // Same columns as the Worker's saveComment (web/src/worker.ts).
    static const std::string insert =
        "INSERT INTO comments (created_at, user, kind, category, text, better, line, source, build, state, log, "
        "llm, screenshot, screenshot_now, screenshot_window) "
        "SELECT ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ? "
        "WHERE NOT EXISTS (SELECT 1 FROM comments WHERE json_extract(state, '$.uid') = ?)";
    // An exported note (uid "note-..."): also skip it when the same user
    // already has a mark row for that line and reason (sent live, other uid).
    static const std::string exported = insert + " AND NOT EXISTS (SELECT 1 FROM comments WHERE kind = 'mark' "
                                                 "AND user = ? AND category = ? AND line = ?)";
    std::vector<std::string> params = {m.createdAt, m.user, m.kind, m.category, m.text, m.better, m.line,
                                       m.source, m.build, withUid(m.state, m.uid), m.log, m.llm,
                                       m.shotThen, m.shotNow, m.shotWindow, m.uid};
    const bool isExport = m.uid.rfind("note-", 0) == 0;
    if (isExport) {
        params.push_back(m.user);
        params.push_back(m.category);
        params.push_back(m.line);
    }
    const std::string& sql = isExport ? exported : insert;
    std::string body = "{\"sql\":" + json::quote(sql) + ",\"params\":[";
    for (size_t i = 0; i < params.size(); ++i) body += (i ? "," : "") + json::quote(params[i]);
    return body + "]}";
}

SendResult classifyD1Response(const brain::HttpResponse& r, std::string& message) {
    message.clear();
    if (r.status == 0) {
        message = r.error.empty() ? "no answer" : r.error;
        return SendResult::Offline;
    }
    json::Value v;
    const bool parsed = json::parse(r.body, v) && v.isObject();
    if (parsed && v["success"].isBool() && v["success"].boolean() && r.status >= 200 && r.status < 300)
        return SendResult::Sent;
    std::vector<int> codes;
    if (parsed)
        for (const auto& e : v["errors"].items()) {
            if (e["code"].isNumber()) codes.push_back(static_cast<int>(e["code"].num()));
            if (message.empty()) message = e.getString("message");
        }
    if (message.empty()) message = "HTTP " + std::to_string(r.status);
    auto has = [&codes](std::initializer_list<int> want) {
        for (int c : codes)
            for (int w : want)
                if (c == w) return true;
        return false;
    };
    // 10000 authentication error, 9109 invalid token, 6003/6111 malformed
    // Authorization header, 10001 unauthorized.
    if (r.status == 401 || r.status == 403 || has({10000, 10001, 9109, 9106, 6003, 6111}))
        return SendResult::BadCredentials;
    // 7404 database not found, 7003 no such account route.
    if (r.status == 404 || has({7404, 7003})) return SendResult::NotFound;
    return SendResult::Rejected;
}

CloudMarks::CloudMarks(Config cfg, std::unique_ptr<brain::HttpClient> http, Log log)
    : cfg_(std::move(cfg)), http_(std::move(http)), log_(std::move(log)) {}

CloudMarks::~CloudMarks() {
    {
        std::lock_guard<std::mutex> lk(m_);
        stop_ = true;
    }
    cv_.notify_all();
    if (worker_.joinable()) worker_.join();
}

void CloudMarks::start() {
    loadOutbox();
    {
        std::lock_guard<std::mutex> lk(m_);
        kick_ = true;
    }
    if (!worker_.joinable()) worker_ = std::thread([this] { run(); });
    cv_.notify_all();
}

void CloudMarks::submit(CloudMark m) {
    if (m.uid.empty()) m.uid = newUid();
    if (m.createdAt.empty()) m.createdAt = isoNowUtc();
    m.state = withUid(m.state, m.uid);
    {
        std::lock_guard<std::mutex> lk(m_);
        outbox_.push_back(std::move(m));
        saveOutboxLocked();
        kick_ = true;
    }
    cv_.notify_all();
}

void CloudMarks::syncNow() {
    {
        std::lock_guard<std::mutex> lk(m_);
        kick_ = true;
    }
    cv_.notify_all();
}

size_t CloudMarks::pending() const {
    std::lock_guard<std::mutex> lk(m_);
    return outbox_.size();
}

int CloudMarks::retryInSec() const {
    std::lock_guard<std::mutex> lk(m_);
    if (!retryArmed_) return -1;
    const auto left = std::chrono::duration_cast<std::chrono::seconds>(retryAt_ - std::chrono::steady_clock::now());
    return static_cast<int>(std::max<long long>(0, left.count()));
}

std::string CloudMarks::status() const {
    std::lock_guard<std::mutex> lk(m_);
    if (outbox_.empty()) {
        if (!checked_) return "cloud: " + state_;
        return sentThisRun_ ? "cloud: all marks sent (" + plural(sentThisRun_, "mark", "marks") + " this run)"
                            : "cloud: connected, nothing waiting";
    }
    std::string s = "cloud: " + plural(outbox_.size(), "mark waits", "marks wait") + " (" + state_;
    if (retryArmed_) {
        const auto left = std::chrono::duration_cast<std::chrono::seconds>(retryAt_ - std::chrono::steady_clock::now());
        const long long sec = std::max<long long>(0, left.count());
        s += sec >= 60 ? ", next try in " + std::to_string((sec + 59) / 60) + " min"
                       : ", next try in " + std::to_string(sec) + " s";
    }
    return s + ")";
}

std::string CloudMarks::takeNotice() {
    std::lock_guard<std::mutex> lk(m_);
    std::string n;
    n.swap(notice_);
    return n;
}

void CloudMarks::notice(const std::string& text) {
    if (log_) log_("cloud: " + text);
    std::lock_guard<std::mutex> lk(m_);
    notice_ = "cloud: " + text;
}

void CloudMarks::warn(const std::string& problem) {
    size_t waiting = 0;
    {
        std::lock_guard<std::mutex> lk(m_);
        if (problem == lastProblem_) return;  // said once until it changes
        lastProblem_ = problem;
        waiting = outbox_.size();
    }
    notice("WARNING " + problem +
           (waiting ? "; " + plural(waiting, "mark waits", "marks wait") + " on this PC and will be sent later" : ""));
}

void CloudMarks::syncOnce() {
    if (!http_) {
        {
            std::lock_guard<std::mutex> lk(m_);
            state_ = "no HTTPS in this build (libcurl)";
            retryArmed_ = false;
        }
        warn("no HTTPS in this build (install libcurl), marks are not sent");
        return;
    }
    const CredentialsResult cr = loadCloudCredentials(cfg_.secretsPath, cfg_.databaseId);
    if (cr.state != CredentialsState::Ok) {
        {
            std::lock_guard<std::mutex> lk(m_);
            state_ = cr.problem;
            retryArmed_ = false;  // waits for the next mark or the menu (the file is read again then)
        }
        warn(cr.problem);
        return;
    }
    const std::string url = cfg_.apiBase + "/accounts/" + cr.creds.accountId + "/d1/database/" +
                            cr.creds.databaseId + "/query";
    const brain::HttpClient::Headers headers = {{"Authorization", "Bearer " + cr.creds.apiToken},
                                                {"Content-Type", "application/json"}};
    std::vector<CloudMark> batch;
    bool checked = false;
    {
        std::lock_guard<std::mutex> lk(m_);
        batch = outbox_;
        checked = checked_;
        state_ = "sending";
    }

    SendResult result = SendResult::Sent;
    std::string message;
    size_t sent = 0;
    if (batch.empty() && !checked) {
        // Nothing to send: check the credentials, so a problem shows at start.
        result = classifyD1Response(http_->request("POST", url, headers, "{\"sql\":\"SELECT 1\"}", cfg_.timeoutMs),
                                    message);
    }
    for (const auto& m : batch) {
        if (result != SendResult::Sent) break;
        result = classifyD1Response(http_->request("POST", url, headers, d1InsertBody(m), cfg_.timeoutMs), message);
        if (result != SendResult::Sent) break;
        ++sent;
        std::lock_guard<std::mutex> lk(m_);
        outbox_.erase(std::remove_if(outbox_.begin(), outbox_.end(),
                                     [&m](const CloudMark& o) { return o.uid == m.uid; }),
                      outbox_.end());
        saveOutboxLocked();
        ++sentThisRun_;
    }

    if (result == SendResult::Sent) {
        bool firstCheck = false, recovered = false;
        {
            std::lock_guard<std::mutex> lk(m_);
            firstCheck = !checked_;
            recovered = !lastProblem_.empty();
            checked_ = true;
            lastProblem_.clear();
            state_ = "connected";
            retrySec_ = 0;
            retryArmed_ = false;
            if (!outbox_.empty()) kick_ = true;  // a mark came while sending
        }
        if (sent) notice("sent " + plural(sent, "mark", "marks") + " to the D1 database");
        else if (firstCheck || recovered) notice("connected to the D1 database; new marks are sent there");
        return;
    }

    std::string problem;
    bool retry = false;
    switch (result) {
        case SendResult::Offline: problem = "no network (" + message + ")"; retry = true; break;
        case SendResult::BadCredentials:
            problem = "the credentials in " + cfg_.secretsPath + " were refused (" + message + ")";
            break;
        case SendResult::NotFound:
            problem = "the account or D1 database was not found (" + message + ")";
            break;
        case SendResult::Rejected: problem = "D1 refused the mark (" + message + ")"; retry = true; break;
        case SendResult::Sent: break;
    }
    {
        std::lock_guard<std::mutex> lk(m_);
        state_ = result == SendResult::Offline          ? "no network"
                 : result == SendResult::BadCredentials ? "credentials refused"
                 : result == SendResult::NotFound       ? "database not found"
                                                        : "D1 refused it";
        if (retry) {
            retrySec_ = retrySec_ ? std::min(retrySec_ * 2, cfg_.maxRetrySec) : cfg_.firstRetrySec;
            retryAt_ = std::chrono::steady_clock::now() + std::chrono::seconds(retrySec_);
            retryArmed_ = !outbox_.empty();
        } else {
            retryArmed_ = false;
        }
    }
    warn(problem);
}

void CloudMarks::run() {
    std::unique_lock<std::mutex> lk(m_);
    while (!stop_) {
        if (retryArmed_) cv_.wait_until(lk, retryAt_, [this] { return stop_ || kick_; });
        else cv_.wait(lk, [this] { return stop_ || kick_; });
        if (stop_) break;
        const bool due = retryArmed_ && std::chrono::steady_clock::now() >= retryAt_;
        if (!kick_ && !due) continue;
        kick_ = false;
        retryArmed_ = false;
        lk.unlock();
        syncOnce();
        lk.lock();
        ++passes_;
        cv_.notify_all();
    }
}

void CloudMarks::flush(int timeoutMs) {
    std::unique_lock<std::mutex> lk(m_);
    if (outbox_.empty() || !worker_.joinable() || stop_) return;
    const uint64_t target = passes_ + 1;
    kick_ = true;
    cv_.notify_all();
    cv_.wait_for(lk, std::chrono::milliseconds(timeoutMs), [&] { return passes_ > target || (passes_ >= target && !kick_); });
}

void CloudMarks::loadOutbox() {
    if (cfg_.outboxPath.empty()) return;
    std::ifstream f(cfg_.outboxPath, std::ios::binary);
    if (!f) return;
    std::vector<CloudMark> loaded;
    std::string line;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        CloudMark m;
        if (!line.empty() && decodeOutboxLine(line, m)) loaded.push_back(std::move(m));
    }
    size_t n = 0;
    {
        std::lock_guard<std::mutex> lk(m_);
        for (auto& m : loaded) {
            const bool dup = std::any_of(outbox_.begin(), outbox_.end(),
                                         [&m](const CloudMark& o) { return o.uid == m.uid; });
            if (!dup) outbox_.push_back(std::move(m));
        }
        n = outbox_.size();
    }
    if (n && log_) log_("cloud: " + plural(n, "mark waits", "marks wait") + " from before; sending");
}

void CloudMarks::saveOutboxLocked() {
    if (cfg_.outboxPath.empty()) return;
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path path(cfg_.outboxPath);
    if (outbox_.empty()) {
        fs::remove(path, ec);
        return;
    }
    if (path.has_parent_path()) fs::create_directories(path.parent_path(), ec);
    const fs::path tmp = path.string() + ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) return;
        for (const auto& m : outbox_) f << encodeOutboxLine(m) << "\n";
    }
    fs::rename(tmp, path, ec);
    if (ec) {  // Windows: rename onto an existing file can fail
        fs::remove(path, ec);
        fs::rename(tmp, path, ec);
    }
}

}  // namespace toy::sim
