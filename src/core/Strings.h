#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace caramel::strings {

bool startsWith(std::string_view text, std::string_view prefix) noexcept;
bool endsWith(std::string_view text, std::string_view suffix) noexcept;
bool iequals(std::string_view a, std::string_view b) noexcept;
bool containsInsensitive(std::string_view haystack, std::string_view needle) noexcept;
std::string_view trim(std::string_view text) noexcept;
std::vector<std::string_view> split(std::string_view text, char separator);
std::string toLower(std::string_view text);
std::string toUpper(std::string_view text);
std::string replaceAll(std::string text, std::string_view from, std::string_view to);
std::string hex(std::uint64_t value);
std::string humanBytes(std::uint64_t bytes);
std::string formatMs(float milliseconds);
/// Collapses runs of whitespace and truncates on a UTF-8 boundary.
std::string oneLine(std::string_view text, std::size_t maxBytes = 120);

}  // namespace caramel::strings
