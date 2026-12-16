#include <cstdio>
#include <fstream>
#include <vector>

#include "core/Elf.h"
#include "harness.h"

using caramel::elf::ElfView;

namespace {

std::vector<std::uint8_t> readSelf() {
    std::vector<std::uint8_t> bytes;
    std::ifstream input("/proc/self/exe", std::ios::binary);
    if (!input.is_open()) {
        return bytes;
    }
    input.seekg(0, std::ios::end);
    const auto size = input.tellg();
    input.seekg(0, std::ios::beg);
    bytes.resize(static_cast<std::size_t>(size));
    input.read(reinterpret_cast<char*>(bytes.data()), size);
    return bytes;
}

}  // namespace

TEST(ElfRejectsNonElf) {
    const std::uint8_t garbage[] = {0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07,
                                    0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F};
    CHECK(!ElfView::parse(garbage, sizeof(garbage), ElfView::Mode::File).has_value());
    CHECK(!ElfView::parse(nullptr, 0, ElfView::Mode::File).has_value());
}

TEST(ElfParsesSelfExecutable) {
    const auto bytes = readSelf();
    CHECK(!bytes.empty());
    const auto view = ElfView::parse(bytes.data(), bytes.size(), ElfView::Mode::File);
    CHECK(view.has_value());
    if (!view) {
        return;
    }
    CHECK(view->is64());
    // The test binary imports printf/memcpy, so it must have PLT slots.
    const auto slots = view->jumpSlots();
    CHECK(!slots.empty());
    for (const auto& slot : slots) {
        CHECK(slot.slot != 0);
        CHECK(!slot.name.empty());
    }
    const auto imports = view->importedSymbols();
    CHECK(!imports.empty());
}

TEST(ElfFindsImportedSymbolSlot) {
    const auto bytes = readSelf();
    const auto view = ElfView::parse(bytes.data(), bytes.size(), ElfView::Mode::File);
    CHECK(view.has_value());
    if (!view) {
        return;
    }
    bool found = false;
    for (const auto& slot : view->jumpSlots()) {
        if (slot.name == "memcpy" || slot.name == "printf" || slot.name == "puts" ||
            slot.name == "strlen") {
            found = true;
            break;
        }
    }
    CHECK(found);
}

TEST(ElfBuildIdIsStableAcrossParses) {
    const auto bytes = readSelf();
    const auto first = ElfView::parse(bytes.data(), bytes.size(), ElfView::Mode::File);
    const auto second = ElfView::parse(bytes.data(), bytes.size(), ElfView::Mode::File);
    CHECK(first.has_value());
    CHECK(second.has_value());
    if (first && second) {
        CHECK_EQ(first->buildId(), second->buildId());
        // Not every toolchain emits a build id, but when it does it is hex.
        for (char c : first->buildId()) {
            CHECK((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'));
        }
    }
}
