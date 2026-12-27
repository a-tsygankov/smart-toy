#include "sim_ui_server.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <filesystem>

#include "toy/link/websocket.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#else
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace toy::sim {

namespace ws = link::ws;

namespace {
constexpr size_t kMaxMessage = 4u << 20;   // a mark with three pictures
constexpr size_t kMaxWaiting = 4000;       // text messages a page may lag behind
constexpr const char* kPictureTaken = "ok";  // the page's answer to a picture

bool sendText(link::SocketHandle s, const std::string& t) {
    return link::sendAll(s, reinterpret_cast<const uint8_t*>(t.data()), t.size());
}

// "127.0.0.1:8770" or "localhost:8770"
bool ownHost(const std::string& host, uint16_t port) {
    const std::string p = ":" + std::to_string(port);
    return host == "127.0.0.1" + p || host == "localhost" + p;
}
}  // namespace

struct UiServer::Client {
    int id = 0;
    link::SocketHandle socket = link::kNoSocket;
    std::thread reader, writer;
    std::atomic<bool> page{false};  // a WebSocket now
    std::atomic<bool> tool{false};  // a program, not a page (/ws?tool)
    std::atomic<bool> gone{false};
    std::atomic<bool> finished{false};
    std::mutex m;
    std::condition_variable cv;
    std::deque<std::vector<uint8_t>> out;  // whole frames
    bool pictureOut = false;               // sent, not drawn yet
};

bool UiServer::start(uint16_t port, std::string& error) {
    listener_ = link::tcpListen(port, true, port_, error);
    if (listener_ == link::kNoSocket && port) listener_ = link::tcpListen(0, true, port_, error);
    if (listener_ == link::kNoSocket) return false;
    stop_ = false;
    acceptor_ = std::thread([this] { acceptLoop(); });
    return true;
}

void UiServer::stop() {
    if (listener_ == link::kNoSocket) return;
    stop_ = true;
    acceptor_.join();
    link::closeSocket(listener_);
    listener_ = link::kNoSocket;
    std::vector<std::shared_ptr<Client>> all;
    {
        std::lock_guard<std::mutex> lk(m_);
        all.swap(all_);
    }
    for (auto& c : all) {
        c->gone = true;
        c->cv.notify_all();
        if (c->reader.joinable()) c->reader.join();
    }
}

std::string UiServer::url() const { return "http://127.0.0.1:" + std::to_string(port_) + "/"; }

int UiServer::clients() const {
    std::lock_guard<std::mutex> lk(m_);
    return static_cast<int>(std::count_if(all_.begin(), all_.end(), [](const auto& c) { return c->page && !c->tool && !c->gone; }));
}

std::vector<UiServer::Message> UiServer::take() {
    std::lock_guard<std::mutex> lk(m_);
    std::vector<Message> v(std::make_move_iterator(inbox_.begin()), std::make_move_iterator(inbox_.end()));
    inbox_.clear();
    return v;
}

void UiServer::send(const std::string& text, int client) {
    const auto frame = ws::encodeFrame(ws::Opcode::Text, reinterpret_cast<const uint8_t*>(text.data()), text.size(), false);
    std::lock_guard<std::mutex> lk(m_);
    for (auto& c : all_) {
        if (!c->page || c->gone || (client && c->id != client)) continue;
        std::lock_guard<std::mutex> ck(c->m);
        if (c->out.size() > kMaxWaiting) c->gone = true;
        else c->out.push_back(frame);
        c->cv.notify_all();
    }
}

bool UiServer::pictureWanted() const {
    std::lock_guard<std::mutex> lk(m_);
    for (const auto& c : all_) {
        if (!c->page || c->gone) continue;
        std::lock_guard<std::mutex> ck(c->m);
        if (!c->pictureOut) return true;
    }
    return false;
}

void UiServer::sendPicture(int width, int height, bool round, const uint8_t* rgba) {
    // kind (1), round, width and height (little-endian), then the pixels.
    const size_t pixels = static_cast<size_t>(width) * static_cast<size_t>(height) * 4, body = 8 + pixels;
    std::vector<uint8_t> f;
    f.reserve(body + 10);
    // Written out here: encodeFrame goes byte by byte, too slow for pictures.
    f.push_back(0x82);
    f.push_back(127);
    for (int i = 7; i >= 0; --i) f.push_back(static_cast<uint8_t>(static_cast<uint64_t>(body) >> (i * 8)));
    for (int v : {1, round ? 1 : 0, width & 255, width >> 8, height & 255, height >> 8, 0, 0}) f.push_back(static_cast<uint8_t>(v));
    f.insert(f.end(), rgba, rgba + pixels);
    std::lock_guard<std::mutex> lk(m_);
    for (auto& c : all_) {
        if (!c->page || c->gone) continue;
        std::lock_guard<std::mutex> ck(c->m);
        if (c->pictureOut) continue;
        c->pictureOut = true;
        c->out.push_back(f);
        c->cv.notify_all();
    }
}

void UiServer::acceptLoop() {
    std::vector<bool> ready;
    while (!stop_) {
        {
            // Join the connections that ended.
            std::vector<std::shared_ptr<Client>> done;
            {
                std::lock_guard<std::mutex> lk(m_);
                const auto it = std::stable_partition(all_.begin(), all_.end(), [](const auto& c) { return !c->finished; });
                done.assign(it, all_.end());
                all_.erase(it, all_.end());
            }
            for (auto& c : done) c->reader.join();
        }
        if (!link::waitReadable({listener_}, 200, ready)) continue;
        std::string peer;
        const link::SocketHandle s = link::tcpAccept(listener_, peer);
        if (s == link::kNoSocket) continue;
        auto c = std::make_shared<Client>();
        c->socket = s;
        std::lock_guard<std::mutex> lk(m_);
        c->id = ++lastId_;
        all_.push_back(c);
        c->reader = std::thread([this, c] { serve(c); });
    }
}

void UiServer::serve(std::shared_ptr<Client> c) {
    std::string head, error;
    std::vector<uint8_t> rest;
    if (ws::readHead(c->socket, 3000, head, rest, error) && answer(c->socket, head)) {
        ws::Reader reader(kMaxMessage);
        reader.feed(rest.data(), rest.size());
        if (head.compare(0, 13, "GET /ws?tool ") == 0) c->tool = c->pictureOut = true;
        c->page = true;  // before the news of it: the answer must find a page
        {
            std::lock_guard<std::mutex> lk(m_);
            inbox_.push_back({c->id, true, ""});
        }
        c->writer = std::thread([this, c] { writeLoop(*c); });
        std::vector<bool> ready;
        std::vector<uint8_t> buf(64 * 1024);
        while (!stop_ && !c->gone) {
            ws::Message m;
            while (!c->gone && reader.next(m)) {
                if (m.op == ws::Opcode::Close) {
                    c->gone = true;
                } else if (m.op == ws::Opcode::Ping) {
                    std::lock_guard<std::mutex> ck(c->m);
                    c->out.push_back(ws::encodeFrame(ws::Opcode::Pong, m.data.data(), m.data.size(), false));
                    c->cv.notify_all();
                } else if (m.op == ws::Opcode::Text) {
                    if (m.text() == kPictureTaken) {
                        std::lock_guard<std::mutex> ck(c->m);
                        c->pictureOut = false;
                    } else {
                        std::lock_guard<std::mutex> lk(m_);
                        inbox_.push_back({c->id, false, m.text()});
                    }
                }
            }
            if (reader.error()) break;
            if (c->gone || !link::waitReadable({c->socket}, 200, ready)) continue;
            const long n = link::recvSome(c->socket, buf.data(), buf.size());
            if (n <= 0) break;
            reader.feed(buf.data(), static_cast<size_t>(n));
        }
        c->gone = true;
        c->cv.notify_all();
        link::shutdownSocket(c->socket);  // frees a writer stuck on a page that stopped reading
        c->writer.join();
    }
    link::closeSocket(c->socket);
    c->gone = true;
    c->finished = true;
}

void UiServer::writeLoop(Client& c) {
    while (!c.gone) {
        std::vector<uint8_t> f;
        {
            std::unique_lock<std::mutex> lk(c.m);
            c.cv.wait_for(lk, std::chrono::milliseconds(200), [&] { return c.gone || !c.out.empty(); });
            if (c.out.empty()) continue;
            f = std::move(c.out.front());
            c.out.pop_front();
        }
        if (!link::sendAll(c.socket, f.data(), f.size())) c.gone = true;
    }
}

// A file, or the start of a WebSocket (then true).
bool UiServer::answer(link::SocketHandle s, const std::string& head) {
    const auto refuse = [s](const char* status) {
        sendText(s, std::string("HTTP/1.1 ") + status + "\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
        return false;
    };
    const std::string host = ws::header(head, "Host");
    if (!ownHost(host, port_)) return refuse("403 Forbidden");
    const size_t a = head.find(' '), b = head.find(' ', a + 1);
    if (a == std::string::npos || b == std::string::npos) return refuse("400 Bad Request");
    std::string path = head.substr(a + 1, b - a - 1);
    path.resize(std::min(path.find('?'), path.size()));
    if (path == "/ws") {
        if (!ws::isUpgrade(head)) return refuse("400 Bad Request");
        if (ws::header(head, "Origin") != "http://" + host) return refuse("403 Forbidden");
        return ws::acceptUpgrade(s, head);
    }
    if (head.compare(0, a, "GET") != 0) return refuse("405 Method Not Allowed");
    if (path == "/") path = "/index.html";
    for (const auto& f : files_) {
        if (path != f.path) continue;
        if (sendText(s, std::string("HTTP/1.1 200 OK\r\nContent-Type: ") + f.type + "\r\nContent-Length: " + std::to_string(f.size) +
                            "\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\n"
                            "Connection: close\r\n\r\n"))
            link::sendAll(s, f.data, f.size);
        return false;
    }
    return refuse("404 Not Found");
}

// ------------------------------------------------------------------ the window
namespace {
#ifdef _WIN32
std::wstring wide(const std::string& s) {
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    std::wstring w(n > 0 ? static_cast<size_t>(n) : 1, L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, w.data(), n);
    w.resize(std::wcslen(w.c_str()));
    return w;
}

std::wstring environment(const wchar_t* name) {
    wchar_t buf[1024];
    const DWORD n = GetEnvironmentVariableW(name, buf, 1024);
    return n && n < 1024 ? std::wstring(buf, n) : L"";
}
#else
// Starts a program on its own, its chatter thrown away. False when there is no such program.
bool launch(const std::vector<std::string>& args) {
    int report[2];
    if (pipe(report) != 0) return false;
    fcntl(report[1], F_SETFD, FD_CLOEXEC);  // closed by a successful exec
    const pid_t child = fork();
    if (child < 0) {
        close(report[0]);
        close(report[1]);
        return false;
    }
    if (child == 0) {
        if (fork() != 0) _exit(0);  // the grandchild has no parent to wait for it
        setsid();
        const int null = open("/dev/null", O_RDWR);
        for (int fd = 0; fd < 3 && null >= 0; ++fd) dup2(null, fd);
        for (int fd = 3; fd < 1024; ++fd)  // the browser must not keep the simulator's ports
            if (fd != report[1]) close(fd);
        std::vector<char*> argv;
        for (const auto& a : args) argv.push_back(const_cast<char*>(a.c_str()));
        argv.push_back(nullptr);
        execvp(argv[0], argv.data());
        const char failed = 1;
        const auto told = write(report[1], &failed, 1);
        _exit(told == 1 ? 127 : 126);
    }
    close(report[1]);
    int status = 0;
    waitpid(child, &status, 0);
    char failed = 0;
    const bool ok = read(report[0], &failed, 1) == 0;
    close(report[0]);
    return ok;
}
#endif
}  // namespace

std::string openPageWindow(const std::string& url, const std::string& profileDir, int width, int height) {
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::u8path(profileDir), ec);
    const std::string profile = std::filesystem::absolute(std::filesystem::u8path(profileDir), ec).u8string();
    const std::string size = std::to_string(width) + "," + std::to_string(height);
#ifdef _WIN32
    const std::wstring roots[] = {environment(L"ProgramFiles(x86)"), environment(L"ProgramFiles"), environment(L"LOCALAPPDATA")};
    const struct { const wchar_t* path; const char* name; } browsers[] = {{L"\\Microsoft\\Edge\\Application\\msedge.exe", "Edge"},
                                                                         {L"\\Google\\Chrome\\Application\\chrome.exe", "Chrome"}};
    for (const auto& b : browsers)
        for (const auto& root : roots) {
            const std::wstring exe = root + b.path;
            if (root.empty() || GetFileAttributesW(exe.c_str()) == INVALID_FILE_ATTRIBUTES) continue;
            std::wstring line = L"\"" + exe + L"\" --app=" + wide(url) + L" --window-size=" + wide(size) + L" \"--user-data-dir=" +
                                wide(profile) + L"\" --no-first-run --no-default-browser-check";
            STARTUPINFOW si{};
            si.cb = sizeof si;
            PROCESS_INFORMATION pi{};
            if (!CreateProcessW(exe.c_str(), line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) continue;
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
            return std::string("opened as a window of ") + b.name;
        }
    if (reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", wide(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL)) > 32)
        return "opened in the default browser";
#else
    const std::vector<std::string> options = {"--app=" + url, "--window-size=" + size, "--user-data-dir=" + profile, "--no-first-run",
                                              "--no-default-browser-check"};
    const auto with = [&options](std::vector<std::string> v) {
        v.insert(v.end(), options.begin(), options.end());
        return v;
    };
#ifdef __APPLE__
    for (const char* app : {"Google Chrome", "Microsoft Edge", "Chromium"})
        if (std::filesystem::exists(std::string("/Applications/") + app + ".app") && launch(with({"open", "-na", app, "--args"})))
            return std::string("opened as a window of ") + app;
    if (launch({"open", url})) return "opened in the default browser";
#else
    for (const char* app : {"google-chrome", "microsoft-edge", "chromium", "chromium-browser"})
        if (launch(with({app}))) return std::string("opened as a window of ") + app;
    if (launch({"xdg-open", url})) return "opened in the default browser";
#endif
#endif
    return "no browser found: open the address yourself";
}

}  // namespace toy::sim
