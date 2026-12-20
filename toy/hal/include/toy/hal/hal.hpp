// Hardware abstraction layer for the toy (ADR 0001).
//
// Rules for everything in this header:
//  - Standard C++17 only. No ESP-IDF, Linux, SDL or other platform headers.
//  - Calls are non-blocking or explicitly bounded, and report failure with
//    a return value instead of aborting.
//  - Backends (esp32, linux, sim) implement these interfaces; the toy core
//    only ever sees the interfaces and the capabilities they report.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace toy::hal {

// ---------------------------------------------------------------- Clock
class Clock {
public:
    virtual ~Clock() = default;
    // Monotonic milliseconds since an arbitrary start. Never goes backwards.
    virtual uint64_t nowMs() = 0;
};

// -------------------------------------------------------------- Storage
// Small named blobs (turn queue entries, counters, credentials).
// put() must be atomic: after a power cut the old or the new value survives.
class Storage {
public:
    virtual ~Storage() = default;
    virtual bool put(const std::string& key, const std::vector<uint8_t>& value) = 0;
    virtual bool get(const std::string& key, std::vector<uint8_t>& out) = 0;
    virtual bool remove(const std::string& key) = 0;
};

// ------------------------------------------------------------ Transport
// The P01 device protocol link to the brain (WebSocket, loopback or UART).
enum class LinkState : uint8_t { Disconnected, Connecting, Connected };

class Transport {
public:
    virtual ~Transport() = default;
    virtual LinkState state() = 0;
    virtual bool sendText(const std::string& text) = 0;
    virtual bool sendBinary(const uint8_t* data, size_t len) = 0;
    // Returns true and fills the message if one is waiting. Never blocks.
    virtual bool receive(std::string& text, std::vector<uint8_t>& binary, bool& isBinary) = 0;
};

// ---------------------------------------------------------- Microphone
struct AudioFormat {
    uint32_t sampleRate = 16000;  // PCM16 mono
    bool fullDuplex = false;      // false: capture must stop while speaking
};

class Mic {
public:
    virtual ~Mic() = default;
    virtual AudioFormat format() = 0;
    virtual bool start() = 0;
    virtual void stop() = 0;
    // Copies up to maxSamples captured samples. Returns how many were copied.
    virtual size_t read(int16_t* out, size_t maxSamples) = 0;
};

// ------------------------------------------------------------- Speaker
class Speaker {
public:
    virtual ~Speaker() = default;
    virtual AudioFormat format() = 0;
    virtual bool start() = 0;
    // Stops at once and drops anything queued (physical stop must be instant).
    virtual void stop() = 0;
    // Queues samples. Returns how many were accepted (may be fewer when full).
    virtual size_t write(const int16_t* samples, size_t count) = 0;
    // Samples queued but not yet heard.
    virtual size_t pending() = 0;
    virtual void setVolume(uint8_t percent) = 0;
};

// ---------------------------------------------------------------- Eyes
enum class DisplayShape : uint8_t { Rectangle, Round };

struct DisplayInfo {
    uint16_t width = 240;
    uint16_t height = 240;
    DisplayShape shape = DisplayShape::Round;
};

class Eyes {
public:
    virtual ~Eyes() = default;
    // May change at run time on the simulator; the core re-reads it per frame.
    virtual DisplayInfo info() = 0;
    // Full frame, width*height RGB565 pixels, row major.
    virtual bool present(const uint16_t* rgb565, size_t pixelCount) = 0;
    virtual void setBrightness(uint8_t percent) = 0;
};

// -------------------------------------------------------------- Inputs
enum class InputKind : uint8_t {
    SqueezeDown,
    SqueezeUp,
    StopPressed,    // physical stop: silence everything now
    MuteOn,         // physical mic mute switch
    MuteOff,
    ShutterClosed,  // physical camera shutter
    ShutterOpen,
    // Touch and motion gestures (a touch screen or IMU; the front link sends
    // them). Appended so the numbers above stay the same for the web page.
    Tap,        // a short touch; the toy giggles (character.hpp)
    LongPress,  // held without talking: the status page
    Shake,      // the toy gets dizzy
    PickedUp,   // the toy is startled
};

struct InputEvent {
    InputKind kind;
    uint64_t atMs;
};

class Inputs {
public:
    virtual ~Inputs() = default;
    // Returns true and fills ev while events are waiting. Never blocks.
    virtual bool poll(InputEvent& ev) = 0;
};

// --------------------------------------------------------------- Motor
// The ear servo.
class Motor {
public:
    virtual ~Motor() = default;
    virtual void setPosition(float degrees) = 0;  // 0..180
    virtual void disable() = 0;                   // release torque
};

// -------------------------------------------------------------- Camera
enum class CaptureResult : uint8_t { Ok, ShutterClosed, NotAvailable, Failed };

class Camera {
public:
    virtual ~Camera() = default;
    virtual CaptureResult captureJpeg(std::vector<uint8_t>& out) = 0;
};

// --------------------------------------------------------------- Power
struct PowerStatus {
    uint8_t batteryPercent = 100;
    bool charging = false;
    float temperatureC = 30.0f;
};

class Power {
public:
    virtual ~Power() = default;
    virtual PowerStatus status() = 0;
};

// --------------------------------------------------------------- Board
// Everything one board offers, handed to the core at start-up.
struct Board {
    Clock& clock;
    Storage& storage;
    Transport& transport;
    Mic& mic;
    Speaker& speaker;
    Eyes& eyes;
    Inputs& inputs;
    Motor& motor;
    Camera& camera;
    Power& power;
};

}  // namespace toy::hal
