#include "core/Strings.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>

namespace caramel::strings {
namespace {

unsigned char lowerAscii(unsigned char c) {
    return static_cast<unsigned char>(std::tolower(static_cast<int>(c)));
}

}  // namespace

bool startsWith(std::string_view text, std::string_view prefix) noexcept {
    return text.size() >= prefix.size() && text.compare(0, prefix.size(), prefix) == 0;
}

bool endsWith(std::string_view text, std::string_view suffix) noexcept {
    return text.size() >= suffix.size() &&
           text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
}

bool iequals(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (lowerAscii(static_cast<unsigned char>(a[i])) !=
            lowerAscii(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

bool containsInsensitive(std::string_view haystack, std::string_view needle) noexcept {
    if (needle.empty()) {
        return true;
    }
    if (needle.size() > haystack.size()) {
        return false;
    }
    for (std::size_t i = 0; i + needle.size() <= haystack.size(); ++i) {
        bool equal = true;
        for (std::size_t j = 0; j < needle.size(); ++j) {
            if (lowerAscii(static_cast<unsigned char>(haystack[i + j])) !=
                lowerAscii(static_cast<unsigned char>(needle[j]))) {
                equal = false;
                break;
            }
        }
        if (equal) {
            return true;
        }
    }
    return false;
}

std::string_view trim(std::string_view text) noexcept {
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front())) != 0) {
        text.remove_prefix(1);
    }
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back())) != 0) {
        text.remove_suffix(1);
    }
    return text;
}

std::vector<std::string_view> split(std::string_view text, char separator) {
    std::vector<std::string_view> parts;
    std::size_t start = 0;
    while (start <= text.size()) {
        const std::size_t end = text.find(separator, start);
        const std::size_t stop = end == std::string_view::npos ? text.size() : end;
        parts.push_back(text.substr(start, stop - start));
        if (end == std::string_view::npos) {
            break;
        }
        start = end + 1;
    }
    return parts;
}

std::string toLower(std::string_view text) {
    std::string out(text);
    std::transform(out.begin(), out.end(), out.begin(),
                   [](char c) { return static_cast<char>(lowerAscii(static_cast<unsigned char>(c))); });
    return out;
}

std::string toUpper(std::string_view text) {
    std::string out(text);
    std::transform(out.begin(), out.end(), out.begin(), [](char c) {
        return static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    });
    return out;
}

std::string replaceAll(std::string text, std::string_view from, std::string_view to) {
    if (from.empty()) {
        return text;
    }
    std::size_t position = 0;
    while ((position = text.find(from, position)) != std::string::npos) {
        text.replace(position, from.size(), to);
        position += to.size();
    }
    return text;
}

std::string hex(std::uint64_t value) {
    std::array<char, 32> buffer{};
    std::snprintf(buffer.data(), buffer.size(), "0x%llx",
                  static_cast<unsigned long long>(value));
    return std::string(buffer.data());
}

std::string humanBytes(std::uint64_t bytes) {
    static constexpr std::array<const char*, 5> kUnits{"B", "KiB", "MiB", "GiB", "TiB"};
    double value = static_cast<double>(bytes);
    std::size_t unit = 0;
    while (value >= 1024.0 && unit + 1 < kUnits.size()) {
        value /= 1024.0;
        ++unit;
    }
    std::array<char, 32> buffer{};
    if (unit == 0) {
        std::snprintf(buffer.data(), buffer.size(), "%.0f %s", value, kUnits[unit]);
    } else {
        std::snprintf(buffer.data(), buffer.size(), "%.1f %s", value, kUnits[unit]);
    }
    return std::string(buffer.data());
}

std::string formatMs(float milliseconds) {
    char buffer[24]{};
    std::snprintf(buffer, sizeof(buffer), "%.2f ms", static_cast<double>(milliseconds));
    return buffer;
}

std::string oneLine(std::string_view text, std::size_t maxBytes) {
    std::string out;
    out.reserve(std::min(text.size(), maxBytes + 3));
    bool lastWasSpace = false;
    for (char c : text) {
        const bool isSpace = std::isspace(static_cast<unsigned char>(c)) != 0;
        if (isSpace) {
            if (!lastWasSpace && !out.empty()) {
                out.push_back(' ');
            }
        } else {
            out.push_back(c);
        }
        lastWasSpace = isSpace;
        if (out.size() >= maxBytes) {
            // Do not split a UTF-8 sequence: drop trailing continuation bytes.
            while (!out.empty() &&
                   (static_cast<unsigned char>(out.back()) & 0xC0U) == 0x80U) {
                out.pop_back();
            }
            out += "...";
            break;
        }
    }
    return out;
}

}  // namespace caramel::strings
