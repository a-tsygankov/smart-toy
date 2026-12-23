// The desktop simulator's performance log (docs/protocols/perf-log-v1.md):
// what the toy costs this computer, how long each part of a turn takes and
// every request to a language model. JSON lines, one file a day (UTC), so
// that months can be compared; nothing anybody said is in them.
#pragma once

#include <chrono>
#include <cstdint>
#include <mutex>
#include <string>

#include "toy/bridge/perf_rows.hpp"

namespace toy::sim {

// Totals since the process (or the computer) started. Below zero: this system does not tell.
struct ComputerUse {
    double processMs = -1;                 // processor time of this process, all cores together
    double memoryMb = -1, peakMb = -1;     // of this process
    double busyMs = -1, wholeMs = -1;      // all cores of the computer: at work, and altogether
};
ComputerUse computerUse();

class PerfLog {
public:
    static constexpr int kSampleMs = 30000, kFirstSampleMs = 5000, kKeepDays = 90;

    PerfLog(std::string dir, const std::string& build);
    const std::string& run() const { return run_; }

    // The toy is up; ms since the program started.
    void ready(int64_t ms);
    void call(const brain::LlmCall& c) { write(bridge::perfCall(run_, c)); }
    void turn(const bridge::TurnTrace& t) { write(bridge::perfTurn(run_, t)); }
    // From the main loop, every time round: samples when it is time, and
    // notices when the loop was held up.
    void tick();
    // One was drawn. A window nobody looks at asks for none: such time does not count.
    void picture();
    // The load since the last sample, now.
    void sample();

    // The rows of the last days, oldest first, separated by commas; when they are
    // more than maxBytes, the oldest files are left out.
    std::string rows(int days, size_t maxBytes = 8u << 20) const;

private:
    using Clock = std::chrono::steady_clock;
    void write(const std::string& row);

    std::string dir_, build_, run_;
    mutable std::mutex m_;  // the files: requests end on other threads
    bool failed_ = false;
    Clock::time_point sampledAt_, tickAt_, pictureAt_{};
    ComputerUse before_;
    int waitMs_ = kFirstSampleMs;
    int64_t longestGapMs_ = 0;
    int pictures_ = 0;
    double drawingMs_ = 0;  // between pictures that followed one another
};

}  // namespace toy::sim
