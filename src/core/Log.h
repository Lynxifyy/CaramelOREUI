#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <sstream>
#include <string>
#include <string_view>

namespace caramel::log {

enum class Level : std::uint8_t { Trace = 0, Debug, Info, Warn, Error };

/// Installs the logger. Safe to call once per process; later calls are ignored.
/// When @p file is empty only the in-memory ring buffer and logcat are used.
void init(std::string_view appName, const std::filesystem::path& file = {});

/// Writes the same lines to an additional file; may be called more than once. Used to put the log somewhere the
/// player can reach without root (`Android/data/<package>/files`), because the
/// mod's own data directory lives under `/data/data` and needs a file manager
/// with root to read.
void mirrorTo(const std::filesystem::path& file);

void setMinLevel(Level level);
Level minLevel();

void write(Level level, std::string_view tag, std::string_view message);

/// The most recent @p maxLines formatted lines, oldest first. Backs the
/// in-game diagnostics screen, so it must never allocate unboundedly.
std::string recent(std::size_t maxLines = 200);

inline void trace(std::string_view tag, std::string_view msg) { write(Level::Trace, tag, msg); }
inline void debug(std::string_view tag, std::string_view msg) { write(Level::Debug, tag, msg); }
inline void info(std::string_view tag, std::string_view msg) { write(Level::Info, tag, msg); }
inline void warn(std::string_view tag, std::string_view msg) { write(Level::Warn, tag, msg); }
inline void error(std::string_view tag, std::string_view msg) { write(Level::Error, tag, msg); }

namespace detail {
inline void append(std::ostringstream&) {}
template <typename T, typename... Rest>
void append(std::ostringstream& out, T&& value, Rest&&... rest) {
    out << std::forward<T>(value);
    append(out, std::forward<Rest>(rest)...);
}
}  // namespace detail

/// Streams every argument into one message. Used instead of printf so a
/// mismatched format string cannot corrupt a log line at runtime.
template <typename... Args>
std::string format(Args&&... args) {
    std::ostringstream out;
    detail::append(out, std::forward<Args>(args)...);
    return out.str();
}

template <typename... Args>
void infof(std::string_view tag, Args&&... args) {
    write(Level::Info, tag, format(std::forward<Args>(args)...));
}
template <typename... Args>
void warnf(std::string_view tag, Args&&... args) {
    write(Level::Warn, tag, format(std::forward<Args>(args)...));
}
template <typename... Args>
void errorf(std::string_view tag, Args&&... args) {
    write(Level::Error, tag, format(std::forward<Args>(args)...));
}
template <typename... Args>
void debugf(std::string_view tag, Args&&... args) {
    write(Level::Debug, tag, format(std::forward<Args>(args)...));
}

}  // namespace caramel::log
