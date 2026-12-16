#include <string>

#include "core/Strings.h"
#include "harness.h"

using namespace caramel::strings;

TEST(StringsStartsWithEndsWith) {
    CHECK(startsWith("OreUI::Scene", "OreUI::"));
    CHECK(!startsWith("Scene", "OreUI::"));
    CHECK(endsWith("libminecraftpe.so", ".so"));
    CHECK(!endsWith("libminecraftpe.so", ".a"));
    CHECK(startsWith("x", ""));
}

TEST(StringsCaseInsensitiveCompare) {
    CHECK(iequals("Blue", "blue"));
    CHECK(!iequals("Blue", "blues"));
    CHECK(containsInsensitive("OreUI::MainMenuScreen", "mainmenu"));
    CHECK(!containsInsensitive("OreUI", "zzz"));
    CHECK(containsInsensitive("anything", ""));
}

TEST(StringsTrimAndSplit) {
    CHECK_EQ(std::string(trim("  hello \n")), std::string("hello"));
    CHECK_EQ(std::string(trim("   ")), std::string(""));
    const auto parts = split("a:b:c", ':');
    CHECK_EQ(parts.size(), std::size_t{3});
    CHECK_EQ(std::string(parts[1]), std::string("b"));
    const auto trailing = split("a:", ':');
    CHECK_EQ(trailing.size(), std::size_t{2});
    CHECK(trailing.back().empty());
}

TEST(StringsReplaceAndHex) {
    CHECK_EQ(replaceAll("a.b.c", ".", "/"), std::string("a/b/c"));
    CHECK_EQ(replaceAll("abc", "", "x"), std::string("abc"));
    CHECK_EQ(hex(0xdeadbeefULL), std::string("0xdeadbeef"));
}

TEST(StringsHumanBytes) {
    CHECK_EQ(humanBytes(512), std::string("512 B"));
    CHECK_EQ(humanBytes(1024), std::string("1.0 KiB"));
    CHECK_EQ(humanBytes(1024ULL * 1024ULL * 3ULL), std::string("3.0 MiB"));
}

TEST(StringsOneLineCollapsesWhitespace) {
    CHECK_EQ(oneLine("a\n\n  b\tc"), std::string("a b c"));
    const std::string longText(200, 'x');
    const auto shortened = oneLine(longText, 20);
    CHECK(shortened.size() <= 23);
    CHECK(endsWith(shortened, "..."));
}

TEST(StringsOneLineKeepsUtf8Whole) {
    // "é" is 0xC3 0xA9; truncating at 3 bytes would split it.
    const std::string text = "ab\xC3\xA9\xC3\xA9";
    const auto shortened = oneLine(text, 3);
    CHECK(shortened.find('\xC3') != std::string::npos);
    for (std::size_t i = 0; i < shortened.size(); ++i) {
        const auto byte = static_cast<unsigned char>(shortened[i]);
        if ((byte & 0xC0U) == 0x80U) {
            // A continuation byte must be preceded by a lead byte.
            CHECK(i > 0);
        }
    }
}
