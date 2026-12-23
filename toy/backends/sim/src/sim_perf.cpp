#include "sim_perf.hpp"

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <thread>
#include <vector>

#include "toy/brain/json.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#else
#include <sys/resource.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach/mach.h>
#endif
#endif

namespace toy::sim {

namespace fs = std::filesystem;

namespace {
constexpr double kMb = 1024.0 * 1024.0;
#if defined(_WIN32)
constexpr const char* kSystem = "Windows";
#elif defined(__APPLE__)
constexpr const char* kSystem = "macOS";
#else
constexpr const char* kSystem = "Linux";
#endif

// ",\"name\":1.2", or nothing when it is not known.
std::string field(const char* name, double v) {
    if (v < 0) return "";
    char text[64];
    std::snprintf(text, sizeof text, ",\"%s\":%.1f", name, v);
    return text;
}

// The UTC day so many days ago, "2026-12-23".
std::string dayAgo(int days) {
    const std::time_t t = std::time(nullptr) - static_cast<std::time_t>(days) * 86400;
    std::tm tm{};
#if defined(_WIN32)
    gmtime_s(&tm, &t);
#else
    gmtime_r(&t, &tm);
#endif
    char buf[24];
    std::strftime(buf, sizeof buf, "%Y-%m-%d", &tm);
    return buf;
}

// The log's own files, newest first.
std::vector<fs::path> files(const std::string& dir) {
    std::vector<fs::path> out;
    std::error_code ec;
    for (fs::directory_iterator it(fs::u8path(dir), ec), end; !ec && it != end; it.increment(ec))
        if (it->path().extension() == ".jsonl" && it->path().stem().u8string().size() == 10) out.push_back(it->path());
    std::sort(out.rbegin(), out.rend());
    return out;
}
}  // namespace

ComputerUse computerUse() {
    ComputerUse u;
#ifdef _WIN32
    const auto ms = [](const FILETIME& f) {
        return static_cast<double>(static_cast<uint64_t>(f.dwHighDateTime) << 32 | f.dwLowDateTime) / 10000.0;
    };
    FILETIME made, ended, kernel, user, idle;
    if (GetProcessTimes(GetCurrentProcess(), &made, &ended, &kernel, &user)) u.processMs = ms(kernel) + ms(user);
    PROCESS_MEMORY_COUNTERS m{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), &m, sizeof m)) {
        u.memoryMb = static_cast<double>(m.WorkingSetSize) / kMb;
        u.peakMb = static_cast<double>(m.PeakWorkingSetSize) / kMb;
    }
    if (GetSystemTimes(&idle, &kernel, &user)) {  // the kernel's time includes the idle time
        u.wholeMs = ms(kernel) + ms(user);
        u.busyMs = u.wholeMs - ms(idle);
    }
#else
    rusage r{};
    if (getrusage(RUSAGE_SELF, &r) == 0) {
        const auto ms = [](const timeval& t) { return static_cast<double>(t.tv_sec) * 1000.0 + static_cast<double>(t.tv_usec) / 1000.0; };
        u.processMs = ms(r.ru_utime) + ms(r.ru_stime);
#ifdef __APPLE__
        u.peakMb = static_cast<double>(r.ru_maxrss) / kMb;
#else
        u.peakMb = static_cast<double>(r.ru_maxrss) / 1024.0;
#endif
    }
    const double tick = 1000.0 / static_cast<double>(sysconf(_SC_CLK_TCK));
#ifdef __APPLE__
    mach_task_basic_info task{};
    mach_msg_type_number_t n = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, reinterpret_cast<task_info_t>(&task), &n) == KERN_SUCCESS)
        u.memoryMb = static_cast<double>(task.resident_size) / kMb;
    host_cpu_load_info load{};
    n = HOST_CPU_LOAD_INFO_COUNT;
    if (host_statistics(mach_host_self(), HOST_CPU_LOAD_INFO, reinterpret_cast<host_info_t>(&load), &n) == KERN_SUCCESS) {
        u.busyMs = (static_cast<double>(load.cpu_ticks[CPU_STATE_USER]) + load.cpu_ticks[CPU_STATE_SYSTEM] + load.cpu_ticks[CPU_STATE_NICE]) * tick;
        u.wholeMs = u.busyMs + static_cast<double>(load.cpu_ticks[CPU_STATE_IDLE]) * tick;
    }
#else
    std::ifstream memory("/proc/self/statm");
    double pages = 0, resident = 0;
    if (memory >> pages >> resident) u.memoryMb = resident * static_cast<double>(sysconf(_SC_PAGESIZE)) / kMb;
    std::ifstream stat("/proc/stat");
    std::string cpu;
    double user = 0, nice = 0, system = 0, idle = 0, waiting = 0, irq = 0, soft = 0, stolen = 0;
    if (stat >> cpu >> user >> nice >> system >> idle >> waiting >> irq >> soft >> stolen) {
        u.busyMs = (user + nice + system + irq + soft + stolen) * tick;
        u.wholeMs = u.busyMs + (idle + waiting) * tick;
    }
#endif
#endif
    u.peakMb = std::max(u.peakMb, u.memoryMb);  // Linux counts the two in different ways
    return u;
}

PerfLog::PerfLog(std::string dir, const std::string& build)
    : dir_(std::move(dir)), build_(build), sampledAt_(Clock::now()), tickAt_(sampledAt_), before_(computerUse()) {
    // "desktop-20261223T054856123": the time tells runs apart, and where they were.
    run_ = "desktop-";
    for (char c : brain::isoUtcNow())
        if ((c >= '0' && c <= '9') || c == 'T') run_ += c;
    std::error_code ec;
    fs::create_directories(fs::u8path(dir_), ec);
    const std::string oldest = dayAgo(kKeepDays);
    for (const auto& f : files(dir_))
        if (f.stem().u8string() < oldest) fs::remove(f, ec);
}

void PerfLog::ready(int64_t ms) {
    write("{\"t\":\"run\",\"at\":\"" + brain::isoUtcNow() + "\",\"run\":\"" + run_ + "\",\"build\":" + brain::json::quote(build_) +
          ",\"system\":\"" + kSystem + "\",\"cores\":" + std::to_string(std::max(1u, std::thread::hardware_concurrency())) +
          ",\"readyMs\":" + std::to_string(ms) + field("memory", computerUse().memoryMb) + "}");
    // Loading is not the toy's everyday load.
    before_ = computerUse();
    sampledAt_ = tickAt_ = Clock::now();
}

void PerfLog::tick() {
    const auto now = Clock::now();
    longestGapMs_ = std::max<int64_t>(longestGapMs_, std::chrono::duration_cast<std::chrono::milliseconds>(now - tickAt_).count());
    tickAt_ = now;
    if (now - sampledAt_ < std::chrono::milliseconds(waitMs_)) return;
    waitMs_ = kSampleMs;
    sample();
}

void PerfLog::picture() {
    const auto now = Clock::now();
    const double ms = std::chrono::duration<double, std::milli>(now - pictureAt_).count();
    pictureAt_ = now;
    if (ms > 1000) return;
    ++pictures_;
    drawingMs_ += ms;
}

void PerfLog::sample() {
    const auto now = Clock::now();
    const double ms = std::chrono::duration<double, std::milli>(now - sampledAt_).count();
    if (ms < 500) return;  // too short to say anything
    const ComputerUse u = computerUse();
    std::string row = "{\"t\":\"use\",\"at\":\"" + brain::isoUtcNow() + "\",\"run\":\"" + run_ + "\"" + field("seconds", ms / 1000);
    if (u.processMs >= 0 && before_.processMs >= 0) row += field("cpu", (u.processMs - before_.processMs) / ms * 100);
    if (u.wholeMs > before_.wholeMs && before_.wholeMs >= 0)
        row += field("computer", (u.busyMs - before_.busyMs) / (u.wholeMs - before_.wholeMs) * 100);
    row += field("memory", u.memoryMb) + field("peak", u.peakMb) + ",\"gap\":" + std::to_string(longestGapMs_);
    if (drawingMs_ > 1000) row += field("pictures", pictures_ * 1000.0 / drawingMs_);
    write(row + "}");
    before_ = u;
    sampledAt_ = now;
    longestGapMs_ = 0;
    pictures_ = 0;
    drawingMs_ = 0;
}

void PerfLog::write(const std::string& row) {
    std::lock_guard<std::mutex> lock(m_);
    std::ofstream f(fs::u8path(dir_) / (dayAgo(0) + ".jsonl"), std::ios::binary | std::ios::app);
    f << row << '\n';
    if (!f.flush() && !failed_) {
        failed_ = true;  // said once: the toy works without it
        std::fprintf(stderr, "toy-sim: cannot write the performance log in %s\n", dir_.c_str());
    }
}

std::string PerfLog::rows(int days, size_t maxBytes) const {
    std::lock_guard<std::mutex> lock(m_);
    const std::string oldest = dayAgo(days);  // the period starts within this day
    std::string out;
    for (const auto& path : files(dir_)) {
        if (path.stem().u8string() < oldest) break;
        std::ifstream f(path, std::ios::binary);
        std::string day;
        for (std::string line; std::getline(f, line);) {
            // A line cut short by a crash is left out.
            brain::json::Value v;
            if (line.empty() || !brain::json::parse(line, v) || !v.isObject()) continue;
            day += (day.empty() ? "" : ",") + line;
        }
        if (day.empty()) continue;
        if (!out.empty() && out.size() + day.size() > maxBytes) break;
        out = out.empty() ? day : day + "," + out;
    }
    return out;
}

}  // namespace toy::sim
