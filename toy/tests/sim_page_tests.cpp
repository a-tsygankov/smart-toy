// The desktop simulator's page without a window: its files, its server (who may
// connect, messages, pictures), its log and its marks.
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>

#include "sim_app.hpp"
#include "sim_page.hpp"
#include "sim_ui_server.hpp"
#include "toy/brain/json.hpp"
#include "toy/link/websocket.hpp"

using namespace toy;
using namespace toy::sim;
namespace ws = toy::link::ws;

namespace {
int failures = 0;
#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                          \
        }                                                                        \
    } while (0)

bool contains(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }

template <class F>
bool soon(F f) {
    for (int i = 0; i < 300; ++i) {
        if (f()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return false;
}

// Sends a raw request and returns everything up to the server's close (or 1 s of silence).
std::string request(uint16_t port, const std::string& text) {
    std::string err, answer;
    const auto s = link::tcpConnect("127.0.0.1", port, 2000, err);
    if (s == link::kNoSocket) return "no connection";
    link::sendAll(s, reinterpret_cast<const uint8_t*>(text.data()), text.size());
    std::vector<bool> ready;
    uint8_t buf[4096];
    while (link::waitReadable({s}, 1000, ready)) {
        const long n = link::recvSome(s, buf, sizeof buf);
        if (n <= 0) break;
        answer.append(reinterpret_cast<char*>(buf), static_cast<size_t>(n));
    }
    link::closeSocket(s);
    return answer;
}

std::string upgrade(const std::string& host, const std::string& origin, const std::string& path = "/ws") {
    return "GET " + path + " HTTP/1.1\r\nHost: " + host + "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
           "Sec-WebSocket-Version: 13\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nOrigin: " + origin + "\r\n\r\n";
}

struct Page {
    link::SocketHandle s = link::kNoSocket;
    ws::Reader in{1 << 24};
    explicit Page(uint16_t port, const std::string& path = "/ws") {
        std::string err;
        std::vector<uint8_t> rest;
        s = link::tcpConnect("127.0.0.1", port, 2000, err);
        // By hand: clientHandshake sends no Origin, as a browser would, and is refused.
        const std::string host = "127.0.0.1:" + std::to_string(port), ask = upgrade(host, "http://" + host, path);
        link::sendAll(s, reinterpret_cast<const uint8_t*>(ask.data()), ask.size());
        std::string head;
        CHECK(ws::readHead(s, 2000, head, rest, err) && contains(head, "101"));
        in.feed(rest.data(), rest.size());
    }
    ~Page() { link::closeSocket(s); }
    void send(const std::string& t) {
        const auto f = ws::encodeFrame(ws::Opcode::Text, reinterpret_cast<const uint8_t*>(t.data()), t.size(), true);
        link::sendAll(s, f.data(), f.size());
    }
    bool next(ws::Message& m) {
        std::vector<bool> ready;
        uint8_t buf[65536];
        while (!in.next(m)) {
            if (!link::waitReadable({s}, 2000, ready)) return false;
            const long n = link::recvSome(s, buf, sizeof buf);
            if (n <= 0) return false;
            in.feed(buf, static_cast<size_t>(n));
        }
        return true;
    }
};

void testFiles() {
    bool index = false, shared = false;
    for (const auto& f : uiFiles()) {
        const std::string path = f.path;
        CHECK(f.size > 0);
        if (path == "/index.html") index = contains(std::string(reinterpret_cast<const char*>(f.data), f.size), "/desktop.js");
        if (path == "/sim-ui/index.js") shared = contains(f.type, "javascript");
    }
    CHECK(index);
    CHECK(shared);
}

void testServer() {
    UiServer server(uiFiles());
    std::string err;
    CHECK(server.start(0, err));
    const std::string host = "127.0.0.1:" + std::to_string(server.port());
    const auto get = [&](const std::string& path, const std::string& h) {
        return request(server.port(), "GET " + path + " HTTP/1.1\r\nHost: " + h + "\r\n\r\n");
    };
    CHECK(contains(get("/", host), "200"));
    CHECK(contains(get("/", host), "/desktop.js"));
    CHECK(contains(get("/nothing", host), "404"));
    CHECK(!contains(get("/", "evil.example"), "200 "));  // a foreign name that points here

    // Another site's page in the same browser may not listen in.
    const std::string foreign = request(server.port(), upgrade(host, "https://evil.example"));
    CHECK(!contains(foreign, "101"));
    CHECK(server.clients() == 0);

    // A second simulator takes another port.
    UiServer second(uiFiles());
    CHECK(second.start(server.port(), err));
    CHECK(second.port() != server.port());
    second.stop();

    {
        Page page(server.port());
        CHECK(soon([&] { return server.clients() == 1; }));
        std::vector<UiServer::Message> got;
        const auto take = [&] {
            for (auto& m : server.take()) got.push_back(m);
            return !got.empty();
        };
        CHECK(soon(take));
        CHECK(!got.empty() && got[0].joined);
        got.clear();
        page.send(std::string(900 * 1024, 'x'));  // as big as a mark with its pictures
        CHECK(soon(take));
        CHECK(got.size() == 1 && got[0].text.size() == 900 * 1024);

        server.send("{\"t\":\"hello\"}");
        ws::Message m;
        CHECK(page.next(m) && m.op == ws::Opcode::Text && m.text() == "{\"t\":\"hello\"}");

        // One picture at a time: the next only after the page drew the last.
        const std::vector<uint8_t> rgba(480 * 480 * 4, 7);
        CHECK(server.pictureWanted());
        server.sendPicture(480, 480, true, rgba.data());
        CHECK(!server.pictureWanted());
        CHECK(page.next(m) && m.op == ws::Opcode::Binary && m.data.size() == 8 + rgba.size());
        if (m.data.size() > 8) CHECK(m.data[0] == 1 && m.data[1] == 1 && m.data[2] + 256 * m.data[3] == 480 && m.data[8] == 7);
        page.send("ok");
        CHECK(soon([&] { return server.pictureWanted(); }));
        CHECK(server.take().empty());  // "ok" is not a message for the toy
    }
    CHECK(soon([&] { return server.clients() == 0; }));

    // A program (smart-toy) may talk to the simulator without passing for its
    // page: no pictures for it, and when it leaves no window was closed.
    server.take();
    {
        Page tool(server.port(), "/ws?tool");
        tool.send("{\"t\":\"quit\"}");
        std::string got;
        CHECK(soon([&] {
            for (const auto& msg : server.take()) got += msg.text;
            return contains(got, "quit");
        }));
        CHECK(server.clients() == 0 && !server.pictureWanted());
        server.send("{\"t\":\"llm-used\"}");
        ws::Message m;
        CHECK(tool.next(m) && contains(m.text(), "llm-used"));
    }
    server.stop();
}

void testLog() {
    PageLog log;
    log.add("child", "hi", "", 0);
    log.add("toy", "hello", "script", 41);
    log.add("child", "a \"joke\"", "", 0);
    CHECK(log.saidNear(1) == 0);
    CHECK(log.saidNear(3) == 41);
    CHECK(log.find(2) && log.find(2)->saidId == 41);
    brain::json::Value v;
    CHECK(brain::json::parse(pageLineJson(log.lines().back()), v));
    CHECK(v.getString("who") == "child" && v.getString("text") == "a \"joke\"" && v["n"].num() == 3);
    for (size_t i = 0; i < PageLog::kMax; ++i) log.add("child", "x", "", 0);
    CHECK(log.lines().size() == PageLog::kMax);
    CHECK(!log.find(1));
}
}  // namespace

int main() {
    testFiles();
    testServer();
    testLog();
    if (failures) {
        std::fprintf(stderr, "sim_page_tests: %d failure(s)\n", failures);
        return 1;
    }
    std::printf("sim_page_tests: all passed\n");
    return 0;
}
