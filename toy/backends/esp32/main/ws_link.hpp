// The WebSocket to the laptop (front link v1 §1): one connection at a time,
// opened and closed by the app loop, which also does the backoff.
//
// Text frames are queued for the app loop. Binary frames (speaker audio) are
// handed to onBinary straight from the socket task, so audio does not wait
// behind a frame being drawn; it must only touch thread-safe state.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

namespace wslink {

enum class EventKind : uint8_t { Connected, Disconnected, Text };

struct Event {
    EventKind kind;
    std::string text;
};

void init(std::function<void(const uint8_t*, size_t)> onBinary);
bool open(const std::string& uri);
void close();
bool isOpen();  // a connection attempt or session exists
// Waits up to waitMs for the next event.
bool nextEvent(Event& out, uint32_t waitMs);
bool sendText(const std::string& text);
bool sendBinary(const uint8_t* data, size_t len);

}  // namespace wslink
