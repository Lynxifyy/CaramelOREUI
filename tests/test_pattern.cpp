#include <cstring>
#include <vector>

#include "core/Pattern.h"
#include "harness.h"

using caramel::pattern::Signature;

TEST(PatternRejectsMalformedInput) {
    CHECK(!Signature::parse("").has_value());
    CHECK(!Signature::parse("   ").has_value());
    CHECK(!Signature::parse("GG").has_value());
    CHECK(!Signature::parse("F").has_value());
    CHECK(!Signature::parse("FF 0").has_value());
    CHECK(!Signature::parse("FF ZZ").has_value());
}

TEST(PatternParsesWildcards) {
    const auto signature = Signature::parse("FF ?8 1? ?? 0x03");
    CHECK(signature.has_value());
    CHECK_EQ(signature->size(), std::size_t{5});
    CHECK_EQ(signature->bytes()[0].mask, std::uint8_t{0xFF});
    CHECK_EQ(signature->bytes()[1].mask, std::uint8_t{0x0F});
    CHECK_EQ(signature->bytes()[2].mask, std::uint8_t{0xF0});
    CHECK_EQ(signature->bytes()[3].mask, std::uint8_t{0x00});
    CHECK_EQ(signature->bytes()[4].value, std::uint8_t{0x03});
}

TEST(PatternMatchesNibbles) {
    const auto signature = Signature::parse("?8 1?");
    CHECK(signature.has_value());
    // `?8` fixes the low nibble, `1?` fixes the high nibble.
    const std::uint8_t good[] = {0x18, 0x1A};
    const std::uint8_t otherHighNibble[] = {0x28, 0x1A};
    const std::uint8_t wrongLowNibble[] = {0x19, 0x1A};
    const std::uint8_t wrongHighNibble[] = {0x18, 0x2A};
    CHECK(signature->matches(good));
    CHECK(signature->matches(otherHighNibble));
    CHECK(!signature->matches(wrongLowNibble));
    CHECK(!signature->matches(wrongHighNibble));
}

TEST(PatternAnchorPicksLongestLiteralRun) {
    const auto signature = Signature::parse("? ? AA BB CC DD ? ?");
    CHECK(signature.has_value());
    if (!signature) return;
    CHECK_EQ(signature->anchorOffset(), std::size_t{2});
    CHECK_EQ(signature->anchorLength(), std::size_t{4});
}

TEST(PatternFindInReturnsFirstMatch) {
    const auto signature = Signature::parse("DE AD BE EF");
    CHECK(signature.has_value());
    const std::vector<std::uint8_t> data{0x00, 0xDE, 0xAD, 0xBE, 0xEF, 0xDE, 0xAD, 0xBE, 0xEF};
    CHECK_EQ(signature->findIn(data.data(), data.size()), std::size_t{1});
}

TEST(PatternFindInSkipsFalseAnchorHit) {
    // The literal run appears early, but the wildcard bytes after it do not
    // match; the scanner must keep looking instead of returning the anchor hit.
    const auto signature = Signature::parse("AA BB CC DD 11 22");
    CHECK(signature.has_value());
    if (!signature) return;
    const std::vector<std::uint8_t> data{
        0xAA, 0xBB, 0xCC, 0xDD, 0x00, 0x00,  // anchor matches, tail fails
        0xAA, 0xBB, 0xCC, 0xDD, 0x11, 0x22,  // full match at 6
    };
    CHECK_EQ(signature->findIn(data.data(), data.size()), std::size_t{6});
}

TEST(PatternFindInHandlesNoMatchAndShortBuffers) {
    const auto signature = Signature::parse("AA BB CC DD");
    CHECK(signature.has_value());
    const std::vector<std::uint8_t> data{0xAA, 0xBB, 0xCC};
    CHECK_EQ(signature->findIn(data.data(), data.size()), Signature::npos);
    CHECK_EQ(signature->findIn(nullptr, 100), Signature::npos);
}

TEST(PatternFindInMatchesAtEndOfBuffer) {
    const auto signature = Signature::parse("01 02 03 04");
    CHECK(signature.has_value());
    const std::vector<std::uint8_t> data{0x00, 0x00, 0x01, 0x02, 0x03, 0x04};
    CHECK_EQ(signature->findIn(data.data(), data.size()), std::size_t{2});
}
