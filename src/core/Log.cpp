#include "core/Log.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <deque>
#include <mutex>
#include <vector>
#include <utility>

#if defined(__ANDROID__)
#include <android/log.h>
#endif

namespace caramel::log {
namespace {

constexpr std::size_t kRingLines = 512;
constexpr std::size_t kMaxLineBytes = 512;

std::mutex& ringMutex() {
    static std::mutex mutex;
    return mutex;
}

std::deque<std::string>& ring() {
    static std::deque<std::string> lines;
    return lines;
}

Level& configuredLevel() {
    static Level level = Level::Info;
    return level;
}

std::FILE*& logFile() {
    static std::FILE* file = nullptr;
    return file;
}

std::vector<std::FILE*>& mirrorFiles() {
    static std::vector<std::FILE*> files;
    return files;
}

char levelChar(Level level) {
    switch (level) {
        case Level::Trace: return 'T';
        case Level::Debug: return 'D';
        case Level::Info: return 'I';
        case Level::Warn: return 'W';
        case Level::Error: return 'E';
    }
    return '?';
}

#if defined(__ANDROID__)
int androidPriority(Level level) {
    switch (level) {
        case Level::Trace: return ANDROID_LOG_VERBOSE;
        case Level::Debug: return ANDROID_LOG_DEBUG;
        case Level::Info: return ANDROID_LOG_INFO;
        case Level::Warn: return ANDROID_LOG_WARN;
        case Level::Error: return ANDROID_LOG_ERROR;
    }
    return ANDROID_LOG_INFO;
}
#endif

std::string timestamp() {
    using clock = std::chrono::system_clock;
    const auto now = clock::now();
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                        now.time_since_epoch()) %
                    1000;
    const std::time_t seconds = clock::to_time_t(now);
    std::tm tm{};
#if defined(_WIN32)
    gmtime_s(&tm, &seconds);
#else
    gmtime_r(&seconds, &tm);
#endif
    std::array<char, 32> buffer{};
    const std::size_t written = std::strftime(buffer.data(), buffer.size(), "%H:%M:%S", &tm);
    std::snprintf(buffer.data() + written, buffer.size() - written, ".%03d",
                  static_cast<int>(ms.count()));
    return std::string(buffer.data());
}

}  // namespace

void init(std::string_view appName, const std::filesystem::path& file) {
    setMinLevel(Level::Info);
    if (file.empty()) {
        return;
    }
    std::error_code ec;
    if (auto parent = file.parent_path(); !parent.empty()) {
        std::filesystem::create_directories(parent, ec);
    }
    logFile() = std::fopen(file.string().c_str(), "ab");
    if (logFile() == nullptr) {
        warn("log", std::string("cannot open log file: ") + file.string());
        return;
    }
    info("log", std::string("logging to ") + file.string() + " (" + std::string(appName) + ")");
}

void mirrorTo(const std::filesystem::path& file) {
    if (file.empty()) {
        return;
    }
    std::error_code ec;
    const auto parent = file.parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent, ec);
    }
    std::FILE* opened = std::fopen(file.string().c_str(), "ab");
    if (opened == nullptr) {
        warn("log", std::string("cannot mirror the log to ") + file.string());
        return;
    }
    std::lock_guard<std::mutex> lock(ringMutex());
    mirrorFiles().push_back(opened);
    info("log", std::string("mirroring to ") + file.string());
}

void setMinLevel(Level level) { configuredLevel() = level; }
Level minLevel() { return configuredLevel(); }

void write(Level level, std::string_view tag, std::string_view message) {
    if (level < configuredLevel()) {
        return;
    }
    std::string line;
    line.reserve(tag.size() + message.size() + 24);
    line += timestamp();
    line += ' ';
    line += levelChar(level);
    line += ' ';
    line += tag;
    line += ": ";
    line += message;
    if (line.size() > kMaxLineBytes) {
        line.resize(kMaxLineBytes);
        line += "...";
    }

#if defined(__ANDROID__)
    __android_log_print(androidPriority(level), "CaramelOREUI", "%s", line.c_str());
#else
    std::fprintf(stderr, "[CaramelOREUI] %s\n", line.c_str());
#endif

    std::lock_guard<std::mutex> lock(ringMutex());
    std::vector<std::FILE*> sinks{logFile()};
    for (auto* file : mirrorFiles()) {
        sinks.push_back(file);
    }
    for (auto* file : sinks) {
        if (file == nullptr) {
            continue;
        }
        std::fputs(line.c_str(), file);
        std::fputc('\n', file);
        std::fflush(file);
    }
    auto& lines = ring();
    lines.emplace_back(std::move(line));
    while (lines.size() > kRingLines) {
        lines.pop_front();
    }
}

std::string recent(std::size_t maxLines) {
    std::lock_guard<std::mutex> lock(ringMutex());
    const auto& lines = ring();
    const std::size_t begin = lines.size() > maxLines ? lines.size() - maxLines : 0;
    std::string out;
    for (std::size_t i = begin; i < lines.size(); ++i) {
        out += lines[i];
        out += '\n';
    }
    return out;
}

}  // namespace caramel::log
