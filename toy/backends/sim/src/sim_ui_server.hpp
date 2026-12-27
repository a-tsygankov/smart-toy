#pragma once

// Serves the simulator's page (the shared interface of sim-ui/, ADR 0010)
// to a browser on this computer and talks to it over a WebSocket: text
// messages both ways, and the toy's picture to the page. Protocol:
// docs/protocols/sim-ui-v1.md. No SDL here, so it is unit-tested
// (tests/sim_page_tests.cpp).
//
// Only this computer can connect (loopback), and only a page this server gave
// out: another site open in the same browser is refused by its Origin, and a
// foreign name pointing at 127.0.0.1 by its Host.

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "toy/link/net.hpp"

namespace toy::sim {

struct UiFile {
    const char* path;  // "/sim-ui/ui.js"
    const char* type;  // "text/javascript; charset=utf-8"
    const unsigned char* data;
    size_t size;
};
// The page's files, built into the executable (tools/embed-ui.cmake).
const std::vector<UiFile>& uiFiles();

class UiServer {
public:
    struct Message {
        int client = 0;
        bool joined = false;  // a new page: text is empty, it needs everything
        std::string text;
    };

    explicit UiServer(std::vector<UiFile> files) : files_(std::move(files)) {}
    ~UiServer() { stop(); }
    UiServer(const UiServer&) = delete;
    UiServer& operator=(const UiServer&) = delete;

    // Listens on port, or on any free one when it is taken. 0: any.
    bool start(uint16_t port, std::string& error);
    void stop();
    std::string url() const;
    uint16_t port() const { return port_; }

    // Open pages. A program that joined at /ws?tool is not one: it gets the
    // messages, no pictures, and its leaving does not end the simulator.
    int clients() const;
    // What the pages sent since the last call, in order. Never blocks.
    std::vector<Message> take();
    // client 0: every page. Never blocks: a page that stops reading is dropped.
    void send(const std::string& text, int client = 0);
    // Whether a page has drawn the last picture and waits for the next one.
    bool pictureWanted() const;
    // rgba: width * height * 4 bytes.
    void sendPicture(int width, int height, bool round, const uint8_t* rgba);

private:
    struct Client;
    void acceptLoop();
    void serve(std::shared_ptr<Client> c);
    bool answer(link::SocketHandle s, const std::string& head);
    void writeLoop(Client& c);

    std::vector<UiFile> files_;
    link::SocketHandle listener_ = link::kNoSocket;
    uint16_t port_ = 0;
    std::atomic<bool> stop_{false};
    std::thread acceptor_;
    mutable std::mutex m_;
    std::vector<std::shared_ptr<Client>> all_;
    std::deque<Message> inbox_;
    int lastId_ = 0;
};

// Opens url as a window of its own (Edge or Chrome in app mode, with its data
// in profileDir), else in the default browser. Returns what it did, for the log.
std::string openPageWindow(const std::string& url, const std::string& profileDir, int width, int height);

}  // namespace toy::sim
