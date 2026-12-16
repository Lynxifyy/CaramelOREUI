#include <cstdint>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

#include "harness.h"
#include "oreui/OreUiLocator.h"

namespace {

constexpr std::uintptr_t kBase = 0x100000;
constexpr std::uintptr_t kCode = kBase;             // 0x1000 bytes
constexpr std::uintptr_t kData = kBase + 0x2000;    // 0x1000 bytes
constexpr std::size_t kImageSize = 0x3000;

std::uint32_t adrp(unsigned rd, std::uintptr_t pc, std::uintptr_t target) {
    const std::int64_t pages =
        (static_cast<std::int64_t>(target & ~static_cast<std::uintptr_t>(0xFFF)) -
         static_cast<std::int64_t>(pc & ~static_cast<std::uintptr_t>(0xFFF))) >> 12;
    const auto immediate = static_cast<std::uint32_t>(pages & 0x1FFFFF);
    return 0x90000000u | ((immediate & 0x3u) << 29) | (((immediate >> 2) & 0x7FFFFu) << 5) | rd;
}

std::uint32_t addImm(unsigned rd, unsigned rn, std::uint32_t immediate) {
    return 0x91000000u | ((immediate & 0xFFFu) << 10) | (rn << 5) | rd;
}

struct Image {
    std::vector<std::uint8_t> bytes = std::vector<std::uint8_t>(kImageSize, 0);

    void word(std::uintptr_t address, std::uint32_t value) {
        std::memcpy(bytes.data() + (address - kBase), &value, sizeof(value));
    }

    std::uintptr_t string(const char* text) {
        const auto length = std::strlen(text) + 1;
        std::memcpy(bytes.data() + (dataCursor - kBase), text, length);
        const std::uintptr_t address = dataCursor;
        dataCursor += length;
        return address;
    }

    /// stp x29, x30, [sp, #-N]! ; mov x29, sp
    void prologue(std::uintptr_t address) {
        word(address, 0xA9BF7BFDu);
        word(address + 4, 0x910003FDu);
    }

    /// adrp x8, page ; add x8, x8, #off — the literal load clang emits.
    void reference(std::uintptr_t address, std::uintptr_t target) {
        word(address, adrp(8, address, target));
        word(address + 4, addImm(8, 8, static_cast<std::uint32_t>(target & 0xFFF)));
    }

    std::uintptr_t dataCursor = kData;
};

caramel::image::BufferReader readerFor(const Image& image) {
    return caramel::image::BufferReader(image.bytes.data(), image.bytes.size(), kBase);
}

std::vector<caramel::image::Range> ranges() {
    return {{kCode, 0x1000, true}, {kData, 0x1000, false}};
}

}  // namespace

TEST(OreUiLocatorFindsTheFunctionThatRegistersTheMostScreens) {
    Image image;
    const std::uintptr_t play = image.string("OreUI::EntryPoints::PlayScreen");
    const std::uintptr_t mainMenu = image.string("OreUI::EntryPoints::MainMenuScreen");
    const std::uintptr_t settings = image.string("OreUI::EntryPoints::Settings");
    const std::uintptr_t gameMenu = image.string("OreUI::EntryPoints::GameMenu");
    const std::uintptr_t decoy = image.string("OreUIConfig::PlayScreen");

    // The map builder: four screen literals, then a return.
    const std::uintptr_t builder = kCode;
    image.prologue(builder);
    image.reference(builder + 8, play);
    image.reference(builder + 16, mainMenu);
    image.reference(builder + 24, settings);
    image.reference(builder + 32, gameMenu);
    image.reference(builder + 40, decoy);
    image.word(builder + 48, 0xD65F03C0u);  // ret
    image.word(builder + 52, 0xD503201Fu);  // nop padding

    // A lookup helper that mentions one screen and returns.
    const std::uintptr_t helper = kCode + 0x100;
    image.prologue(helper);
    image.reference(helper + 8, settings);
    image.word(helper + 16, 0xD65F03C0u);

    const caramel::image::BufferReader reader = readerFor(image);
    const auto discovery = caramel::oreui::discoverOreUiInit(reader, ranges());

    CHECK_EQ(discovery.strings, 4u);
    CHECK(discovery.hits.size() >= 2);
    CHECK(discovery.reason.empty());
    if (discovery.hits.size() < 2) {
        return;
    }
    CHECK_EQ(discovery.hits[0].start, builder);
    CHECK_EQ(discovery.hits[0].keys, 4u);
    CHECK_EQ(discovery.hits[1].start, helper);
    CHECK_EQ(discovery.hits[1].keys, 1u);
    CHECK(discovery.hits[0].sample.find("OreUI::EntryPoints::") == 0);
}

TEST(OreUiLocatorWalksBackToTheEnclosingFunction) {
    Image image;
    const std::uintptr_t play = image.string("OreUI::EntryPoints::PlayScreen");
    const std::uintptr_t builder = kCode;
    image.prologue(builder);
    image.reference(builder + 8, play);
    image.word(builder + 16, 0xD65F03C0u);

    const caramel::image::BufferReader reader = readerFor(image);
    CHECK_EQ(caramel::oreui::enclosingFunction(reader, ranges(), builder), builder);
    CHECK_EQ(caramel::oreui::enclosingFunction(reader, ranges(), builder + 12), builder);
    // A reference further than any frame setup can reach has no function.
    CHECK_EQ(caramel::oreui::enclosingFunction(reader, ranges(), kBase + 0x6000), 0u);
}

TEST(OreUiLocatorReportsWhyItFoundNothing) {
    Image image;
    image.word(kCode, 0xD65F03C0u);

    const caramel::image::BufferReader reader = readerFor(image);
    const auto discovery = caramel::oreui::discoverOreUiInit(reader, ranges());
    CHECK_EQ(discovery.strings, 0u);
    CHECK(discovery.hits.empty());
    CHECK(!discovery.reason.empty());
}

TEST(OreUiLocatorFindsTheBuilderByTheVtablesItRegisters) {
    Image image;
    // Three entry-point vtables live in the data range; a builder that registers
    // them names each one, and a helper that registers one is not the builder.
    const std::uintptr_t play = kData + 0x100;
    const std::uintptr_t settings = kData + 0x140;
    const std::uintptr_t menu = kData + 0x180;
    const std::uintptr_t builder = kCode;
    image.prologue(builder);
    image.reference(builder + 8, play);
    image.reference(builder + 16, settings);
    image.reference(builder + 24, menu);
    image.word(builder + 32, 0xD65F03C0u);

    const std::uintptr_t helper = kCode + 0x100;
    image.prologue(helper);
    image.reference(helper + 8, play);
    image.word(helper + 16, 0xD65F03C0u);

    const std::unordered_map<std::uintptr_t, std::string> targets{{play, "PlayScreen"},
                                                                  {settings, "Settings"},
                                                                  {menu, "MainMenuScreen"}};
    const caramel::image::BufferReader reader = readerFor(image);
    const auto ranked = caramel::oreui::rankByVtableFanout(reader, ranges(), targets, 4);
    CHECK(!ranked.empty());
    CHECK_EQ(ranked.front().start, builder);
    CHECK_EQ(ranked.front().matches, 3u);
    CHECK(ranked.front().sample.find("PlayScreen") != std::string::npos);
}
