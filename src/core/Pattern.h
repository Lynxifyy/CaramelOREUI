#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace caramel::pattern {

/// One byte of a byte signature. `mask` has a bit set for every bit that must
/// match `value`; nibble wildcards (`?8`, `1?`) are first-class so the same
/// syntax as the community offset archives is accepted.
struct Byte {
    std::uint8_t value{};
    std::uint8_t mask{};
};

class Signature {
public:
    /// Parses "FF 03 02 D1 ? ? ? A9" style text. Returns nullopt when a token is
    /// malformed or the signature is empty; a silently truncated signature would
    /// match at the wrong address, so malformed input is rejected outright.
    static std::optional<Signature> parse(std::string_view text);

    bool matches(const std::uint8_t* data) const noexcept;
    std::size_t size() const noexcept { return bytes_.size(); }
    const std::vector<Byte>& bytes() const noexcept { return bytes_; }
    const std::string& text() const noexcept { return text_; }

    /// Index and length of the longest fully-literal run. Scanning can memcmp
    /// that run first, which turns a per-byte compare into a memchr/memcmp walk.
    std::size_t anchorOffset() const noexcept { return anchorOffset_; }
    std::size_t anchorLength() const noexcept { return anchorLength_; }

    /// First offset in [0, size - signature.size()] where the signature matches,
    /// or npos. Pure: used by host tests and by the runtime scanner alike.
    std::size_t findIn(const std::uint8_t* data, std::size_t size) const noexcept;

    static constexpr std::size_t npos = static_cast<std::size_t>(-1);

private:
    void computeAnchor();

    std::vector<Byte> bytes_;
    std::vector<std::uint8_t> anchorBytes_;
    std::string text_;
    std::size_t anchorOffset_{0};
    std::size_t anchorLength_{0};
};

}  // namespace caramel::pattern
