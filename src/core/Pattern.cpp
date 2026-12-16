#include "core/Pattern.h"

#include <cstring>

namespace caramel::pattern {
namespace {

int hexValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool isWildcard(char c) { return c == '?' || c == '.' || c == '*'; }

const std::uint8_t* findBytes(const std::uint8_t* haystack, std::size_t haystackSize,
                              const std::uint8_t* needle, std::size_t needleSize) {
    if (needleSize == 0 || haystackSize < needleSize) {
        return nullptr;
    }
    const std::uint8_t first = needle[0];
    const std::size_t last = haystackSize - needleSize;
    for (std::size_t i = 0; i <= last; ++i) {
        if (haystack[i] != first) {
            continue;
        }
        if (std::memcmp(haystack + i, needle, needleSize) == 0) {
            return haystack + i;
        }
    }
    return nullptr;
}

}  // namespace

std::optional<Signature> Signature::parse(std::string_view text) {
    Signature signature;
    signature.text_.assign(text.begin(), text.end());

    std::size_t index = 0;
    while (index < text.size()) {
        while (index < text.size() && (text[index] == ' ' || text[index] == '\t' ||
                                       text[index] == '\n' || text[index] == '\r')) {
            ++index;
        }
        if (index >= text.size()) {
            break;
        }
        const std::size_t start = index;
        while (index < text.size() && text[index] != ' ' && text[index] != '\t' &&
               text[index] != '\n' && text[index] != '\r') {
            ++index;
        }
        std::string_view token = text.substr(start, index - start);
        if (token.size() > 2 && token[0] == '0' && (token[1] == 'x' || token[1] == 'X')) {
            token.remove_prefix(2);
        }
        // A lone `?` is a whole wildcard byte; a lone hex digit is ambiguous and
        // is rejected rather than guessed.
        if (token.size() == 1 && isWildcard(token[0])) {
            token = "??";
        }
        if (token.size() != 2) {
            return std::nullopt;
        }
        Byte byte{};
        for (int half = 0; half < 2; ++half) {
            const char c = token[static_cast<std::size_t>(half)];
            const std::uint8_t shift = half == 0 ? 4U : 0U;
            if (isWildcard(c)) {
                continue;
            }
            const int value = hexValue(c);
            if (value < 0) {
                return std::nullopt;
            }
            byte.value = static_cast<std::uint8_t>(
                byte.value | (static_cast<std::uint8_t>(value) << shift));
            byte.mask = static_cast<std::uint8_t>(byte.mask | (0x0FU << shift));
        }
        signature.bytes_.push_back(byte);
    }

    if (signature.bytes_.empty()) {
        return std::nullopt;
    }
    signature.computeAnchor();
    return signature;
}

void Signature::computeAnchor() {
    std::size_t bestStart = 0;
    std::size_t bestLength = 0;
    std::size_t runStart = 0;
    std::size_t runLength = 0;
    for (std::size_t i = 0; i < bytes_.size(); ++i) {
        if (bytes_[i].mask == 0xFFU) {
            if (runLength == 0) {
                runStart = i;
            }
            ++runLength;
            if (runLength > bestLength) {
                bestLength = runLength;
                bestStart = runStart;
            }
        } else {
            runLength = 0;
        }
    }
    anchorOffset_ = bestStart;
    anchorLength_ = bestLength;
    anchorBytes_.clear();
    anchorBytes_.reserve(bestLength);
    for (std::size_t i = 0; i < bestLength; ++i) {
        anchorBytes_.push_back(bytes_[bestStart + i].value);
    }
}

bool Signature::matches(const std::uint8_t* data) const noexcept {
    if (data == nullptr) {
        return false;
    }
    for (std::size_t i = 0; i < bytes_.size(); ++i) {
        if ((data[i] & bytes_[i].mask) != (bytes_[i].value & bytes_[i].mask)) {
            return false;
        }
    }
    return true;
}

std::size_t Signature::findIn(const std::uint8_t* data, std::size_t size) const noexcept {
    if (data == nullptr || bytes_.empty() || size < bytes_.size()) {
        return npos;
    }
    const std::size_t limit = size - bytes_.size();
    if (anchorLength_ >= 4) {
        const std::uint8_t* needle = anchorBytes_.data();
        std::size_t offset = 0;
        while (offset <= limit) {
            const std::size_t haystackSize = (limit - offset) + anchorLength_;
            const auto* hit = findBytes(data + offset + anchorOffset_, haystackSize, needle,
                                        anchorLength_);
            if (hit == nullptr) {
                return npos;
            }
            const std::size_t candidate =
                static_cast<std::size_t>(hit - data) - anchorOffset_;
            if (matches(data + candidate)) {
                return candidate;
            }
            offset = candidate + 1;
        }
        return npos;
    }
    for (std::size_t offset = 0; offset <= limit; ++offset) {
        if (matches(data + offset)) {
            return offset;
        }
    }
    return npos;
}

}  // namespace caramel::pattern
