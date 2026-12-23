#pragma once

// Sends a grown-up's marks to the hosted simulator's D1 database (the
// `comments` table: web/migrations/0002_comments.sql), where the
// daily feedback analysis reads them next to the web reviewers' marks.
//
// Every new mark goes to an outbox first (a file in the storage folder, one
// JSON object per line), then a background thread sends it. A mark that cannot
// be sent (no network, no or bad credentials, D1 refused it) stays in the
// outbox and is tried again: after a while on its own, with the next mark,
// at the next start, or from the window's menu ("send marks to the cloud").
// Each mark carries a uid in its state, and the insert skips a uid that is
// already there, so a retry after a lost answer never stores it twice.
//
// Credentials come from cloud-secrets.local.env in the working folder (the
// repository root when started by toy/tools/run-sim.sh): CLOUDFLARE_ACCOUNT_ID
// and CLOUDFLARE_API_TOKEN (Account, D1, Edit), and optionally D1_DATABASE_ID.
// The file is read again before each attempt, so fixing it needs no restart.
// The token is never printed. No SDL here, so it is unit-tested
// (tests/cloud_marks_tests.cpp).

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "toy/brain/feedback.hpp"
#include "toy/brain/llm.hpp"

namespace toy::sim {

// The hosted simulator's database (web/wrangler.jsonc, "smart-toy-sim").
constexpr const char* kCloudMarksDatabaseId = "7428a3c0-846f-4d63-86b9-09b02e0b692c";
constexpr const char* kCloudSecretsFile = "cloud-secrets.local.env";

// NAME=value lines (also NAME="value", 'value', "export NAME=value"); # comments,
// CRLF and placeholders such as <redacted> or an empty value are skipped.
std::map<std::string, std::string> parseEnvFile(const std::string& text);

struct CloudCredentials {
    std::string accountId;
    std::string apiToken;
    std::string databaseId;
};

enum class CredentialsState { Ok, NoFile, Missing };

struct CredentialsResult {
    CredentialsState state = CredentialsState::NoFile;
    CloudCredentials creds;
    std::string problem;  // what is wrong, for a warning ("" when Ok); never holds a value
};

// Reads path. defaultDatabaseId is used when the file has no D1_DATABASE_ID.
CredentialsResult loadCloudCredentials(const std::string& path, const std::string& defaultDatabaseId);

// One mark, as a row of the comments table. state and log are JSON text.
struct CloudMark {
    std::string uid;        // also in state.uid; filled by submit() when empty
    std::string createdAt;  // ISO UTC; filled by submit() when empty
    std::string user = "toy-sim-local";
    std::string kind = "mark";  // mark | comment (on a line) | general (on none), as in web/src/worker.ts
    std::string category;   // the reason: too_hard, scary, other... or a comment's topic
    std::string text;       // the grown-up's note
    std::string better;     // a better line
    std::string line;       // what the toy said
    std::string source;     // where the line came from (script, joke.ru.3, llm:...)
    std::string build;      // the commit this toy-sim was built from
    std::string state = "{}";
    std::string log = "[]";
    std::string llm = "[]";  // the last LLM requests and answers (LlmChain::traceJson)
    // JPEG data URLs or "": the toy's face when it said the line and now, and the whole window.
    std::string shotThen, shotNow, shotWindow;
};

// One-time export of marks made before live sending (toy-sim --export-marks).
// The uid is "note-" + a hash of the note's fields, so exporting twice stores
// each note once; the insert also skips a note whose line already has a mark
// row from this user with the same reason (sent live earlier, another uid).
std::string noteUid(const brain::FeedbackNote& n, const std::string& user);
CloudMark exportedMark(const brain::FeedbackNote& n, const std::string& build);

std::string encodeOutboxLine(const CloudMark& m);
bool decodeOutboxLine(const std::string& line, CloudMark& out);
// The D1 /query request body that inserts m unless its uid is already there.
std::string d1InsertBody(const CloudMark& m);
// Adds "uid" to a JSON object's text ("{}" -> {"uid":"..."}).
std::string withUid(const std::string& stateJson, const std::string& uid);

enum class SendResult {
    Sent,
    Offline,         // no answer: network down, DNS, timeout
    BadCredentials,  // 401/403, or Cloudflare's authentication errors
    NotFound,        // the account or database id is wrong
    Rejected,        // any other refusal (5xx, SQL error); tried again later
};
// Reads a D1 /query answer. message: Cloudflare's error text, or the transport error.
SendResult classifyD1Response(const brain::HttpResponse& r, std::string& message);

class CloudMarks {
public:
    struct Config {
        std::string secretsPath = kCloudSecretsFile;
        std::string databaseId = kCloudMarksDatabaseId;
        std::string outboxPath;  // "" keeps the outbox in memory only
        std::string apiBase = "https://api.cloudflare.com/client/v4";
        int timeoutMs = 20000;    // a mark with pictures is half a megabyte
        int firstRetrySec = 30;   // after a failed attempt; doubles up to maxRetrySec
        int maxRetrySec = 600;
    };
    using Log = std::function<void(const std::string&)>;

    // http may be null (a build without HTTPS): marks then only wait in the outbox.
    CloudMarks(Config cfg, std::unique_ptr<brain::HttpClient> http, Log log);
    ~CloudMarks();
    CloudMarks(const CloudMarks&) = delete;
    CloudMarks& operator=(const CloudMarks&) = delete;

    // Loads the outbox and starts the background sender, which checks the
    // credentials at once (and sends what waits), so a problem shows at start.
    void start();
    // Queues a new mark (saved to the outbox at once) and wakes the sender.
    void submit(CloudMark m);
    // Wakes the sender now (the menu action).
    void syncNow();
    // One attempt on the caller's thread: the sender runs this; tests call it.
    void syncOnce();
    // At exit: if marks wait, gives the sender one more attempt and waits for
    // it, up to timeoutMs. What is still not sent stays in the outbox.
    void flush(int timeoutMs);

    size_t pending() const;
    // A short line for the marks page: "cloud: all 3 marks sent", "cloud: 2 waiting (no network)".
    std::string status() const;
    // What changed since the last call (a warning, or "sent 2 marks"), once; "" if nothing.
    std::string takeNotice();
    // Seconds until the sender tries again on its own; -1 when it waits for a mark or the menu.
    int retryInSec() const;

private:
    void saveOutboxLocked();
    void loadOutbox();
    void warn(const std::string& text);  // logs and notices a problem once until it changes
    void notice(const std::string& text);
    void run();

    Config cfg_;
    std::unique_ptr<brain::HttpClient> http_;
    Log log_;

    mutable std::mutex m_;
    std::condition_variable cv_;
    std::vector<CloudMark> outbox_;
    std::string notice_;
    std::string lastProblem_;    // the problem last warned about ("" after a success)
    std::string state_ = "not checked yet";
    bool checked_ = false;       // the credentials worked once this run
    size_t sentThisRun_ = 0;
    bool kick_ = false;
    bool stop_ = false;
    bool retryArmed_ = false;
    uint64_t passes_ = 0;        // attempts the sender finished, for flush()
    std::chrono::steady_clock::time_point retryAt_{};
    int retrySec_ = 0;
    std::thread worker_;
};

}  // namespace toy::sim
