// Tests of sending marks to the hosted simulator's D1 database
// (sim_cloud_marks.hpp): the credentials file, the outbox that keeps marks
// that could not be sent, the D1 request and how its answers are read. A fake
// HTTP client stands in for Cloudflare; nothing here touches the network.
#include <chrono>
#include <cstdio>
#include <deque>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "sim_cloud_marks.hpp"
#include "toy/brain/json.hpp"

using namespace toy;
using namespace toy::sim;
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

const char* kAccount = "0123456789abcdef0123456789abcdef";
const char* kToken = "tok-SECRET-value-1234";

struct Call {
    std::string url, body, auth;
};

// Answers from a queue; the last answer repeats.
class FakeHttp : public brain::HttpClient {
public:
    std::deque<brain::HttpResponse> answers;
    std::vector<Call>* calls = nullptr;
    brain::HttpResponse request(const std::string&, const std::string& url, const Headers& headers,
                                const std::string& body, int) override {
        Call c{url, body, ""};
        for (const auto& [k, v] : headers)
            if (k == "Authorization") c.auth = v;
        if (calls) calls->push_back(c);
        if (answers.empty()) return {};
        brain::HttpResponse r = answers.front();
        if (answers.size() > 1) answers.pop_front();
        return r;
    }
};

brain::HttpResponse answer(int status, const std::string& body) {
    brain::HttpResponse r;
    r.status = status;
    r.body = body;
    return r;
}
brain::HttpResponse offline() {
    brain::HttpResponse r;
    r.error = "Could not resolve host";
    return r;
}
const std::string kOk = R"({"result":[{"results":[],"success":true,"meta":{"changes":1}}],"errors":[],"messages":[],"success":true})";
const std::string kAuthError = R"({"result":null,"success":false,"errors":[{"code":10000,"message":"Authentication error"}],"messages":[]})";

struct Dir {
    fs::path path;
    Dir() {
        path = fs::temp_directory_path() /
               ("toy-cloud-marks-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        fs::create_directories(path);
    }
    ~Dir() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
    std::string file(const std::string& name, const std::string& text) const {
        const fs::path p = path / name;
        std::ofstream(p, std::ios::binary) << text;
        return p.string();
    }
};

std::string goodSecrets() {
    return std::string("# Cloudflare\r\nCLOUDFLARE_ACCOUNT_ID=") + kAccount + "\r\nCLOUDFLARE_API_TOKEN=" + kToken +
           "\r\nSTUDIO_TOKEN=\r\n";
}

CloudMark mark(const std::string& line, const std::string& note) {
    CloudMark m;
    m.category = "other";
    m.line = line;
    m.text = note;
    m.source = "script";
    m.state = R"({"band":"3-4"})";
    return m;
}

struct Rig {
    Dir dir;
    std::vector<Call> calls;
    std::vector<std::string> logs;
    FakeHttp* http = nullptr;
    std::unique_ptr<CloudMarks> cloud;
    CloudMarks::Config cfg;
    explicit Rig(const std::string& secrets) {
        cfg.secretsPath = secrets.empty() ? (dir.path / "absent.env").string() : dir.file("cloud.env", secrets);
        cfg.outboxPath = (dir.path / "outbox.jsonl").string();
        make();
    }
    void make() {
        auto h = std::make_unique<FakeHttp>();
        h->calls = &calls;
        http = h.get();
        cloud = std::make_unique<CloudMarks>(cfg, std::move(h), [this](const std::string& l) { logs.push_back(l); });
    }
    size_t outboxLines() const {
        std::ifstream f(cfg.outboxPath);
        size_t n = 0;
        for (std::string l; std::getline(f, l);) n += !l.empty();
        return n;
    }
    bool loggedToken() const {
        for (const auto& l : logs)
            if (contains(l, kToken)) return true;
        return false;
    }
};

void testEnvFile() {
    const auto v = parseEnvFile(
        "# comment\r\nA=1\r\nexport B = two\r\nC=\"three # not a comment\"\r\nD='four'\r\nE=<redacted>\r\nF=\r\n"
        "G=seven  # trailing comment\r\nbad line\r\n");
    CHECK(v.at("A") == "1");
    CHECK(v.at("B") == "two");
    CHECK(v.at("C") == "three # not a comment");
    CHECK(v.at("D") == "four");
    CHECK(!v.count("E"));
    CHECK(!v.count("F"));
    CHECK(v.at("G") == "seven");
}

void testCredentials() {
    Dir d;
    auto r = loadCloudCredentials((d.path / "nope.env").string(), kCloudMarksDatabaseId);
    CHECK(r.state == CredentialsState::NoFile);
    CHECK(contains(r.problem, "nope.env not found"));

    r = loadCloudCredentials(d.file("a.env", std::string("CLOUDFLARE_ACCOUNT_ID=") + kAccount + "\n"),
                             kCloudMarksDatabaseId);
    CHECK(r.state == CredentialsState::Missing);
    CHECK(contains(r.problem, "CLOUDFLARE_API_TOKEN"));
    CHECK(!contains(r.problem, "CLOUDFLARE_ACCOUNT_ID"));

    r = loadCloudCredentials(d.file("b.env", "CLOUDFLARE_ACCOUNT_ID=<id>\nCLOUDFLARE_API_TOKEN=<token>\n"),
                             kCloudMarksDatabaseId);
    CHECK(r.state == CredentialsState::Missing);
    CHECK(contains(r.problem, "CLOUDFLARE_ACCOUNT_ID or CLOUDFLARE_API_TOKEN"));

    r = loadCloudCredentials(d.file("c.env", std::string("CLOUDFLARE_ACCOUNT_ID=../x?y\nCLOUDFLARE_API_TOKEN=") +
                                                 kToken + "\n"),
                             kCloudMarksDatabaseId);
    CHECK(r.state == CredentialsState::Missing);  // not put into a URL
    CHECK(!contains(r.problem, kToken));

    r = loadCloudCredentials(d.file("d.env", goodSecrets()), kCloudMarksDatabaseId);
    CHECK(r.state == CredentialsState::Ok);
    CHECK(r.creds.accountId == kAccount);
    CHECK(r.creds.apiToken == kToken);
    CHECK(r.creds.databaseId == kCloudMarksDatabaseId);
    CHECK(r.problem.empty());

    r = loadCloudCredentials(d.file("e.env", goodSecrets() + "D1_DATABASE_ID=aaaa-bbbb-cccc\n"), kCloudMarksDatabaseId);
    CHECK(r.creds.databaseId == "aaaa-bbbb-cccc");
}

void testInsertBody() {
    CloudMark m = mark("Ты тут? \"Во что\" поиграем?", "line 1\nline 2");
    m.uid = "sim-1";
    m.createdAt = "2026-12-20T10:00:00.000Z";
    m.shotThen = "then";
    m.shotNow = "now";
    m.shotWindow = "window";
    brain::json::Value v;
    CHECK(brain::json::parse(d1InsertBody(m), v));
    CHECK(contains(v["sql"].str(), "INSERT INTO comments"));
    CHECK(contains(v["sql"].str(), "WHERE NOT EXISTS"));
    const auto& p = v["params"].items();
    CHECK(p.size() == 16);
    if (p.size() == 16) {
        CHECK(p[0].str() == "2026-12-20T10:00:00.000Z");
        CHECK(p[1].str() == "toy-sim-local");
        CHECK(p[2].str() == "mark");
        CHECK(p[3].str() == "other");
        CHECK(p[4].str() == "line 1\nline 2");
        CHECK(p[6].str() == "Ты тут? \"Во что\" поиграем?");
        brain::json::Value st;
        CHECK(brain::json::parse(p[9].str(), st));
        CHECK(st.getString("uid") == "sim-1");
        CHECK(st.getString("band") == "3-4");
        CHECK(p[11].str() == "[]");
        CHECK(p[12].str() == "then" && p[13].str() == "now" && p[14].str() == "window");
        CHECK(p[15].str() == "sim-1");
    }
    CHECK(withUid("{}", "u") == "{\"uid\":\"u\"}");
    CHECK(withUid(withUid("{\"a\":1}", "u"), "u") == withUid("{\"a\":1}", "u"));  // not added twice
}

void testOutboxLine() {
    CloudMark m = mark("a|b\nc", "note");
    m.uid = "sim-2";
    m.createdAt = "t";
    m.kind = "general";
    m.shotWindow = "w";
    const std::string line = encodeOutboxLine(m);
    CHECK(!contains(line, "\n"));
    CloudMark back;
    CHECK(decodeOutboxLine(line, back));
    CHECK(back.uid == "sim-2" && back.line == "a|b\nc" && back.text == "note" && back.state == m.state);
    CHECK(back.kind == "general" && back.shotWindow == "w" && back.shotNow.empty());
    // A line an earlier version kept is a mark without pictures.
    CHECK(decodeOutboxLine("{\"uid\":\"sim-3\",\"line\":\"x\"}", back));
    CHECK(back.kind == "mark" && back.shotWindow.empty());
    CHECK(!decodeOutboxLine("{\"line\":\"x\"}", back));  // no uid
    CHECK(!decodeOutboxLine("not json", back));
}

void testClassify() {
    std::string msg;
    CHECK(classifyD1Response(offline(), msg) == SendResult::Offline);
    CHECK(contains(msg, "resolve"));
    CHECK(classifyD1Response(answer(200, kOk), msg) == SendResult::Sent);
    CHECK(classifyD1Response(answer(400, kAuthError), msg) == SendResult::BadCredentials);
    CHECK(msg == "Authentication error");
    CHECK(classifyD1Response(answer(403, "forbidden"), msg) == SendResult::BadCredentials);
    CHECK(classifyD1Response(
              answer(404, R"({"success":false,"errors":[{"code":7404,"message":"The database x could not be found"}]})"),
              msg) == SendResult::NotFound);
    CHECK(classifyD1Response(answer(500, "oops"), msg) == SendResult::Rejected);
    CHECK(classifyD1Response(
              answer(400, R"({"success":false,"errors":[{"code":7500,"message":"no such table: comments"}]})"), msg) ==
          SendResult::Rejected);
    CHECK(msg == "no such table: comments");
}

// Offline: the marks wait in the outbox file, a warning says so once, a retry
// is scheduled; the next run loads them and sends them when the network is back.
void testOfflineThenLater() {
    Rig rig(goodSecrets());
    rig.http->answers = {offline()};
    rig.cloud->submit(mark("first", "n1"));
    rig.cloud->submit(mark("second", "n2"));
    CHECK(rig.cloud->pending() == 2);
    CHECK(rig.outboxLines() == 2);
    rig.cloud->syncOnce();
    CHECK(rig.cloud->pending() == 2);
    const std::string n = rig.cloud->takeNotice();
    CHECK(contains(n, "WARNING") && contains(n, "no network") && contains(n, "2 marks wait"));
    CHECK(rig.cloud->retryInSec() > 0);
    CHECK(contains(rig.cloud->status(), "2 marks wait"));
    rig.cloud->syncOnce();
    CHECK(rig.cloud->takeNotice().empty());  // the same problem is not said again
    CHECK(rig.calls.size() == 2);            // stops at the first failure each time
    CHECK(rig.calls[0].auth == std::string("Bearer ") + kToken);
    CHECK(contains(rig.calls[0].url, std::string("/accounts/") + kAccount + "/d1/database/" + kCloudMarksDatabaseId +
                                         "/query"));
    CHECK(!rig.loggedToken());

    // A new run: the outbox is read back, and the network is there now.
    rig.make();
    rig.calls.clear();
    rig.http->answers = {answer(200, kOk)};
    rig.cloud->start();  // sends at once on its own thread
    for (int i = 0; i < 200 && rig.cloud->pending(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    CHECK(rig.cloud->pending() == 0);
    CHECK(rig.calls.size() == 2);
    CHECK(rig.calls.size() == 2 && contains(rig.calls[0].body, "first") && contains(rig.calls[1].body, "second"));
    CHECK(!fs::exists(rig.cfg.outboxPath));
    for (int i = 0; i < 100; ++i) {
        if (contains(rig.cloud->status(), "all marks sent")) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CHECK(contains(rig.cloud->status(), "all marks sent (2 marks this run)"));
    CHECK(contains(rig.cloud->takeNotice(), "sent 2 marks"));
}

void testNoSecretsFile() {
    Rig rig("");
    rig.cloud->submit(mark("kept", ""));
    rig.cloud->syncOnce();
    CHECK(rig.calls.empty());
    CHECK(rig.cloud->pending() == 1);
    const std::string n = rig.cloud->takeNotice();
    CHECK(contains(n, "WARNING") && contains(n, "absent.env not found") && contains(n, "1 mark waits"));
    CHECK(rig.cloud->retryInSec() == -1);  // waits for the next mark or the menu
    // The file appears: the next attempt reads it and sends.
    std::ofstream(rig.cfg.secretsPath, std::ios::binary) << goodSecrets();
    rig.http->answers = {answer(200, kOk)};
    rig.cloud->syncOnce();
    CHECK(rig.cloud->pending() == 0);
    CHECK(contains(rig.cloud->takeNotice(), "sent 1 mark"));
}

void testMissingToken() {
    Rig rig(std::string("CLOUDFLARE_ACCOUNT_ID=") + kAccount + "\n");
    rig.cloud->syncOnce();
    CHECK(rig.calls.empty());
    CHECK(contains(rig.cloud->takeNotice(), "has no CLOUDFLARE_API_TOKEN"));
}

void testBadCredentials() {
    Rig rig(goodSecrets());
    rig.http->answers = {answer(400, kAuthError)};
    rig.cloud->submit(mark("x", ""));
    rig.cloud->syncOnce();
    CHECK(rig.cloud->pending() == 1);
    const std::string n = rig.cloud->takeNotice();
    CHECK(contains(n, "WARNING") && contains(n, "were refused") && contains(n, "Authentication error"));
    CHECK(!contains(n, kToken));
    CHECK(rig.cloud->retryInSec() == -1);  // no point retrying the same token on a timer
    CHECK(contains(rig.cloud->status(), "credentials refused"));
}

// With nothing waiting, the first attempt checks the credentials (SELECT 1),
// so a problem shows when the window opens rather than at the first mark.
void testStartupCheck() {
    Rig rig(goodSecrets());
    rig.http->answers = {answer(200, kOk)};
    rig.cloud->syncOnce();
    CHECK(rig.calls.size() == 1 && contains(rig.calls[0].body, "SELECT 1"));
    CHECK(contains(rig.cloud->takeNotice(), "connected"));
    CHECK(contains(rig.cloud->status(), "connected"));
    rig.cloud->syncOnce();
    CHECK(rig.calls.size() == 1);  // checked once per run
}

}  // namespace

void testExportedMark() {
    brain::FeedbackNote n;
    n.day = "2026-12-18";
    n.reason = brain::MarkReason::TooHard;
    n.child = "Kid";
    n.line = "What is seven times eight?";
    n.source = "riddle.en.7";
    n.note = "too hard for her";
    n.lang = brain::Lang::En;
    n.band = "3-4";
    const CloudMark m = exportedMark(n, "abc123");
    CHECK(m.category == "too_hard");
    CHECK(m.line == n.line && m.source == n.source && m.text == n.note && m.build == "abc123");
    CHECK(m.uid.rfind("note-", 0) == 0);
    CHECK(m.uid == exportedMark(n, "other build").uid);  // the same note, the same uid: exporting twice is safe
    brain::FeedbackNote other = n;
    other.note = "another note";
    CHECK(m.uid != exportedMark(other, "abc123").uid);
    brain::json::Value st;
    CHECK(brain::json::parse(m.state, st));
    CHECK(st["exported"].isBool() && st["exported"].boolean());
    CHECK(st.getString("child") == "Kid" && st.getString("scope") == "child");
    CHECK(st.getString("band") == "3-4" && st.getString("lang") == "en");
    // The export's insert also skips a line this user already marked for this reason.
    CloudMark sent = m;
    sent.createdAt = "2026-12-20T10:00:00.000Z";
    brain::json::Value v;
    CHECK(brain::json::parse(d1InsertBody(sent), v));
    CHECK(contains(v["sql"].str(), "AND user = ? AND category = ? AND line = ?"));
    const auto& p = v["params"].items();
    CHECK(p.size() == 19);
    if (p.size() == 19) {
        CHECK(p[15].str() == m.uid);
        CHECK(p[16].str() == "toy-sim-local" && p[17].str() == "too_hard" && p[18].str() == n.line);
    }
    // A live mark keeps the plain insert.
    sent.uid = "sim-1";
    CHECK(brain::json::parse(d1InsertBody(sent), v));
    CHECK(!contains(v["sql"].str(), "AND line = ?"));
}

int main() {
    testEnvFile();
    testCredentials();
    testInsertBody();
    testExportedMark();
    testOutboxLine();
    testClassify();
    testOfflineThenLater();
    testNoSecretsFile();
    testMissingToken();
    testBadCredentials();
    testStartupCheck();
    if (failures) {
        std::fprintf(stderr, "cloud_marks_tests: %d failure(s)\n", failures);
        return 1;
    }
    std::printf("cloud_marks_tests: all passed\n");
    return 0;
}
